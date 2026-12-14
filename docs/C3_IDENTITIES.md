# C3 enrolled channel identities

Live USB readback completed at `2026-12-14T12:53:33Z`. The IDs match the verified enrollments in [project status](STATUS.md#verified-baseline).

| Channel | Blind | Source ID (hex) | Key (hex) | Last reserved counter (decimal) |
| --- | --- | --- | --- | ---: |
| CH1 | 1 | `47B1A5` | `D4BB988860E45113D33CD8DFAA853B7A` | 42 |
| CH2 | 2 | `59D0FB` | `13940C8FBB3449CD6F4819FD0C84EA6D` | 62 |
| CH3 | 3 | `689A9D` | `66FC66174B2BFCCDC150DB3F16B9AD54` | 46 |
| CH4 | 4 | `52F807` | `5137311B50856A01810176CEED225ADC` | 30 |
| CH5 | 5 | `51039D` | `537808B90B1E51D04AE131E63FAE3BFA` | 84 |

The counters are snapshots of the last values reserved in the C3's NVS. A new command can advance its counter even if transmission fails. Refresh the snapshot after using the controller.

The bench firmware can export identity records over USB. Restoring these records to a replacement board still requires an import implementation and a hardware migration test. [Identity migration notes](ONE_WAY_QA.md#q13-could-we-move-the-id-key-and-counter-to-a-fresh-c3)
