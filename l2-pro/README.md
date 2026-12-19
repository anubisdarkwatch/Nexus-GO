# Wio Tracker L2 Pro · v0.4.1 BLE companion fix

Patches on top of the published [Mesh Nexus L2 Pro v0.4.0 source](https://anubisdarkwatch.github.io/Nexus-GO/apps/Mesh-Nexus-L2-Pro-v0.4.0-source.zip). The [L2 Pro firmware workflow](../.github/workflows/l2-pro.yml) unpacks that archive from `gh-pages`, applies `patches/`, runs the host tests and builds `mesh_nexus_l2_pro`. Its artifact holds the merged `FLASH-0x0` image, the app-only image and an `L2.nx` file with the `catalog.js` entry for the web flasher.

## What failed

Testers pairing the L2 with a **XIAO ESP32-S3 + Wio SX1262** MeshCore BLE companion hit a link that never came back:

- **Stale bond.** The L2 keeps a Bluetooth bond after the first pairing. Reflashing, erasing or resetting the companion wipes its copy of that bond. Every later attempt failed encryption, showed *Check PIN, tap node* and turned off auto-reconnect. Entering the PIN again could not help, because a bonded link never asks for it. ESP32 (Bluedroid) companions such as the XIAO also drop the link instead of reporting the missing key, so the L2 cycled through *BLE disconnected* with no explanation. On v0.4.0 the only way out is a full device factory reset of the L2.
- **Repeat pairing ignored.** When the companion asked to pair again, NimBLE refused because the L2's GAP handler never answered `BLE_GAP_EVENT_REPEAT_PAIRING`.
- **Every XIAO listed as "MeshCore".** ESP32 companions advertise the UART UUID in the advertisement and their name only in the scan response, which the scanner discarded. Several kits on one bench were hard to tell apart.
- **Silent when MT Bluetooth is off.** Meshtastic starts NimBLE only with Bluetooth on and Wi-Fi off. The link screen stayed on *Waiting for BLE*.

## What v0.4.1 changes

- An encryption failure, a disconnect during pairing or an authentication error on a write while a bond exists now deletes that bond, reconnects to the same companion after 1.5 s and runs one fresh PIN pairing. The status shows *Old pairing cleared*. If the fresh pairing also fails, the L2 shows *Check PIN, tap node* as before and does not loop.
- An unauthenticated (Just Works) bond is replaced the same way, because MeshCore rejects writes without PIN pairing.
- `BLE_GAP_EVENT_REPEAT_PAIRING` deletes the old bond and retries.
- Scan-response names are attached to companions already in the BLE nodes list.
- After 30 s without NimBLE the link status reads *Turn on MT Bluetooth*.
- The header reads v0.4.1.

The host test in `lab/blehost.py` covers each recovery path and checks that a wrong PIN still stops after one retry.

## Status

Host-tested only. The CI build and the physical XIAO S3 ↔ L2 Pro pairing still need checking on hardware. Keep v0.3.9 (`L2stable`) available for rollback.

## Workaround on v0.4.0

If the L2 keeps showing *Check PIN, tap node* or *BLE disconnected* after the companion was reflashed or reset, the L2 still holds the old bond. A web flasher update writes only the app and keeps it. Clear it with a full device factory reset over USB, for example `meshtastic --factory-reset-device`. That also clears the region, channels and saved peer, so set them again. Then select the companion under **Link > BLE nodes** and enter its PIN. A XIAO with an OLED shows a new random PIN at each boot unless a fixed PIN is set in the MeshCore app.
