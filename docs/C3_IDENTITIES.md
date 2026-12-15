# C3 enrolled channel identities

Live USB readback completed at `2026-12-14T13:10:00Z`. The IDs match the verified enrollments in [project status](STATUS.md#verified-baseline).

| Channel | Blind | Source ID (hex) | Last reserved counter (decimal) |
| --- | --- | --- | ---: |
| CH1 | 1 | `47B1A5` | 45 |
| CH2 | 2 | `59D0FB` | 63 |
| CH3 | 3 | `689A9D` | 47 |
| CH4 | 4 | `52F807` | 31 |
| CH5 | 5 | `51039D` | 85 |

The counters are snapshots of the last values reserved in the C3's NVS. A new command can advance its counter even if transmission fails. Refresh the snapshot after using the controller.

Keep enrollment keys in a private backup. The bench firmware can export identity records over USB. Restoring these records to a replacement board still requires an import implementation and a hardware migration test. [Identity migration notes](ONE_WAY_QA.md#q13-could-we-move-the-id-key-and-counter-to-a-fresh-c3)
