# Known issues and limits

- The asynchronous CC1101 settings and RMT capture path require bench validation. CC1101 output may chatter without carrier. RMT has a rearm window, glitches below the filter are omitted and timeouts can truncate the last pulse. Replay demonstrated CRC-guarded completion when the long high is present. If the capture ends before that level is recorded, the decoder leaves the frame incomplete. Queue overflow counts do not measure analog loss, hardware event loss or rearm gaps.
- Per-block RSSI and GDO2 are task-time observations. They may sample the background after the signal ends. Relative distances and identical orientation matter for comparisons.
- One receiver covers one frequency at once. Hop order and reply channels of the actual devices are unknown.
- The parser covers the common layout and the CRC-validated extra-MAC form described in [PROTOCOL.md](PROTOCOL.md). It retains original pulses and reports the standard-offset interpretation. Extended addressing or command-specific fields require more examples.
- If the host disappears, capture can continue until a stop command or reboot. USB backpressure is bounded by the device queue. After reconnect, run `iohc stop PORT` before a new session if necessary.
