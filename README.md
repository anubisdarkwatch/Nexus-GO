# Nexus GO

**[Open Mesh Nexus](https://anubisdarkwatch.github.io/Nexus-GO/nexus.html)** · [Hardware](https://anubisdarkwatch.github.io/Nexus-GO/nexus.html#devices) · [Downloads](https://anubisdarkwatch.github.io/Nexus-GO/nexus.html#downloads) · [Search the field guide](https://anubisdarkwatch.github.io/Nexus-GO/docs.html) · [Web flasher](https://anubisdarkwatch.github.io/Nexus-GO/#flasher)

**Anubis Darkwatch · Portable Meshtastic and MeshCore monitoring**

## Tanmatsu v0.1.0-beta.2

[Choose an install method](https://anubisdarkwatch.github.io/Nexus-GO/#Tanmatsu) · [Firmware and checksums](devices/tanmatsu/release/) · [Source and controls](devices/tanmatsu/) · [Field guide](https://anubisdarkwatch.github.io/Nexus-GO/docs.html#tanmatsu)

Press the red × (F1) to switch between the Nexus dashboard and built-in Meshtastic chat without interrupting forwarding. Use the keyboard with the onboard Meshtastic C6 or add a wired MeshCore serial companion for two-way text bridging. Requires a 16 MB Tanmatsu P4 v0.1–1.x. Choose AppFS to keep the launcher or standalone to replace the P4 interface after backup. Hardware tests are pending.

## ESP32-S3 Universal Bridge v0.1.0-beta.1

[Flash a generic board](https://anubisdarkwatch.github.io/Nexus-GO/#Universal) · [USB setup](https://anubisdarkwatch.github.io/Nexus-GO/universal.html) · [Requirements, source and tests](devices/micro-bridge/UNIVERSAL.md) · [Field guide](https://anubisdarkwatch.github.io/Nexus-GO/docs.html#universal)

The flasher detects 4, 8 or 16 MB standard SPI flash and selects the matching image. Check pin assignments before installing. Connect a Meshtastic TCP gateway and a dedicated MeshCore BLE companion. Its pending messages are read even while paused. Hardware testing is pending.

## XIAO S3 Micro Bridge v0.1.0-beta.1

[Install beta](https://anubisdarkwatch.github.io/Nexus-GO/#Micro) · [USB setup](https://anubisdarkwatch.github.io/Nexus-GO/micro.html) · [Source and tests](devices/micro-bridge/) · [Guide](https://anubisdarkwatch.github.io/Nexus-GO/docs.html#micro)

Use a spare bare 8 MB XIAO ESP32-S3 with an external Meshtastic TCP gateway and a dedicated MeshCore BLE companion. It reads the companion queue even while paused. Using Tanmatsu as a TCP gateway for Micro Bridge requires port 4403. The native Tanmatsu app above uses the onboard serial link. Hardware tests are pending. The separate XIAO + Wio receiver stays receive-only.

## reTerminal D1001 Command Center v0.3.0

[Flash the release](https://anubisdarkwatch.github.io/Nexus-GO/#D1001) · [Source and release notes](devices/reterminal-d1001/) · [Setup kit](https://anubisdarkwatch.github.io/Nexus-GO/apps/Mesh-Nexus-D1001-Command-Center-v0.3.0.zip)

Use two Wi-Fi gateways for standalone bridging, a Pi or computer for remote operation, or Nano Vision for the Atlas display. Live hardware verification is pending. L2 Remote requires a separate compatible L2 build.

## USB installation

**[Open the USB Web Flasher](https://anubisdarkwatch.github.io/Nexus-GO/)** · [Supported models and recovery](https://github.com/anubisdarkwatch/Nexus-GO/blob/gh-pages/README.md)

Use desktop Chrome or Edge with a USB data cable. The [hardware directory](https://anubisdarkwatch.github.io/Nexus-GO/nexus.html#devices) includes T-Deck Plus, W10 LAB, Nano Vision, early Tab5, reTerminal D1001, Wio Tracker L2 Pro, bare XIAO S3 Micro Bridge and XIAO ESP32-S3 + Wio SX1262 B2B. Unplug gateway radios and save the backup before confirming a write. Physical flashing tests are pending.

For a new wireless group, create **one** private `.nxkey` file and reuse it for the Deck, W10, Nano Vision and Tab5. Keep using your original desktop kit to preserve an existing lab pairing. Never post key files or device backups.

Nexus GO uses one SX1262 LoRa radio to listen for raw packets on two profiles. In adaptive mode the receiver spends most of its time on MeshCore US and checks for Meshtastic LongFast activity. It listens to one profile at a time, so it can miss traffic on the other.

**Looking to relay text between networks?** Use [Mesh Nexus USB](https://anubisdarkwatch.github.io/Nexus-GO/nexus.html#downloads) with two USB gateway radios. The Windows bridge works independently of Nexus GO.

## What you can build here

The **v0.2.3-dev** firmware built from this branch reports packet counts, RSSI, SNR and channel activity detection (CAD) statistics over USB serial. LoRa reception is read-only. This build has no message decoding, LoRa forwarding or graphical display. Its optional Wi-Fi status page runs outside adaptive mode.

| US 915 MHz board | PlatformIO environment | Bench notes |
| --- | --- | --- |
| Seeed XIAO ESP32-S3 with Wio SX1262 B2B | `xiao_s3` | [XIAO bench record](docs/BENCH-2026-12-14.md) |
| LILYGO T-Deck Plus with SX1262 and 16 MB flash | `tdeck_plus` | [Board setup](docs/TDECK.md) · [T-Deck bench record](docs/BENCH-DECK-2026-12-14.md) |

### First bench test

1. Confirm your board and band. Attach a suitable antenna, back up the original firmware and connect a USB data cable. Flashing replaces the installed app, including any existing graphical firmware.
2. With PlatformIO installed, run the build for your board from the project root. Use `pio run -e xiao_s3` or `pio run -e tdeck_plus`. To upload, repeat that command with `-t upload`. Use only the environment that matches your board.
3. Open the board's USB serial console at **115200 baud**. The T-Deck display can stay dark with this build. Send commands through the serial terminal.
4. Send `d` for adaptive CAD, then `s` to read statistics. Wait for new traffic. A CAD hit is a potential signal. Look for `RX MT LongFast` and `RX MC US` to confirm raw packet reception.

| Serial command | Action |
| --- | --- |
| `m` or `c` | Stay on Meshtastic LongFast or MeshCore US |
| `a` | Alternate slowly between profiles |
| `d` | Start adaptive CAD and stop the Wi-Fi portal |
| `s` | Print current counters |
| `w` or `x` | Start or stop the [diagnostics portal](docs/PORTAL.md). Leave CAD with `m`, `c` or `a` before starting it. |

## Bench results · December 14, 2026

Both boards received traffic on both profiles without manual retuning. Each row is one session. The totals do not measure delivery rates.

| Board | MT | MC | Scans | Hits | Misses | Timeouts | Radio errors | Recoveries |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| XIAO B2B | 4 | 6 | 639 | 25 | 614 | 21 | 0 | 0 |
| T-Deck Plus | 4 | 5 | 296 | 26 | 270 | 22 | 0 | 0 |

[Adaptive CAD](docs/ADAPTIVE.md) · [Scheduler](docs/SCHEDULER.md) · [Host bridge prototype](docs/BRIDGE.md)

The host bridge prototype runs in isolation from the radio driver. Keep LoRa transmission disabled until authorized channel mappings, loop prevention and rate limits are validated.

## Lab preview

The separate lab builds pair a T-Deck and W10 with a Nano Vision recorder and an optional Tab5 display. The image below shows simulated data. The public PlatformIO targets above do not include these paired builds.

[![Tab5 Command Center demo with Meshtastic and MeshCore counters, packet activity and receiver links](docs/images/tab5-overview.png)](docs/lab-preview.md)

[Explore the Nano Vision, Tab5 and Atlas previews](docs/lab-preview.md)

## Credits

Architecture reference [SquachWatch-CYD](https://github.com/skizzophrenic/SquachWatch-CYD) (GPL-3.0). Any adapted GPL code must retain notices and comply with GPL distribution terms.

## License

Copyright (C) 2026 Anubis Darkwatch.

This project is licensed under the **GNU General Public License v3.0 (GPL-3.0)** — see [LICENSE](LICENSE) for details. Third-party libraries retain their respective licenses.
