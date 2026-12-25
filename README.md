# Mesh Nexus + Nexus GO

[Open Mesh Nexus](https://anubisdarkwatch.github.io/Nexus-GO/nexus.html) · [Hardware](https://anubisdarkwatch.github.io/Nexus-GO/nexus.html#devices) · [Software](https://anubisdarkwatch.github.io/Nexus-GO/nexus.html#downloads) · [Diagnostics &amp; Log Scrubber](https://anubisdarkwatch.github.io/Nexus-GO/diagnostics.html) · [Developer guide](https://anubisdarkwatch.github.io/Nexus-GO/developer.html)

The ecosystem homepage lives at nexus.html. The root and all previous board links still open the flasher. Choose a setup for your goal, search the 28 chapters and print individual chapters in the guide. See [domain preparation](DEPLOYMENT.md) for the planned subdomain.

## USB Web Flasher v1.9.9

Choose your device, select a setup, then connect by USB. The guided flasher shows only the options for that device. [Advanced & restore](https://anubisdarkwatch.github.io/Nexus-GO/advanced.html) keeps the full version selector, Dual-Boot OTA **Slot A/B** switching, and backup recovery.

- **CH340 auto-reboot & post-flash boot check:** On ThinkNode M9, the flasher pulses hardware reset after writing and listens briefly at 115200 baud to confirm the firmware booted cleanly.
- **Interrupted-write recovery:** If power or USB drops mid-flash, reopening the flasher shows a recovery banner linking straight to backup restore.
- **Local Diagnostics & Log Scrubber:** [diagnostics.html](https://anubisdarkwatch.github.io/Nexus-GO/diagnostics.html) captures 115200-baud ESP32 boot logs over Web Serial and redacts messages, PINs, passwords, GPS coordinates, IPs, MACs, keys, and node IDs 100% locally (`connect-src 'none'`).

For a new L2 Remote pair, choose [Connect to a D1001](https://anubisdarkwatch.github.io/Nexus-GO/#L2-remote) and **Create a new pair**. Save one private .nxprofile, then use it on both devices. The second device can reuse it in the same tab. Load your existing profile to preserve pairing. For Atlas and LAN modes together, use the full D1001 setup kit.

[Search the Field Guide](https://anubisdarkwatch.github.io/Nexus-GO/docs.html) · [Download the illustrated PDF](./Mesh-Nexus-Field-Guide-v1.4.0.pdf)

[Open the flasher](https://anubisdarkwatch.github.io/Nexus-GO/) in desktop Chrome or Edge. Use a USB data cable and one supported device. Unplug both gateway radios. Follow the model-specific boot instructions. Save the full flash backup under a new name before confirming any write. The combined USB workflow has passed simulated tests. Physical flashing still needs verification.

| Device | Build | Notes |
| --- | --- | --- |
| [Tanmatsu](./#Tanmatsu) | 0.1.0-beta.2 | 16 MB early P4 with Meshtastic C6. Choose AppFS or standalone USB. |
| [Universal Bridge](https://anubisdarkwatch.github.io/Nexus-GO/#Universal) | 0.1.0-beta.1 | Generic ESP32-S3, standard SPI flash, automatic 4 / 8 / 16 MB selection |
| [XIAO S3 Micro Bridge](https://anubisdarkwatch.github.io/Nexus-GO/#Micro) | 0.1.0-beta.1 | Bare 8 MB board, external Meshtastic TCP and MeshCore BLE radios |
| [Seeed Wio Tracker L2 Pro](https://anubisdarkwatch.github.io/Nexus-GO/#L2) | 0.8.11-aio All-in-One or 0.4.3 / 0.4.3R BLE Bridge | 16 MB, SX1262 · Standalone Touch QWERTY MT+MC (Custom RF SF/BW/CR, US/EU/UK/ANZ, GitHub Cloud OTA) or BLE bridge |
| [Elecrow ThinkNode M9](https://anubisdarkwatch.github.io/Nexus-GO/#M9) | 0.8.11-aio All-in-One or 0.4.1 BLE Bridge | 16 MB, LR1110 + 37-key QWERTY · Standalone MT+MC (Custom RF SF/BW/CR, US/EU/UK/ANZ, GitHub Cloud OTA) or BLE bridge |
| [LILYGO T-Deck Plus](https://anubisdarkwatch.github.io/Nexus-GO/#Deck) | 0.8.11-comm All-in-One or 0.7.0-dev RX | 16 MB, SX1262 · Standalone MT+MC communicator (Custom RF SF/BW/CR, US/EU/UK/ANZ, GitHub Cloud OTA) or Field Receiver |
| Meshnology W10 LAB | 0.4.0-atlas | 16 MB, E22-900MM22S |
| Seeed 1.47-inch Nano Vision | 0.7.0 | XIAO ESP32-S3 Plus, 16 MB |
| M5Stack Tab5 Atlas | 0.2.0 | Early P4 v0.1–1.x, 16 MB |
| Seeed reTerminal D1001 | 0.3.0 Command Center, 0.2.0 Nano Live or 0.1.1 demo | P4 v0.1–1.x or v3.1–3.x, 16 or 32 MB |
| Seeed XIAO ESP32-S3 + Wio SX1262 B2B | 0.2.3-dev | Separate serial receiver, 8 MB |

Use the US 915 MHz receiver builds with the correct hardware and antennas. The flasher does not install the desktop bridge, gateway radio firmware or C6 companion firmware.

### Appearance

The splash uses the Mesh Nexus Command Center logo, animation, Orbitron type, and hieroglyph artwork. Click the splash or press Escape to skip it. Use **Replay intro** on the banner to watch it again without losing your selection.

Select the palette icon in the header to turn the startup intro on or off or choose a rain preset. Preferences stay in this browser. System reduced motion takes priority. USB work pauses the animated effects. The flasher version is separate from each firmware version.

### Tanmatsu v0.1.0-beta.2

[Choose a startup mode](./#Tanmatsu) · [Guide](./docs.html#tanmatsu) · [Source and tests](https://github.com/anubisdarkwatch/Nexus-GO/tree/main/devices/tanmatsu)

Press the top-row red × (F1) to switch between Nexus and the integrated Meshtastic view while bridging continues. F2 opens known nodes and F3 selects channels. For a 16 MB ESP32-P4 v0.1–1.x with the C6 already configured for Meshtastic. Launcher users install the AppFS binary via BadgeLink. The separate standalone USB path replaces the P4 frontend and partitions after saving a verified backup. The optional MeshCore connection needs a dedicated 3.3 V UART companion. Hardware testing is pending.

### ESP32-S3 Universal Bridge beta

[Flash a generic ESP32-S3](https://anubisdarkwatch.github.io/Nexus-GO/#Universal) · [USB setup](https://anubisdarkwatch.github.io/Nexus-GO/universal.html) · [Requirements and recovery](https://anubisdarkwatch.github.io/Nexus-GO/docs.html#universal) · [Manual factory ZIP](./apps/Mesh-Nexus-Universal-Bridge-v0.1.0-beta.1.zip)

The flasher matches the image to the detected 4, 8 or 16 MB capacity. Use a standard SPI flash board with native USB or UART0 and free serial pins. Leave octal-flash boards and integrated devices with conflicting pins out of this beta. Physical tests are pending. Both radios stay on their existing firmware. The dedicated MeshCore BLE companion queue is consumed even while paused.

### XIAO S3 Micro Bridge beta

[Install on a spare bare 8 MB XIAO](https://anubisdarkwatch.github.io/Nexus-GO/#Micro) · [USB setup](https://anubisdarkwatch.github.io/Nexus-GO/micro.html) · [Guide](https://anubisdarkwatch.github.io/Nexus-GO/docs.html#micro) · [Factory image and source](./apps/Mesh-Nexus-Micro-Bridge-v0.1.0-beta.1.zip)

Keep both radios on native firmware. Verify the Meshtastic radio supports TCP 4403. Use a dedicated MeshCore BLE companion because its pending messages are read even while paused. This is a separate firmware from the XIAO + Wio receiver. Hardware testing is pending.

### Wio Tracker L2 Pro

Choose [Bridge two radios](https://anubisdarkwatch.github.io/Nexus-GO/#L2-channels) for **v0.4.3 Standalone**. On a fresh device this initializes the filesystem and resets settings. Supported upgrades replace only the application. If you expected an update and see a full installation, cancel and check your backup.

For [v0.4.3R D1001 Remote](https://anubisdarkwatch.github.io/Nexus-GO/#L2-remote), start with an existing L2 bridge. Both versions support upgrades from v0.3.9, v0.4.0, v0.4.1 and v0.4.2R. Keep Meshtastic Wi-Fi off when using Remote. Use the original private D1001.nxprofile with your Command Center v0.3.0. A paired display needs no reflash. Open Connections → L2 Remote on the D1001, then Channels → D1001 on the L2 to allow controls. Switching to Standalone removes remote support.

**MeshCore pairing** — Open Channels → BLE nodes → PIN. Tap or hold the up and down arrows for each digit. Choose Use PIN, then tap your companion. Cancel discards the edits.

[Pairing guide](https://anubisdarkwatch.github.io/Nexus-GO/docs.html#l2) · [Offline updater](./apps/Mesh-Nexus-L2-Pro-v0.4.3-Offline.zip) · [Source and tests](./apps/Mesh-Nexus-L2-Pro-v0.4.3-source.zip)

After restart, verify the Meshtastic region, then open Channels → BLE nodes (Link on v0.3.9 or v0.4.0) and pair a MeshCore companion. Confirm the intended channels before enabling forwarding. Keep other bridges on that channel pair paused. Verify delivery on both receiving devices.

### Elecrow ThinkNode M9 v0.4.1 (Beta)

[Flash ThinkNode M9](https://anubisdarkwatch.github.io/Nexus-GO/#M9) · [Advanced & restore](https://anubisdarkwatch.github.io/Nexus-GO/advanced.html#M9) · [Setup & keypad guide](https://anubisdarkwatch.github.io/Nexus-GO/docs.html#m9) · [Quick-start notes](https://anubisdarkwatch.github.io/Nexus-GO/advanced.html#m9guide)

Standalone Meshtastic ↔ MeshCore BLE bridge and on-device QWERTY communicator for Elecrow’s ESP32-S3-R8 + LR1110 handheld. Connect over USB-C (install the WCH CH340 driver if no port appears) and save the verified 16 MB `.nxb` backup before writing so stock firmware can be restored via **Advanced & restore** (existing v0.4.0 units upgrade app-only while preserving settings). Navigate with **Arrows + Enter + Del**, press **W** / **C** (or select **Send**) on Home to compose and transmit directly to **MT**, **MC**, or **BOTH** (works even while bridging is paused), type BLE pairing PIN digits (`0–9`) directly, press **Mute** for GPIO 9 piezo chimes, and **hold FM (Cancel)** to return to Mesh Nexus from native MT UI.

### Software

[Apps](https://anubisdarkwatch.github.io/Nexus-GO/#apps) includes Mesh Nexus USB v0.6.0, the Pi 5 Whisplay Plus preview and the legacy Windows USB Relay. Extract the chosen archive first. Follow its included setup instructions. The L2 Pro [v0.4.3 and v0.4.3R source](./apps/Mesh-Nexus-L2-Pro-v0.4.3-source.zip) includes build notes. The firmware incorporates Meshtastic under GPLv3. See [licenses](./licenses/).

### D1001 Command Center v0.3.0

[Release source](https://github.com/anubisdarkwatch/Nexus-GO/tree/main/devices/reterminal-d1001) · [Setup kit](./apps/Mesh-Nexus-D1001-Command-Center-v0.3.0.zip) · [Printable Pi setup](./Mesh-Nexus-Pi5-Whisplay-Plus-Setup.pdf)

For a standalone two-radio Wi-Fi bridge or a remote screen, run the setup kit and load private/D1001.nxprofile. Include your original Nano key during setup if also using Atlas. Keep all private outputs offline. L2 Remote pairs with the L2 Pro v0.4.3R. The previous Nano Live v0.2.0 is a legacy option.

[Connect Atlas](https://anubisdarkwatch.github.io/Nexus-GO/docs.html#d-live) to Nano Vision v0.7.0 with the original .nxkey. Turn the Tab5 off first because Nano supports a single Wi-Fi display. Check for NANO LIVE and compare Links and reception counts. Both P4 targets compiled. Live Wi-Fi and screen behavior still need hardware verification.

The [D1001 demo](https://anubisdarkwatch.github.io/Nexus-GO/#D1001) starts rotated 180° relative to v0.1.0. Tap **System → Flip screen** below Brightness to change it. The screen and touch rotate together. The device remembers your choice on restart. Hold a blank area for four seconds to recalibrate if needed. The offline demo was verified on hardware.

### First group

Create a new .nxkey once. Load that same file for Deck, W10, Nano Vision and Tab5 or D1001 Nano Live. Keep it private. Each group is independent of the desktop lab and test kits. Changing the key replaces wireless pairing, including on app-only updates. Keep your original installer to maintain an existing pairing. The L2 Pro, ThinkNode M9, D1001 offline demo and XIAO + Wio do not need this file.

### Recovery

Use Restore with the same board and its original .nxb file. The site saves a separate backup of the current flash before restoring. A full install or restore can replace firmware and settings. Back up SD cards separately. Do not post any keys, backups or private firmware.

### Deployment and privacy

This branch contains a static GitHub Pages site. Serve its root over HTTPS, or use localhost for development. All dependencies are included. The browser fetches templates from this site and handles pairing, backups and flashing locally. No installer service or Python runtime is required.

The compressed .nx assets are templates for this site only. **Do not flash them directly.** Linked templates contain empty credential slots and an invalid trailer. The browser validates each asset against catalog.js, derives separate credentials from a random local seed, populates fixed-length fields, then rebuilds the ESP application checksum and SHA-256 trailer. ESP flash writes require a valid chip, supported layout and user confirmation. Chip detection alone cannot prove the exact board model.

The bundled vendor module uses esptool-js 0.7.1, fflate 0.8.2 and @noble/hashes 1.8.0. See licenses for notices. The existing device links #Deck, #Lab, #Tab, #Nano, #D1001 and #Xiao still work. Use #L2 or #M9 for the portable bridges.

### Self-hosting

Extract the site archive to an empty folder. Serve the folder containing index.html unchanged from an HTTPS static server with JavaScript module MIME types enabled. To use your own PC, open a terminal in the extracted folder and run `py -m http.server 8000 --bind 127.0.0.1` on Windows or `python3 -m http.server 8000 --bind 127.0.0.1` on macOS or Linux. Open http://127.0.0.1:8000/ in desktop Chrome or Edge. Double-clicking index.html cannot load the modules. Keep personal keys and backups outside the served folder.

Use `sha256sum -c checksums.txt` from the root on Linux to check the included files. Keep catalog.js and firmware in sync. For a new release, update the asset query versions in index.html, ui.js and engine.js and regenerate checksums before deployment.

### License

Copyright (C) 2026 Anubis Darkwatch.

Mesh Nexus and Nexus GO are licensed under the **GNU General Public License v3.0 (GPL-3.0)** — see [LICENSE](LICENSE) and [licenses/](licenses/) for third-party notices. Matching firmware source code is published at [github.com/anubisdarkwatch/Nexus-GO](https://github.com/anubisdarkwatch/Nexus-GO).

