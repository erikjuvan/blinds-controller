import threading
import time
import unittest
from unittest.mock import patch

try:
    from iohc_toolkit import control_ui
except ModuleNotFoundError as error:
    if error.name not in ("tkinter", "_tkinter"):
        raise
    raise unittest.SkipTest("The optional desktop UI requires Tkinter.") from error


def controller_info():
    return {
        "profile": "supermini-bench", "bench_oneway_status": True,
        "bench_oneway_channels": 5, "bench_oneway_tilt": True, "bench_oneway_open_window": True,
        "firmware": "0.1.0", "elf_sha256": "0" * 64, "radio_ready": True, "capture_ready": True,
    }


def identity(channel, sequence=12):
    return {"has_identity": True, "source": f"51039{channel}", "channel": channel,
            "last_reserved_sequence": sequence}


class ControllerRequestsTest(unittest.TestCase):
    def setUp(self):
        serial_link = patch.object(control_ui, "SerialLink")
        self.addCleanup(serial_link.stop)
        self.request = serial_link.start().return_value.__enter__.return_value.request

    def test_connect_reads_selected_channel_without_key_or_transmission(self):
        replies = [controller_info(), identity(3), {"active": False}, {"marcstate": 13},
                   {"rssi_half_dbm": -204}]
        self.request.side_effect = replies
        self.assertEqual(control_ui.read_controller("/dev/c3", 3), tuple(replies))
        self.assertEqual([call.args[0] for call in self.request.call_args_list], [
            "info", "bench oneway status 3", "capture statistics", "radio status", "radio rssi",
        ])

    def test_each_control_routes_to_the_explicit_channel(self):
        for channel in control_ui.CHANNELS:
            target = control_ui.Target("/dev/c3", channel, identity(channel)["source"])
            for action in control_ui.ACTION_LABELS:
                with self.subTest(channel=channel, action=action):
                    self.request.reset_mock()
                    result = {**identity(channel, 13), "result": "sent", "copies_sent": 4}
                    self.request.side_effect = [identity(channel), result]
                    self.assertEqual(control_ui.transmit(target, action, 0x50), result)
                    self.assertEqual([call.args[0] for call in self.request.call_args_list],
                                     [f"bench oneway status {channel}",
                                      f"bench oneway {action} 0x50 {channel}"])

    def test_send_rejects_mismatched_target_and_preserves_a_stop_counter(self):
        target = control_ui.Target("/dev/c3", 3, identity(3)["source"])
        for status in (identity(4), {**identity(3), "source": "ffffff"}, identity(3, 65534)):
            with self.subTest(status=status):
                self.request.reset_mock()
                self.request.return_value = status
                with self.assertRaises(control_ui.LinkError):
                    control_ui.transmit(target, "up", 0x50)
                self.request.assert_called_once_with("bench oneway status 3", timeout=1)
        self.request.side_effect = [identity(3, 65534), identity(3, 65535)]
        control_ui.transmit(target, "stop", 0x50)

    def test_program_keeps_a_counter_available_for_stop(self):
        target = control_ui.Target("/dev/c3", 3, identity(3)["source"])
        self.request.return_value = identity(3, 65533)
        with self.assertRaises(control_ui.LinkError):
            control_ui.transmit(target, "prog", 0x50)
        self.request.assert_called_once_with("bench oneway status 3", timeout=1)

    def test_empty_channel_allows_prog_and_keeps_movement_disabled(self):
        target = control_ui.Target("/dev/c3", 3, None)
        empty = {"channel": 3, "has_identity": False}
        self.request.side_effect = [empty]
        with self.assertRaises(control_ui.LinkError):
            control_ui.transmit(target, "up", 0x50)
        self.request.assert_called_once_with("bench oneway status 3", timeout=1)
        self.request.side_effect = [empty, identity(3, 2)]
        control_ui.transmit(target, "prog", 0x50)
        self.request.assert_called_with("bench oneway prog 0x50 3", timeout=3)

    def test_show_key_makes_separate_request_for_selected_channel(self):
        target = control_ui.Target("/dev/c3", 4, identity(4)["source"])
        dummy_key = "0123456789abcdef" * 2
        self.request.return_value = {**identity(4), "key": dummy_key}
        self.assertEqual(control_ui.read_key(target), dummy_key.upper())
        self.request.assert_called_once_with("bench oneway key 4")


class DesktopPanelTest(unittest.TestCase):
    def setUp(self):
        try:
            self.root = control_ui.tk.Tk()
        except control_ui.tk.TclError as error:
            self.skipTest(f"No desktop display available ({error}).")
        self.root.withdraw()
        self.sent = []
        self.release = threading.Event()
        self.addCleanup(self.root.destroy)
        for name, options in (
            ("devices", {"return_value": []}),
            ("read_controller", {"side_effect": self.read_controller}),
            ("transmit", {"side_effect": self.transmit}),
        ):
            patcher = patch.object(control_ui, name, **options)
            patcher.start()
            self.addCleanup(patcher.stop)
        self.panel = control_ui.ControlPanel(self.root, "/dev/c3", 0x50)
        self.addCleanup(self.panel.worker.shutdown)
        self.addCleanup(self.release.set)
        self.spin_until(lambda: self.panel.pending is None)

    @staticmethod
    def read_controller(port, channel):
        return (controller_info(), identity(channel), {"active": False},
                {"marcstate": 13, "requested_hz": 868950000, "frequency_hz": 868950104}, {})

    def transmit(self, target, action, pa_byte):
        self.sent.append((target, action))
        if action == "up" and not self.release.wait(3):
            raise AssertionError("Test did not release its pending movement.")
        return {**identity(target.channel, 13), "result": "sent", "copies_sent": 4}

    def spin_until(self, predicate):
        deadline = time.monotonic() + 3
        while not predicate() and time.monotonic() < deadline:
            self.root.update()
            time.sleep(0.005)
        self.assertTrue(predicate())

    def test_channel_switch_resets_key_and_queued_stop_stays_with_movement_target(self):
        self.panel.show_key("1" * 32)
        self.panel.channel_buttons[1].invoke()
        self.spin_until(lambda: self.panel.pending is None)
        self.assertEqual(self.panel.selected_label.get(), "CH2 · Blind 2")
        self.assertEqual(self.panel.key.get(), "Hidden")
        self.assertEqual(self.panel.values["Source ID"].get(), "510392")

        self.panel.buttons["up"].invoke()
        self.spin_until(lambda: len(self.sent) == 1)
        self.assertIn("disabled", self.panel.channel_buttons[2].state())
        self.panel.channel_buttons[2].invoke()
        self.panel.buttons["stop"].invoke()
        self.release.set()
        self.spin_until(lambda: self.panel.pending is None and len(self.sent) == 2)
        target = control_ui.Target("/dev/c3", 2, "510392")
        self.assertEqual(self.sent, [(target, "up"), (target, "stop")])
        self.assertEqual(self.panel.channel.get(), 2)

    def test_setup_confirmation_keeps_progs_out_of_ordinary_controls(self):
        self.assertNotIn("prog", self.panel.buttons)
        target = control_ui.Target("/dev/c3", 5, "510395")
        with patch.object(control_ui.messagebox, "askokcancel", side_effect=[False, True]) as confirm:
            self.panel.setup_buttons["prog"].invoke()
            self.assertEqual(self.sent, [])
            self.panel.setup_buttons["open-window"].invoke()
            self.spin_until(lambda: self.panel.pending is None)
        self.assertEqual(self.sent, [(target, "open-window")])
        self.assertIn("CH5 · Blind 5", confirm.call_args.args[1])


if __name__ == "__main__":
    unittest.main()
