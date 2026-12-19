# Mesh Nexus + Nexus GO

[Open Mesh Nexus](https://anubisdarkwatch.github.io/Nexus-GO/nexus.html) · [Hardware](https://anubisdarkwatch.github.io/Nexus-GO/nexus.html#devices) · [Software](https://anubisdarkwatch.github.io/Nexus-GO/nexus.html#downloads) · [Developer guide](https://anubisdarkwatch.github.io/Nexus-GO/developer.html)

The ecosystem homepage lives at nexus.html. The root and all previous board links still open the flasher. Choose a setup for your goal, search the 24 chapters and print individual chapters in the guide. See [domain preparation](DEPLOYMENT.md) for the planned subdomain.

## USB Web Flasher v1.5.0

Choose your device, select a setup, then connect by USB. The guided flasher shows only the options for that device. [Advanced & restore](https://anubisdarkwatch.github.io/Nexus-GO/advanced.html) keeps the full version selector and backup recovery.

For a new L2 Remote pair, choose [Connect to a D1001](https://anubisdarkwatch.github.io/Nexus-GO/#L2-remote) and **Create a new pair**. Save one private .nxprofile, then use it on both devices. The second device can reuse it in the same tab. Load your existing profile to preserve pairing. For Atlas and LAN modes together, use the full D1001 setup kit.

[Search the Field Guide](https://anubisdarkwatch.github.io/Nexus-GO/docs.html) · [Download the illustrated PDF](./Mesh-Nexus-Field-Guide-v1.4.0.pdf)

[Open the flasher](https://anubisdarkwatch.github.io/Nexus-GO/) in desktop Chrome or Edge. Use a USB data cable and one supported device. Unplug both gateway radios. Follow the model-specific boot instructions. Save the full flash backup under a new name before confirming any write. The combined USB workflow has passed simulated tests. Physical flashing still needs verification.

| Device | Build | Notes |
| --- | --- | --- |
| [Seeed Wio Tracker L2 Pro](https://anubisdarkwatch.github.io/Nexus-GO/#L2) | 0.4.0 bridge, 0.3.9 field tested, 0.4.1 and 0.4.2R beta | 16 MB, Meshtastic ↔ MeshCore BLE |
| LILYGO T-Deck Plus | 0.7.0-dev | 16 MB, SX1262 |
| Meshnology W10 LAB | 0.4.0-atlas | 16 MB, E22-900MM22S |
| Seeed 1.47-inch Nano Vision | 0.7.0 | XIAO ESP32-S3 Plus, 16 MB |
| M5Stack Tab5 Atlas | 0.2.0 | Early P4 v0.1–1.x, 16 MB |
| Seeed reTerminal D1001 | 0.3.0 Command Center, 0.2.0 Nano Live or 0.1.1 demo | P4 v0.1–1.x or v3.1–3.x, 16 or 32 MB |
| Seeed XIAO ESP32-S3 + Wio SX1262 B2B | 0.2.3-dev | Separate serial receiver, 8 MB |

Use the US 915 MHz receiver builds with the correct hardware and antennas. The flasher does not install the desktop bridge, gateway radio firmware or C6 companion firmware.

### Appearance

The splash uses the Mesh Nexus Command Center logo, animation, Orbitron type, and hieroglyph artwork. Click the splash or press Escape to skip it. Use **Replay intro** on the banner to watch it again without losing your selection.

Select the palette icon in the header to turn the startup intro on or off or choose a rain preset. Preferences stay in this browser. System reduced motion takes priority. USB work pauses the animated effects. The flasher version is separate from each firmware version.

### Wio Tracker L2 Pro

The [D1001 Remote beta](https://anubisdarkwatch.github.io/Nexus-GO/#L2-remote) and [Channels beta](https://anubisdarkwatch.github.io/Nexus-GO/#L2-channels) are opt-in, application-only updates for existing L2 Pro installations. Start with a published v0.3.9 or v0.4.0. The device must pass the layout and firmware checks. Keep your verified backup private.

For v0.4.2R, load the same D1001.nxprofile used with Command Center v0.3.0. Turn off Meshtastic Wi-Fi. On the D1001 open Connections → L2 Remote. On the L2 verify both channels, then open Channels → D1001 and allow controls if needed. Pairing data stays local. Only the hotspot and remote fields enter the L2 image. The public template cannot be flashed as-is. Choose v0.4.1 to remove remote support and retain Channels, or restore the original backup.

[Pairing guide](https://anubisdarkwatch.github.io/Nexus-GO/docs.html#l2) · [Offline updater and recovery](./apps/Mesh-Nexus-L2-Pro-D1001-v0.4.2R-Offline.zip) · [Source and tests](./apps/Mesh-Nexus-L2-Pro-v0.4.2R-source.zip). Physical Wi-Fi, BLE and LoRa coexistence still needs field testing.

Use v0.3.9 to stay with the field-tested firmware or select v0.4.0 beta for the new features. On a matching Mesh Nexus layout with a known primary app, the browser writes only the app at 0x10000. A fresh install starts at 0x0, initializes the filesystem and resets local preferences and pairings. Check the review carefully. Cancel if you expected an update and see a full installation.

After restart, verify the Meshtastic region, then open Channels → BLE nodes (Link on v0.3.9 or v0.4.0) and pair a MeshCore companion. Confirm the intended channels before enabling forwarding. Keep other bridges on that channel pair paused. Verify delivery on both receiving devices.

### Software

[Apps](https://anubisdarkwatch.github.io/Nexus-GO/#apps) includes Mesh Nexus USB v0.6.0, the Pi 5 Whisplay Plus preview and the legacy Windows USB Relay. Extract the chosen archive first. Follow its included setup instructions. The L2 Pro [v0.4.0 source](./apps/Mesh-Nexus-L2-Pro-v0.4.0-source.zip) includes build notes. The firmware incorporates Meshtastic under GPLv3. See [licenses](./licenses/).

### D1001 Command Center v0.3.0

[Release source](https://github.com/anubisdarkwatch/Nexus-GO/tree/main/devices/reterminal-d1001) · [Setup kit](./apps/Mesh-Nexus-D1001-Command-Center-v0.3.0.zip) · [Printable Pi setup](./Mesh-Nexus-Pi5-Whisplay-Plus-Setup.pdf)

For a standalone two-radio Wi-Fi bridge or a remote screen, run the setup kit and load private/D1001.nxprofile. Include your original Nano key during setup if also using Atlas. Keep all private outputs offline. L2 Remote pairs with the L2 Pro v0.4.2R beta. The previous Nano Live v0.2.0 is a legacy option.

[Connect Atlas](https://anubisdarkwatch.github.io/Nexus-GO/docs.html#d-live) to Nano Vision v0.7.0 with the original .nxkey. Turn the Tab5 off first because Nano supports a single Wi-Fi display. Check for NANO LIVE and compare Links and reception counts. Both P4 targets compiled. Live Wi-Fi and screen behavior still need hardware verification.

The [D1001 demo](https://anubisdarkwatch.github.io/Nexus-GO/#D1001) starts rotated 180° relative to v0.1.0. Tap **System → Flip screen** below Brightness to change it. The screen and touch rotate together. The device remembers your choice on restart. Hold a blank area for four seconds to recalibrate if needed. The offline demo was verified on hardware.

### First group

Create a new .nxkey once. Load that same file for Deck, W10, Nano Vision and Tab5 or D1001 Nano Live. Keep it private. Each group is independent of the desktop lab and test kits. Changing the key replaces wireless pairing, including on app-only updates. Keep your original installer to maintain an existing pairing. The L2 Pro, D1001 offline demo and XIAO + Wio do not need this file.

### Recovery

Use Restore with the same board and its original .nxb file. The site saves a separate backup of the current flash before restoring. A full install or restore can replace firmware and settings. Back up SD cards separately. Do not post any keys, backups or private firmware.

### Deployment and privacy

This branch contains a static GitHub Pages site. Serve its root over HTTPS, or use localhost for development. All dependencies are included. The browser fetches templates from this site and handles pairing, backups and flashing locally. No installer service or Python runtime is required.

The compressed .nx assets are templates for this site only. **Do not flash them directly.** Linked templates contain empty credential slots and an invalid trailer. The browser validates each asset against catalog.js, derives separate credentials from a random local seed, populates fixed-length fields, then rebuilds the ESP application checksum and SHA-256 trailer. ESP flash writes require a valid chip, supported layout and user confirmation. Chip detection alone cannot prove the exact board model.

The bundled vendor module uses esptool-js 0.7.1, fflate 0.8.2 and @noble/hashes 1.8.0. See licenses for notices. The existing device links #Deck, #Lab, #Tab, #Nano, #D1001 and #Xiao still work. Use #L2 for the portable bridge.

### Self-hosting

Extract the site archive to an empty folder. Serve the folder containing index.html unchanged from an HTTPS static server with JavaScript module MIME types enabled. To use your own PC, open a terminal in the extracted folder and run `py -m http.server 8000 --bind 127.0.0.1` on Windows or `python3 -m http.server 8000 --bind 127.0.0.1` on macOS or Linux. Open http://127.0.0.1:8000/ in desktop Chrome or Edge. Double-clicking index.html cannot load the modules. Keep personal keys and backups outside the served folder.

Use `sha256sum -c checksums.txt` from the root on Linux to check the included files. Keep catalog.js and firmware in sync. For a new release, update the asset query versions in index.html, ui.js and engine.js and regenerate checksums before deployment.

