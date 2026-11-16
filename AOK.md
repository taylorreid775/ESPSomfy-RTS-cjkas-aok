# A-OK blinds on this ESPSomfy-RTS fork

This fork is **cjkas ESPSomfy-RTS v3.0.13** plus **TX-only A-OK / AC136** on the same ESP32 + CC1101.

- Somfy stays at **433.42 MHz** receive (physical remotes still update position).
- Each A-OK command hops the radio to **433.92 MHz**, sends 8 OOK frames, then restores 433.42 MHz RX.
- **Kendal / CHQ7208T fan (303.73 MHz) is not supported.**

Do **not** mix A-OK and Somfy shades in the same ESPSomfy **group**.

Firmware version string: **v3.0.13-aok**. GitHub OTA from rstrouse/cjkas is disabled so a stock release cannot overwrite this build. Update with **System → Update Firmware** then **Update Application**.

## Pair an A-OK / AC136 motor

1. **Add Shade**, protocol **A-OK**, type **Roller Shade**.
2. Set **A-OK Channel** to the AC136 channel (1–6) used for that motor.
3. Leave **Remote Address** unique.
4. On the existing AC136 remote, hold **STOP** until the motor jogs (learn window ~10s).
5. Immediately send **Up** from ESPSomfy (copy-a-remote uses UP, not PROG). The motor should jog again.
6. If it does not, STOP-hold again and try **Prog**. Mark **Shade Paired**. Test Up / Stop / Down.

Home Assistant: reuse the existing ESPSomfy-RTS-HA integration. An A-OK shade is a normal cover.
