# Mesh Nexus · USB Web Flasher

[Open the flasher](https://anubisdarkwatch.github.io/Nexus-GO/) in desktop Chrome or Edge. Use a USB data cable and one supported device. Unplug both gateway radios. Follow the model-specific boot instructions. Save the full flash backup under a new name before confirming any write. First hardware trials are pending.

| Device | Build | Notes |
| --- | --- | --- |
| LILYGO T-Deck Plus | 0.7.0-dev | 16 MB, SX1262 |
| Meshnology W10 LAB | 0.4.0-atlas | 16 MB, E22-900MM22S |
| Seeed 1.47-inch Nano Vision | 0.7.0 | XIAO ESP32-S3 Plus, 16 MB |
| M5Stack Tab5 Atlas | 0.2.0 | Early P4 v0.1–1.x, 16 MB |
| Seeed reTerminal D1001 | 0.1.1 | Offline demo, P4 v0.1–1.x or v3.1–3.x, 16 or 32 MB |
| Seeed XIAO ESP32-S3 + Wio SX1262 B2B | 0.2.3-dev | Separate serial receiver, 8 MB |

Use the US 915 MHz receiver builds with the correct hardware and antennas. The flasher does not install the desktop bridge, gateway radio firmware or C6 companion firmware.

### D1001 orientation

The [D1001 demo](https://anubisdarkwatch.github.io/Nexus-GO/#D1001) starts rotated 180° relative to v0.1.0. Tap **System → Flip screen** below Brightness to change it. The screen and touch rotate together. The device remembers your choice on restart. Hold a blank area for four seconds to recalibrate if needed. Hardware confirmation is pending.

### First group

Create a new .nxkey once. Load that same file for Deck, W10, Nano Vision and Tab5. Keep it private. Each group is independent of the desktop lab and test kits. Changing the key replaces wireless pairing, including on app-only updates. Keep your original installer to maintain an existing pairing. The D1001 and XIAO + Wio do not need this file.

### Recovery

Use Restore with the same board and its original .nxb file. The site saves a separate backup of the current flash before restoring. A full install or restore can replace firmware and settings. Back up SD cards separately. Do not post any keys, backups or private firmware.

### Deployment and privacy

This branch contains a static GitHub Pages site. Serve its root over HTTPS, or use localhost for development. All dependencies are included. The browser fetches templates from this site and handles pairing, backups and flashing locally. No installer service or Python runtime is required.

The compressed .nx assets are templates for this site only. **Do not flash them directly.** Linked templates contain empty credential slots and an invalid trailer. The browser validates each asset against catalog.js, derives separate credentials from a random local seed, populates fixed-length fields, then rebuilds the ESP application checksum and SHA-256 trailer. ESP flash writes require a valid chip, supported layout and user confirmation. Chip detection alone cannot prove the exact board model.

The bundled vendor module uses esptool-js 0.7.1, fflate 0.8.2 and @noble/hashes 1.8.0. See licenses for notices. The public project source and desktop kits are separate from this web branch.
