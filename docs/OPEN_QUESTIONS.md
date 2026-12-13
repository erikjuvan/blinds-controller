# Open questions

- What board revision, module pin order and CC1101 oscillator are present? Do USB and SPI remain stable with the module connected?
- How closely do RMT and logic-analyzer pulse widths and boundaries agree under load? Does a long final high preserve enough information for the last UART stop bit?
- Does the exact Situo send on one or more bands? What modulation shaping, tolerances, repeat rates and command variants appear for each group and the wheel?
- Do the comparable and local J406 units show source-attributable 2W RF activity, and over what channels and response windows? Does a 1W reference operate without motor-originated traffic?
- Does the previously observed downstairs cross-response repeat under controlled conditions? Which local factors explain it and the absence of a jog on earlier attempts?
- What firmware/device revision determines supported tilt and position profiles, and can a later CC1101 adapter meet turnaround and regulatory requirements on a single authorized test motor?
- Can an isolated upstairs J406 enter its supported two-way pairing window with the existing limits and associations intact? The reported J406 pairing was preceded by one-way remote traffic and included traffic on 868.95 and 869.85 MHz. The local Situo is unreliable, and the upstairs drive's supply, individual address and enrollment state have yet to be verified. [Upstream J406 report](https://github.com/laberning/home_io_control/issues/19)
