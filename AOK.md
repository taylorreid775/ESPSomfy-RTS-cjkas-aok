# A-OK blinds on this ESPSomfy-RTS fork

This fork is **cjkas ESPSomfy-RTS v3.0.13** plus **TX & RX A-OK / AC136** support on the same ESP32 + CC1101 transceiver.

## Monitoring Strategy: A-OK vs Somfy

Because Somfy RTS shades use internal hardware limit switches (0% or 100%), they do not require software-timed dead-reckoning. A-OK shades, however, require accurate dead-reckoning percentages to calculate the exact travel time needed to reach intermediate/favorite positions (e.g. 50% or halfway via Alexa / Home Assistant).

- **Recommended Setup (Monitor A-OK):** Set Radio **Base Frequency** to **433.92 MHz** (use the "A-OK 433.92" preset button in Radio Settings).
  - The CC1101 continuously listens on **433.92 MHz** and decodes physical AC136 remote commands (`Up`, `Down`, `Stop`), keeping the shade's `currentPos` accurate in real-time.
  - When a Somfy command is triggered (via Alexa or HA), the ESP automatically hops to **433.42 MHz**, transmits the Somfy RTS frame, and immediately returns to **433.92 MHz** RX.
- **Legacy Setup (Monitor Somfy):** Set Radio **Base Frequency** to **433.42 MHz**. The ESP monitors Somfy RTS remotes and hops to 433.92 MHz only when transmitting A-OK frames.

Do **not** mix A-OK and Somfy shades in the same ESPSomfy **group**.

Firmware version string: **v3.0.13+aok**. GitHub OTA from upstream is disabled so stock releases cannot overwrite this custom build. Update with **System → Update Firmware** then **Update Application**.

## Linking an AC136 Physical Remote for Position Tracking

1. Open the A-OK shade in ESPSomfy web UI.
2. Click **Link Remote**.
3. Press any button on your physical AC136 remote on the appropriate channel.
4. The ESP intercepts the 65-bit A-OK frame on 433.92 MHz, captures the remote ID and channel mask, and links it to the shade.
5. Moving the blind with the physical remote now drives real-time movement tracking on the ESP, ensuring intermediate positioning remains perfectly calibrated.

## Pair an A-OK / AC136 motor

1. **Add Shade**, protocol **A-OK**, type **Roller Shade**.
2. Set **A-OK Channel** to the AC136 channel (1–6) used for that motor.
3. Leave **Remote Address** unique (virtual address).
4. On the existing AC136 remote, hold **STOP** until the motor jogs (learn window ~10s).
5. Immediately send **Up** from ESPSomfy (copy-a-remote uses UP, not PROG). The motor should jog again.
6. If it does not, STOP-hold again and try **Prog**. Mark **Shade Paired**. Test Up / Stop / Down.

Home Assistant: reuse the existing ESPSomfy-RTS-HA integration. An A-OK shade is a normal cover.
