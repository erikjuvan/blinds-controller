# Open questions

- What board revision, module pin order and CC1101 oscillator are present? Do USB and SPI remain stable with the module connected?
- How closely do RMT and logic-analyzer pulse widths and boundaries agree under load? Does a long final high preserve enough information for the last UART stop bit?
- Does the exact Situo send on one or more bands? What modulation shaping, tolerances, repeat rates and command variants appear for each group and the wheel?
- Blind 5 answered two-way discovery on two channels. Which pairing window, timing and channel conditions permit it to answer key initiation? Normal one-way control in HW-086 succeeded with user-observed movement and no acknowledgment.
- Does the previously observed downstairs cross-response repeat under controlled conditions? Which local factors explain it and the absence of a jog on earlier attempts?
- What firmware/device revision determines supported tilt and position profiles, and can a later CC1101 adapter meet turnaround and regulatory requirements on a single authorized test motor?
- Does blind 5 retain ordinary C3 control through a motor power cycle, how much variation in range and orientation can the current waveform tolerate, and how should a future multi-blind schema migrate its live identity and counter? [Working baseline](STATUS.md#verified-baseline)
