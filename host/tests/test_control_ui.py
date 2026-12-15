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


def controller_info(profile="c3-supermini-usb-rx-tx"):
    return {
        "profile": profile, "bench_oneway_status": True,
        "bench_oneway_channels": 5, "bench_oneway_tilt": True, "bench_oneway_open_window": True,
        "firmware": "0.1.0", "elf_sha256": "0" * 64, "radio_ready": True, "capture_ready": True,
    }


def identity(channel, sequence=12):
    return {"has_identity": True, "source": f"51039{channel}", "channel": channel,
            "last_reserved_sequence": sequence}


def sent(channel, sequence=13):
    return {**identity(channel, sequence), "result": "sent", "copies_sent": 4}


def group():
    port = "/dev/c3"
    return control_ui.GroupTarget(port, tuple(
        control_ui.Target(port, channel, identity(channel)["source"])
        for channel in control_ui.CHANNELS
    ))


class ControllerRequestsTest(unittest.TestCase):
    def setUp(self):
        serial_link = patch.object(control_ui, "SerialLink")
        self.addCleanup(serial_link.stop)
        self.request = serial_link.start().return_value.__enter__.return_value.request

    def test_connect_reads_selected_channel_without_key_or_transmission(self):
        for profile in ("c3-supermini-usb-rx-tx", "c3-supermini-usb-wifi-rx-tx"):
            with self.subTest(profile=profile):
                self.request.reset_mock()
                system = {"uptime_ms": 60000, "reset_reason": "power_on"}
                replies = [controller_info(profile), identity(3), {"active": False}, {"marcstate": 13},
                           {"rssi_half_dbm": -204}]
                self.request.side_effect = [*replies, {"system": system}]
                self.assertEqual(control_ui.read_controller("/dev/c3", 3), (*replies, system))
                self.assertEqual([call.args[0] for call in self.request.call_args_list], [
                    "info", "bench oneway status 3", "capture statistics", "radio status", "radio rssi",
                    "system diagnostics",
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

    def test_group_discovery_reads_all_five_individual_channels(self):
        records = [identity(channel) for channel in control_ui.CHANNELS]
        self.request.side_effect = [controller_info(), *records, {"active": False}, {},
                                    control_ui.LinkError("unknown command")]
        result = control_ui.read_controller("/dev/c3", 6)
        self.assertEqual(result[1], records)
        self.assertIsNone(result[-1])
        requests = [call.args[0] for call in self.request.call_args_list]
        self.assertEqual(requests[1:6], [f"bench oneway status {n}" for n in range(1, 6)])

    def test_group_routes_each_control_without_a_sixth_identity(self):
        for action in control_ui.CONTROL_LABELS:
            with self.subTest(action=action):
                self.request.reset_mock()
                self.request.side_effect = [
                    reply for n in range(1, 6) for reply in (identity(n), sent(n))
                ]
                outcomes = control_ui.transmit_group(group(), action, 0x50, threading.Event())
                self.assertEqual([outcome.sent for outcome in outcomes], [True] * 5)
                self.assertEqual([call.args[0] for call in self.request.call_args_list][1::2],
                                 [f"bench oneway {action} 0x50 {n}" for n in range(1, 6)])
        self.request.reset_mock()
        with self.assertRaises(ValueError):
            control_ui.transmit_group(group(), "prog", 0x50, threading.Event())
        self.request.assert_not_called()

    def test_group_reports_partial_failure_and_continues(self):
        target = group()
        members = (*target.members[:3], control_ui.Target(target.port, 4, None), target.members[4])
        target = control_ui.GroupTarget(target.port, members)
        self.request.side_effect = [identity(1), sent(1), identity(2, 65534),
                                    identity(3), control_ui.LinkError("timeout"),
                                    identity(5), {**sent(5), "copies_sent": 2}]
        outcomes = control_ui.transmit_group(target, "up", 0x50, threading.Event())
        self.assertEqual([outcome.sent for outcome in outcomes], [True, False, False, False, False])
        self.assertEqual([outcome.attempted for outcome in outcomes],
                         [True, False, True, False, True])
        self.assertIn("counter for STOP", outcomes[1].detail)
        self.assertIn("unconfirmed", outcomes[2].detail)
        self.assertIn("no saved identity", outcomes[3].detail)
        self.assertIn("2/4 copies", outcomes[4].detail)

    def test_group_stop_interrupts_between_status_and_the_next_move(self):
        cancel = threading.Event()
        replies = iter([identity(1), sent(1), identity(2)])

        def request(command, **_kwargs):
            if command == "bench oneway status 2":
                cancel.set()
            return next(replies)

        self.request.side_effect = request
        outcomes = control_ui.transmit_group(group(), "up", 0x50, cancel)
        self.assertEqual([outcome.attempted for outcome in outcomes],
                         [True, False, False, False, False])
        self.assertEqual([call.args[0] for call in self.request.call_args_list],
                         ["bench oneway status 1", "bench oneway up 0x50 1",
                          "bench oneway status 2"])

    def test_group_port_failure_records_no_attempted_moves(self):
        with patch.object(control_ui, "SerialLink", side_effect=OSError("disconnected")):
            outcomes = control_ui.transmit_group(group(), "up", 0x50, threading.Event())
        self.assertEqual(len(outcomes), 5)
        self.assertTrue(all(not outcome.attempted for outcome in outcomes))
        self.assertIn("USB unavailable", outcomes[0].detail)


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
        records = [identity(n) for n in range(1, 6)] if channel == 6 else identity(channel)
        return (controller_info(), records, {"active": False},
                {"marcstate": 13, "requested_hz": 868950000, "frequency_hz": 868950104}, {}, None)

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

    def test_displays_flashed_git_revision_when_available(self):
        info, *status = self.read_controller("/dev/c3", 5)
        self.assertEqual(self.panel.values["Git revision"].get(), "Unavailable")
        info["git"] = {"commit": "0123456789abcdef0123456789abcdef01234567", "dirty": False}
        self.panel.display("/dev/c3", 5, (info, *status))
        self.assertEqual(self.panel.values["Git revision"].get(), "0123456789ab")
        info["git"]["dirty"] = True
        self.panel.display("/dev/c3", 5, (info, *status))
        self.assertEqual(self.panel.values["Git revision"].get(), "0123456789ab (dirty)")
        info["git"] = None
        self.panel.display("/dev/c3", 5, (info, *status))
        self.assertEqual(self.panel.values["Git revision"].get(), "Unavailable")

    def test_parked_radio_keeps_controls_available(self):
        info, identities, capture, radio, signal, system = self.read_controller("/dev/c3", 5)
        radio.update(marcstate=None, standby="sleep")
        self.panel.display("/dev/c3", 5, (info, identities, capture, radio, signal, system))
        self.assertTrue(self.panel.radio_ready)
        self.assertIn("SLEEP", self.panel.values["Radio"].get())

    def test_displays_uptime_and_reset_reason_when_available(self):
        *status, _ = self.read_controller("/dev/c3", 5)
        system = {"uptime_ms": 90061000, "reset_reason": "brownout"}
        self.panel.display("/dev/c3", 5, (*status, system))
        self.assertEqual(self.panel.values["Uptime"].get(), "1d 01:01:01")
        self.assertEqual(self.panel.values["Last reset reason"].get(), "brownout")
        self.panel.display("/dev/c3", 5, (*status, None))
        self.assertEqual(self.panel.values["Uptime"].get(), "—")
        self.assertEqual(self.panel.values["Last reset reason"].get(), "—")
        self.assertTrue(self.panel.radio_ready)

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

    def test_group_stop_cancels_unstarted_members_and_keeps_results(self):
        self.panel.channel_buttons[5].invoke()
        self.spin_until(lambda: self.panel.pending is None)
        self.assertEqual(self.panel.selected_label.get(), "CH6 · All blinds")
        for button in (*self.panel.setup_buttons.values(), self.panel.key_button):
            self.assertIn("disabled", button.state())

        started = threading.Event()

        def transmit_group(target, action, _pa, cancel):
            self.sent.append((target, action))
            if action == "up":
                started.set()
                self.assertTrue(cancel.wait(3))
                first, *rest = target.members
                return [control_ui.GroupOutcome(first, "timeout", attempted=True),
                        *(control_ui.GroupOutcome(n, "skipped after STOP") for n in rest)]
            return [control_ui.GroupOutcome(n, "sent", True, True, 14) for n in target.members]

        with patch.object(control_ui, "transmit_group", side_effect=transmit_group):
            self.panel.buttons["up"].invoke()
            self.spin_until(started.is_set)
            self.panel.buttons["stop"].invoke()
            self.spin_until(lambda: self.panel.pending is None and len(self.sent) == 2)
        self.assertEqual(self.sent[1], (control_ui.GroupTarget("/dev/c3", group().members[:1]), "stop"))
        self.assertIn("CH2 · skipped after STOP", self.panel.group_summary.get())
        self.assertIn("STOP · full transmissions 1/1", self.panel.group_summary.get())


if __name__ == "__main__":
    unittest.main()
