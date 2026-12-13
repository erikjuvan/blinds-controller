# TODO

## Multiple blind channels

- [ ] Replace the single identity record with versioned per-channel storage. Migrate the current blind 5 identity into channel 1 with its key and last reserved counter intact. Keep the migration repeatable after interruption.
- [ ] Support up to five individually enrolled blind channels. Keep channel numbers separate from blind names and handset groups. Verify one additional blind first, then confirm independent control with both blinds powered before expanding.
- [ ] Add channel 6 as an All blinds target that sends an action through each configured individual identity and reports per-blind transmit results. Measure group timing and STOP latency. Consider a separate shared RF identity only if a single group transmission is needed. It would occupy another control-point slot on each drive. The J406 guide specifies nine total control points and associated sensors per drive. [Somfy specifications](https://device.report/m/4d41c8c9b6a8a4d67d110869c2b4c610e5207e25cad78eabd552669ae9b2a316.pdf#page=19)

## Situo controls in Python

- [ ] Use the unmerged desktop-controls branch as the starting point for UP, DOWN, STOP and both tilt directions. Report transmit status separately from confirmed movement.
- [ ] Verify favorite recall, favorite save and opening the programming window on one authorized drive before enabling them in the app. Document each result against the Situo capture. Keep enrollment and changes to the saved favorite explicit. [Situo control reference](docs/PROTOCOL.md#situo-control-reference-for-blind-5)

## C3 control over Wi-Fi

- [ ] Extract the one-way operations from the USB handler into a transport-independent interface. Accept typed actions and return structured results. Preserve counter reservation, RF timing, transmit results and the return to receive mode.
- [ ] Give USB and HTTP a shared execution path that serializes access to the CC1101, RMT capture and the stored identity. Keep the existing USB commands and response format working with the Python tools.
- [ ] Add an opt-in `supermini-wifi` build profile with station-mode provisioning, an authenticated HTTP API and USB diagnostics. Keep the current build profiles selectable. Check binary size and preserve the NVS partition layout. Make identity generation use the active Wi-Fi entropy source while Wi-Fi runs. [ESP-IDF random number generation](https://docs.espressif.com/projects/esp-idf/en/v5.5.4/esp32c3/api-reference/system/random.html)
- [ ] Expose channel discovery, status, UP, DOWN, STOP and both tilt directions over HTTP. Keep PROG an explicit enrollment operation. Map an RF send result to transmission status and use the same enrolled C3 identities across interfaces.
- [ ] Verify request ordering from both interfaces, recovery from interrupted requests, coexistence with capture, and counter continuity after reboot. Design network capture streaming separately if needed.

[Current firmware boundaries and rationale](docs/ONE_WAY_QA.md#q19-can-the-c3-accept-commands-from-usb-and-a-future-http-interface)
