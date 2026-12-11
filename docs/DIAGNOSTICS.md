# Passive diagnostics

The toolkit observes the installation without changing motor settings. Start with the working downstairs reference only with permission. Use normal front-panel actions. During this investigation leave PROG, A/M mode, limits, enrollments and factory reset untouched. For ordinary power-cycle experiments use existing, authorized controls. The toolkit has no mains connection.

## Record the baseline

Create `captures/local/`. Substitute the port from `iohc ports` and use a unique filename each time. These examples assume the host environment is active.

```text
iohc info COM7
iohc status COM7
iohc registers COM7
iohc rssi COM7 --watch
iohc configure COM7 frequency 868950000
iohc capture COM7 captures/local/background_868950.jsonl --label background_rf_activity --seconds 60
iohc summarize captures/local/background_868950.jsonl
```

Record UTC timestamps, firmware hash, configuration/registers, module and antenna, remote exterior part number and battery, distance, height, orientation, location and which people/devices operated. Note changes of placement or nearby radio activity. Repeat at 868250000 and 869850000 with no button activity. Compare per-frequency raw activity rates and RSSI/carrier behavior using the same dwell. Count background noise and undecoded activity separately from valid protocol frames.

## Reference and local remote comparison

1. Begin at 868.95 MHz with the known working remote and a clear line of sight. Start a session such as `reference_remote_channel_1_down` and record at least five ordinary DOWN presses spaced several seconds apart. Observe which blind moved and note observation times. Use STOP as needed during normal operation.
2. Repeat UP, DOWN and MY/STOP across all five groups. Record short and user-normal longer presses separately. Record the wheel in both directions and note direction, detents and movement. Repeat trials at each other nominal centre with equal exposure. A selected remote group is distinct from an RF channel. The Situo Pure II also has a per-group operating mode, separate from the front Auto/Manual selector. In the Somfy guide, mode 1 disables the wheel and mode 3 enables slat adjustment for exterior Venetian blinds. To read the selected group's mode, the guide specifies a single brief press of the rear button marked E. Record the printed number beside the lit rear LED and its physical position separately. Repeated presses can change the setting. [Somfy Pure II manual, §§4.2 and 5.1](https://service.somfy.com/downloads/bc_v5/5144842asituo_variation_1_5_am_io_-fr-en-.pdf#page=1)
3. Repeat with the local remote at matching distance, orientation, antenna, tuning and capture time using labels such as `local_remote_channel_1_up` and `local_remote_channel_2_stop`. Record LED behavior and compare button and wheel events to the background.
4. Save the original JSONL. Produce distinct derived files using `iohc decode SOURCE OUTPUT` and `iohc export SOURCE OUTPUT --format csv`. Compare CRC-valid frame counts, candidate CRC failures, RSSI, centres, symbol intervals, lengths, source/destination groups, commands, sequence changes, identical repeats and inter-frame intervals. Keep both authentic-looking frames and undecodable raw traffic as evidence.

If there is clear GDO0 activity yet no frames, compare logic-analyzer timings with the RMT file and try offline `--invert` or `--bitrate`. Then check bandwidth and centre around the baseline, changing one setting per session. A contemporaneous known-good SDR/rtl_433 trace is valuable. Lack of CRC-valid packets during drops or unclear activity leaves the test inconclusive.

## Motors and inference

- Passively observe a working motor during a normal authorized command and an ordinary single power cycle. Capture before the event and extend the post-event window. Write down which motor/supply cycled and what moved. Repeat per centre or use a wider-band reference if correlation across channels matters. Use labels such as `working_motor_power_on`.
- Repeat the same trials on the non-working installation as `faulty_motor_power_on`. Check known remote addresses against other traffic and corroborate any attributed motor frame by timing, direction, recurrence and isolation. A valid CRC establishes that the received frame passed its integrity check.
- Consider a motor reply absent only for the measured window and frequencies. A 1W controller can operate a compatible motor without a visible response. Use a known-working control and equivalent configuration before comparing silence. Shared power, downstream behavior, interference, remote memory/association, mechanical protection and end limits remain distinct hypotheses.
- Record dates, raw paths and precise results in [EXPERIMENTS.md](EXPERIMENTS.md). List unresolved hypotheses with evidence for and against. No remote or motor procedures that change configuration belong in these sessions.
