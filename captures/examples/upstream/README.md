# Public byte-level fixtures

The three `phase2_*.csv` files are byte-for-byte Git blobs from [iohc-flipper at 1da1d1689e09af011ab5f4707d340510f5dd5516](https://github.com/samr037/iohc-flipper/tree/1da1d1689e09af011ab5f4707d340510f5dd5516/docs). The [upstream MIT notice](LICENSE) accompanies them. The original columns include labeled CRC results, addresses, command IDs, microsecond timestamps, receiver tuning and RSSI.

These files contain packets already unframed by the Flipper capture path. The Python tests check that every packet matches the published byte-level fields and CRC result. The host's pulse-to-byte tests use synthetic timing and retain the distinction between those two forms of evidence. No capture from the project installation is included.
