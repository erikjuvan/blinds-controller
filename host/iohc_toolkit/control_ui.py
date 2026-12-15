"""Desktop controls for individual blinds and their group on a C3 bench controller."""

import argparse
from concurrent.futures import ThreadPoolExecutor
from dataclasses import dataclass
import re
from threading import Event
import tkinter as tk
from tkinter import messagebox, ttk

from .transport import C3_USB_CONTROLLER_PROFILES, LinkError, SerialLink, devices

CHANNELS = range(1, 6)
GROUP_CHANNEL = 6
SELECTABLE_CHANNELS = (*CHANNELS, GROUP_CHANNEL)
TILT_LABELS = {
    "tilt-open": "Rotate CCW · toward open",
    "tilt-close": "Rotate CW · toward closed",
}
CONTROL_LABELS = {"up": "UP", "stop": "STOP", "down": "DOWN", **TILT_LABELS}
SETUP_LABELS = {"open-window": "Open programming window", "prog": "Send PROG"}
ACTION_LABELS = CONTROL_LABELS | SETUP_LABELS


@dataclass(frozen=True)
class Target:
    """The port, channel and identity selected when a request was queued."""

    port: str
    channel: int
    source: str | None


@dataclass(frozen=True)
class GroupTarget:
    port: str
    members: tuple[Target, ...]
    channel = GROUP_CHANNEL


@dataclass(frozen=True)
class GroupOutcome:
    target: Target
    detail: str
    sent: bool = False
    attempted: bool = False
    sequence: int | None = None


def channel_label(channel):
    if channel == GROUP_CHANNEL:
        return "CH6 · All blinds"
    return f"CH{channel} · Blind {channel}"


def format_uptime(milliseconds):
    if type(milliseconds) is not int or milliseconds < 0:
        return "—"
    days, seconds = divmod(milliseconds // 1000, 86400)
    hours, seconds = divmod(seconds, 3600)
    minutes, seconds = divmod(seconds, 60)
    clock = f"{hours:02d}:{minutes:02d}:{seconds:02d}"
    return f"{days}d {clock}" if days else clock


def check_channel(result, channel):
    if result.get("channel") != channel:
        raise LinkError("The controller returned a different channel. Refresh before continuing.")


def check_identity(result, target):
    check_channel(result, target.channel)
    actual = result.get("source") if result.get("has_identity") is True else None
    if actual != target.source:
        raise LinkError("The channel identity changed. Refresh before continuing.")


def read_identity(link, channel):
    identity = link.request(f"bench oneway status {channel}")
    check_channel(identity, channel)
    return identity


def read_controller(port, channel):
    with SerialLink(port) as link:
        info = link.request("info")
        if (info.get("profile") not in C3_USB_CONTROLLER_PROFILES
                or not info.get("bench_oneway_status")
                or info.get("bench_oneway_channels") != len(CHANNELS)):
            raise LinkError("Use a five-channel C3 SuperMini RX + TX profile.")
        if channel == GROUP_CHANNEL:
            identity = [read_identity(link, member) for member in CHANNELS]
        else:
            identity = read_identity(link, channel)
        capture = link.request("capture statistics")
        radio = link.request("radio status") if info.get("radio_ready") else {}
        signal = link.request("radio rssi") if radio.get("marcstate") == 13 else {}
        try:
            system = link.request("system diagnostics", timeout=1).get("system")
        except LinkError:
            # Older controller firmware can still provide the other diagnostics.
            system = None
    return info, identity, capture, radio, signal, system


def read_key(target):
    with SerialLink(target.port) as link:
        result = link.request(f"bench oneway key {target.channel}")
    check_identity(result, target)
    key = result.get("key")
    if not isinstance(key, str) or re.fullmatch(r"[a-fA-F0-9]{32}", key) is None:
        raise LinkError("No saved one-way key was returned.")
    return key.upper()


def validate_send(link, target, action):
    status = link.request(f"bench oneway status {target.channel}", timeout=1)
    check_identity(status, target)
    if target.source is None and action != "prog":
        raise LinkError("The selected channel has no saved identity.")
    counter = status.get("last_reserved_sequence") if target.source is not None else 0
    if not isinstance(counter, int) or not 0 <= counter <= 65535:
        raise LinkError("The controller returned an invalid rolling counter.")
    if counter == 65535:
        raise LinkError("The saved counter is exhausted.")
    needed = 2 if action == "prog" else 1
    if action != "stop" and counter + needed >= 65535:
        raise LinkError("The selected action would leave no counter for STOP.")


def send_command(link, target, action, pa_byte):
    result = link.request(f"bench oneway {action} 0x{pa_byte:02X} {target.channel}", timeout=3)
    check_channel(result, target.channel)
    if target.source is not None and result.get("source") != target.source:
        raise LinkError("The transmission response reported a different identity. Refresh the panel.")
    return result


def transmit(target, action, pa_byte):
    if action not in ACTION_LABELS:
        raise ValueError("Invalid controller command.")
    with SerialLink(target.port) as link:
        validate_send(link, target, action)
        return send_command(link, target, action, pa_byte)


def transmit_group(target, action, pa_byte, cancel):
    if action not in CONTROL_LABELS:
        raise ValueError("CH6 supports movement, STOP and tilt.")
    try:
        link = SerialLink(target.port)
    except OSError as error:
        return [GroupOutcome(member, f"USB unavailable ({error})") for member in target.members]
    outcomes = []
    with link as connection:
        for member in target.members:
            if cancel.is_set():
                outcomes.append(GroupOutcome(member, "skipped after STOP"))
                continue
            if member.source is None:
                outcomes.append(GroupOutcome(member, "no saved identity"))
                continue
            attempted = False
            try:
                validate_send(connection, member, action)
                if cancel.is_set():
                    outcomes.append(GroupOutcome(member, "skipped after STOP"))
                    continue
                attempted = True
                result = send_command(connection, member, action, pa_byte)
            except (LinkError, OSError) as error:
                detail = f"send unconfirmed ({error})" if attempted else str(error)
                outcomes.append(GroupOutcome(member, detail, attempted=attempted))
                continue
            copies = result.get("copies_sent")
            state = result.get("result")
            sequence = result.get("last_reserved_sequence")
            if not isinstance(state, str) or not isinstance(copies, int):
                outcomes.append(GroupOutcome(member, "send unconfirmed (invalid result)",
                                             attempted=True))
                continue
            detail = f"{state.replace('_', ' ')} · {copies}/4 copies"
            outcomes.append(GroupOutcome(member, detail, state == "sent" and copies == 4,
                                         attempted=True, sequence=sequence))
    return outcomes


class ControlPanel:
    def __init__(self, root, port, pa_byte, channel=5):
        self.root = root
        self.pa_byte = pa_byte
        self.worker = ThreadPoolExecutor(max_workers=1)
        self.pending = None
        self.pending_target = None
        self.stop_queued = None
        self.group_cancel = Event()
        self.group_counters = {}
        self.target = None
        self.radio_ready = False
        self.supports_tilt = False
        self.supports_opener = False
        self.sequence = None
        self.key_visible = False
        self.status = tk.StringVar(value="Select the ESP32-C3 USB port.")
        self.port = tk.StringVar()
        self.channel = tk.IntVar(value=channel)
        self.selected_label = tk.StringVar(value=channel_label(channel))
        self.key = tk.StringVar(value="Hidden")
        self.group_summary = tk.StringVar()
        self.values = {name: tk.StringVar(value="—") for name in (
            "Source ID", "Last reserved counter", "Radio", "Capture", "RSSI",
            "Uptime", "Last reset reason", "Build profile", "Firmware", "Git revision",
            "Last transmission",
        )}

        root.title("io-homecontrol · C3")
        root.minsize(580, 445)
        root.columnconfigure(0, weight=1)
        root.rowconfigure(0, weight=1)
        style = ttk.Style(root)
        style.configure("Title.TLabel", font=("TkDefaultFont", 17, "bold"))
        style.configure("Control.TButton", padding=(12, 12))
        style.configure("Stop.TButton", padding=(12, 12), font=("TkDefaultFont", 10, "bold"))

        panel = ttk.Frame(root, padding=18)
        panel.grid(sticky="nsew")
        panel.columnconfigure(0, weight=1)
        panel.rowconfigure(3, weight=1)
        ttk.Label(panel, text="Blind controller", style="Title.TLabel").grid(sticky="w")

        connection = ttk.Frame(panel)
        connection.grid(sticky="ew", pady=(12, 10))
        connection.columnconfigure(1, weight=1)
        ttk.Label(connection, text="USB port").grid(row=0, column=0, padx=(0, 8))
        self.port_select = ttk.Combobox(connection, textvariable=self.port, state="readonly")
        self.port_select.grid(row=0, column=1, sticky="ew")
        self.port_select.bind("<<ComboboxSelected>>", self.port_changed)
        self.connect_button = ttk.Button(connection, text="Connect", command=self.refresh)
        self.connect_button.grid(row=0, column=2, padx=(8, 4))
        self.scan_button = ttk.Button(connection, text="Rescan", command=self.scan_ports)
        self.scan_button.grid(row=0, column=3)

        selector = ttk.LabelFrame(panel, text="Target blind", padding=(8, 6))
        selector.grid(sticky="ew", pady=(0, 12))
        self.channel_buttons = []
        for number in SELECTABLE_CHANNELS:
            selector.columnconfigure(number - 1, weight=1)
            label = "CH6 · All" if number == GROUP_CHANNEL else f"CH{number}"
            button = ttk.Radiobutton(selector, text=label, value=number,
                                     variable=self.channel, command=self.channel_changed)
            button.grid(row=0, column=number - 1)
            self.channel_buttons.append(button)

        tabs = ttk.Notebook(panel)
        tabs.grid(sticky="nsew")
        self.build_controls(tabs)
        self.build_diagnostics(tabs)
        self.build_setup(tabs)
        ttk.Label(panel, textvariable=self.status, wraplength=530).grid(sticky="w", pady=(12, 0))
        root.protocol("WM_DELETE_WINDOW", self.close)

        self.scan_ports(preferred=port)
        if self.port.get():
            self.refresh()

    def build_controls(self, tabs):
        tab = ttk.Frame(tabs, padding=12)
        tabs.add(tab, text="Controls")
        tab.columnconfigure(0, weight=1)
        ttk.Label(tab, textvariable=self.selected_label, style="Title.TLabel").grid(sticky="w")
        controls = ttk.Frame(tab)
        controls.grid(sticky="ew", pady=(10, 12))
        self.buttons = {}
        for column, action in enumerate(("up", "stop", "down")):
            controls.columnconfigure(column, weight=1, uniform="movement")
            style = "Stop.TButton" if action == "stop" else "Control.TButton"
            button = ttk.Button(controls, text=CONTROL_LABELS[action], style=style,
                                command=lambda action=action: self.move(action))
            button.grid(row=0, column=column, sticky="ew", padx=(0 if column == 0 else 6, 0))
            self.buttons[action] = button
        slats = ttk.LabelFrame(tab, text="Slat tilt · one step", padding=(8, 6))
        slats.grid(sticky="ew")
        for column, (action, label) in enumerate(TILT_LABELS.items()):
            slats.columnconfigure(column, weight=1, uniform="slat-tilt")
            button = ttk.Button(slats, text=label, command=lambda action=action: self.move(action))
            button.grid(row=0, column=column, sticky="ew", padx=(0 if column == 0 else 6, 0))
            self.buttons[action] = button
        ttk.Label(tab, textvariable=self.group_summary, wraplength=500).grid(
            sticky="w", pady=(8, 0))

    def build_diagnostics(self, tabs):
        tab = ttk.Frame(tabs, padding=12)
        tabs.add(tab, text="Diagnostics")
        tab.columnconfigure(1, weight=1)
        ttk.Label(tab, textvariable=self.selected_label, style="Title.TLabel").grid(
            row=0, column=0, columnspan=3, sticky="w", pady=(0, 8))
        for row, (label, value) in enumerate(self.values.items(), start=1):
            ttk.Label(tab, text=label).grid(row=row, column=0, sticky="w", padx=(0, 14), pady=2)
            ttk.Label(tab, textvariable=value).grid(row=row, column=1, columnspan=2, sticky="w")
        row = len(self.values) + 1
        ttk.Label(tab, text="One-way key").grid(row=row, column=0, sticky="w")
        ttk.Entry(tab, textvariable=self.key, state="readonly", width=33).grid(
            row=row, column=1, sticky="ew")
        self.key_button = ttk.Button(tab, text="Show key", command=self.toggle_key)
        self.key_button.grid(row=row, column=2, padx=(6, 0))

    def build_setup(self, tabs):
        tab = ttk.Frame(tabs, padding=12)
        tabs.add(tab, text="Setup")
        ttk.Label(tab, textvariable=self.selected_label, style="Title.TLabel").grid(
            sticky="w", pady=(0, 8))
        self.setup_buttons = {}
        for action, label in SETUP_LABELS.items():
            button = ttk.Button(tab, text=label,
                                command=lambda action=action: self.program(action))
            button.grid(sticky="w", pady=(0, 6))
            self.setup_buttons[action] = button
        ttk.Label(tab, text="PROG can add or remove the selected identity.",
                  wraplength=500).grid(sticky="w", pady=(4, 0))

    def scan_ports(self, preferred=None):
        available = devices()
        ports = [entry["port"] for entry in available]
        if preferred and preferred not in ports:
            ports.insert(0, preferred)
        self.port_select.configure(values=ports)
        candidates = [entry["port"] for entry in available
                      if (entry["vid"], entry["pid"]) == (0x303A, 0x1001)]
        if preferred:
            self.port.set(preferred)
        elif self.port.get() not in ports:
            self.port.set(candidates[0] if len(candidates) == 1 else ports[0] if len(ports) == 1 else "")
            self.port_changed()
        self.update_buttons()

    def port_changed(self, _event=None):
        self.target = None
        self.radio_ready = False
        self.supports_tilt = False
        self.supports_opener = False
        self.group_counters.clear()
        self.group_summary.set("")
        self.set_counter(None)
        self.hide_key()
        for value in self.values.values():
            value.set("—")
        self.status.set("Connect to read the controller state.")
        self.update_buttons()

    def channel_changed(self):
        if self.pending:
            return
        self.selected_label.set(channel_label(self.channel.get()))
        self.port_changed()
        if self.port.get():
            self.refresh()

    def update_buttons(self):
        idle = self.pending is None
        sending_motion = self.pending in CONTROL_LABELS and self.pending != "stop"
        self.port_select.configure(state="readonly" if idle else "disabled")
        for button in self.channel_buttons:
            button.configure(state="normal" if idle else "disabled")
        self.scan_button.configure(state="normal" if idle else "disabled")
        self.connect_button.configure(
            text="Refresh" if self.target else "Connect",
            state="normal" if idle and self.port.get() else "disabled")

        group = isinstance(self.target, GroupTarget)
        has_identity = self.target is not None and not group and self.target.source is not None
        can_send = self.radio_ready and self.target is not None
        for action, button in self.buttons.items():
            limit = 65535 if action == "stop" else 65534
            if group:
                available = any(isinstance(counter, int) and 0 <= counter < limit
                                for counter in self.group_counters.values())
            else:
                available = has_identity and self.sequence is not None and self.sequence < limit
            can_move = can_send and available
            enabled = can_move and (idle or (action == "stop" and sending_motion
                                             and self.stop_queued is None))
            if action in TILT_LABELS and not self.supports_tilt:
                enabled = False
            button.configure(state="normal" if enabled else "disabled")
        for action, button in self.setup_buttons.items():
            limit = 65533 if action == "prog" else 65534
            has_counters = self.sequence < limit if self.sequence is not None else not has_identity
            enabled = idle and can_send and not group and has_counters
            if action == "open-window":
                enabled = enabled and has_identity and self.supports_opener
            button.configure(state="normal" if enabled else "disabled")
        self.key_button.configure(state="normal" if idle and has_identity else "disabled")

    def run(self, operation, task, callback, *args):
        self.pending = operation
        self.update_buttons()
        result = self.worker.submit(task, *args)
        self.root.after(20, self.completed, result, callback)

    def completed(self, result, callback):
        if not result.done():
            self.root.after(20, self.completed, result, callback)
            return
        self.pending = None
        self.pending_target = None
        try:
            callback(result.result())
        except Exception as error:
            self.radio_ready = False
            self.hide_key()
            self.status.set(str(error))
        if self.stop_queued is not None:
            target, self.stop_queued = self.stop_queued, None
            self.send("stop", target)
        self.update_buttons()

    def refresh(self):
        port = self.port.get()
        channel = self.channel.get()
        if not port or self.pending:
            return
        self.status.set(f"Reading {channel_label(channel)}…")
        self.run("refresh", read_controller, lambda result: self.display(port, channel, result),
                 port, channel)

    def display(self, port, channel, result):
        info, identity, capture, radio, signal, system = result
        if channel == GROUP_CHANNEL:
            members = tuple(Target(port, record["channel"],
                                   record.get("source") if record.get("has_identity") else None)
                            for record in identity)
            target = GroupTarget(port, members)
            self.group_counters = {record["channel"]: record.get("last_reserved_sequence")
                                   for record, member in zip(identity, members) if member.source}
            sources = " · ".join(f"CH{member.channel} {member.source or 'empty'}"
                                 for member in members)
            self.values["Source ID"].set(sources)
            self.set_counter(None)
            self.group_summary.set(f"{len(self.group_counters)} of {len(CHANNELS)} channels configured.")
        else:
            target = Target(port, channel, identity.get("source") if identity.get("has_identity") else None)
            self.values["Source ID"].set(target.source or "—")
            self.set_counter(identity.get("last_reserved_sequence"))
        if self.target != target:
            self.hide_key()
        self.target = target
        self.supports_tilt = info.get("bench_oneway_tilt") is True
        self.supports_opener = info.get("bench_oneway_open_window") is True
        standby, state = radio.get("standby"), radio.get("marcstate")
        parked = standby in ("idle", "sleep")
        mode = "RX" if state == 13 else f"state {state}"
        if parked:
            mode = standby.upper()
        frequency = radio.get("frequency_hz")
        self.values["Radio"].set(
            f"{frequency / 1e6:.6f} MHz · {mode}"
            if frequency is not None else "Unavailable")
        self.values["Capture"].set(
            f"{'Active' if capture['active'] else 'Idle'} · {capture.get('dropped', 0)} drops")
        rssi = signal.get("rssi_half_dbm")
        self.values["RSSI"].set(f"{rssi / 2:.1f} dBm" if rssi is not None else "—")
        system = system if isinstance(system, dict) else {}
        self.values["Uptime"].set(format_uptime(system.get("uptime_ms")))
        self.values["Last reset reason"].set(system.get("reset_reason") or "—")
        self.values["Build profile"].set(info.get("profile") or "—")
        self.values["Firmware"].set(f"{info['firmware']} · {info['elf_sha256'][:12]}")
        git = info.get("git")
        revision = "Unavailable"
        if isinstance(git, dict) and isinstance(git.get("commit"), str):
            revision = git["commit"][:12]
            if git.get("dirty") is True:
                revision += " (dirty)"
        self.values["Git revision"].set(revision)
        self.radio_ready = ((state == 13 or parked) and radio.get("requested_hz") == 868950000
                            and info.get("capture_ready") is True and capture["active"] is False)
        label = channel_label(channel)
        if not self.radio_ready:
            message = "Movement requires idle capture and a ready radio tuned to 868.95 MHz."
        elif isinstance(target, GroupTarget):
            message = f"{label} ready." if self.group_counters else "No saved identities for CH6."
        elif target.source is None:
            message = f"{label} has no saved identity."
        elif self.sequence == 65535:
            message = f"{label} counter is exhausted."
        elif self.sequence == 65534:
            message = f"{label} has one counter value left for STOP."
        else:
            message = f"{label} ready."
        self.status.set(message)

    def set_counter(self, sequence):
        self.sequence = sequence if isinstance(sequence, int) else None
        self.values["Last reserved counter"].set(
            f"{self.sequence} (0x{self.sequence:04X})" if self.sequence is not None else "—")

    def move(self, action):
        if self.pending is not None:
            if (action == "stop" and self.pending in CONTROL_LABELS and self.pending != "stop"
                    and self.stop_queued is None):
                self.stop_queued = self.pending_target
                if isinstance(self.pending_target, GroupTarget):
                    self.group_cancel.set()
                self.status.set(f"{channel_label(self.pending_target.channel)} · STOP queued.")
                self.update_buttons()
            return
        if not self.radio_ready or self.target is None:
            return
        if isinstance(self.target, Target) and self.target.source is None:
            return
        if action in TILT_LABELS and not self.supports_tilt:
            return
        self.send(action, self.target)

    def program(self, action):
        if self.pending or not self.radio_ready or not isinstance(self.target, Target):
            return
        target = self.target
        label = channel_label(target.channel)
        if action == "open-window":
            if target.source is None or not self.supports_opener:
                return
            prompt = (f"Send the opener from {label}? Watch the intended blind and confirm "
                      "that only it jogs before sending PROG.")
        else:
            prompt = (f"Send the add/remove gesture from {label}? Continue after verifying that "
                      "only the intended blind is in programming mode.")
        if messagebox.askokcancel(SETUP_LABELS[action], prompt, parent=self.root):
            self.send(action, target)

    def send(self, action, target):
        self.pending_target = target
        self.status.set(f"{channel_label(target.channel)} · Sending {ACTION_LABELS[action]}…")
        if isinstance(target, GroupTarget):
            self.group_cancel.clear()
            self.run(action, transmit_group, lambda outcomes: self.display_group(action, target, outcomes),
                     target, action, self.pa_byte, self.group_cancel)
        else:
            self.run(action, transmit, lambda result: self.display_send(action, target, result),
                     target, action, self.pa_byte)

    def display_group(self, action, target, outcomes):
        if self.stop_queued is not None:
            attempted = tuple(outcome.target for outcome in outcomes if outcome.attempted)
            self.stop_queued = GroupTarget(target.port, attempted) if attempted else None
        for outcome in outcomes:
            if isinstance(outcome.sequence, int):
                self.group_counters[outcome.target.channel] = outcome.sequence
        sent = sum(outcome.sent for outcome in outcomes)
        label = ACTION_LABELS[action]
        summary = f"{label} · full transmissions {sent}/{len(outcomes)}"
        details = "\n".join(f"CH{outcome.target.channel} · {outcome.detail}"
                            for outcome in outcomes)
        if action == "stop" and len(target.members) < len(CHANNELS) and self.group_summary.get():
            self.group_summary.set(f"{self.group_summary.get()}\n\n{summary}\n{details}")
        else:
            self.group_summary.set(f"{summary}\n{details}")
        self.values["Last transmission"].set(summary)
        self.status.set(f"{channel_label(target.channel)} · {summary}.")

    def display_send(self, action, target, result):
        self.set_counter(result.get("last_reserved_sequence"))
        source = result.get("source")
        if self.target is not None and source != self.target.source:
            self.hide_key()
            self.target = Target(target.port, target.channel, source)
            self.values["Source ID"].set(source or "—")
        outcome = result["result"].replace("_", " ")
        copies = 8 if action == "prog" else 4
        details = f"{ACTION_LABELS[action]} · {outcome} · {result['copies_sent']}/{copies} copies"
        self.values["Last transmission"].set(details)
        self.status.set(f"{channel_label(target.channel)} · {details}.")

    def toggle_key(self):
        if self.key_visible:
            self.hide_key()
        elif isinstance(self.target, Target) and self.target.source and not self.pending:
            self.run("key", read_key, self.show_key, self.target)

    def show_key(self, key):
        self.key.set(key)
        self.key_visible = True
        self.key_button.configure(text="Hide key")

    def hide_key(self):
        self.key.set("Hidden")
        self.key_visible = False
        self.key_button.configure(text="Show key")

    def close(self):
        if self.pending in ACTION_LABELS:
            return
        self.hide_key()
        self.worker.shutdown(wait=False, cancel_futures=True)
        self.root.destroy()


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", help="C3 serial port. The panel can also detect it.")
    parser.add_argument("--channel", choices=SELECTABLE_CHANNELS, type=int, default=5,
                        help="Initial selected channel, default CH5.")
    parser.add_argument("--pa-byte", type=lambda value: int(value, 0), default=0x50,
                        help="CC1101 PA byte, default 0x50 for the bench module.")
    args = parser.parse_args(argv)
    if not 0 <= args.pa_byte <= 255:
        parser.error("--pa-byte must be a byte")
    try:
        root = tk.Tk()
    except tk.TclError as error:
        parser.exit(1, f"Could not open the desktop window: {error}\n")
    ControlPanel(root, args.port, args.pa_byte, args.channel)
    root.mainloop()


if __name__ == "__main__":
    main()
