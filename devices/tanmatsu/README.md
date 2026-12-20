# Mesh Nexus for Tanmatsu · v0.1.0-beta.2

[Choose an installation](https://anubisdarkwatch.github.io/Nexus-GO/#Tanmatsu) · [Field guide and recovery](https://anubisdarkwatch.github.io/Nexus-GO/docs.html#tanmatsu) · [Binary files and SHA-256](release/)

**Hardware testing pending.** This native keyboard console runs on the 16 MB Tanmatsu ESP32-P4, revisions 0.1 through 1.x. It requires a working Tanmatsu Meshtastic C6 radio with the serial protocol enabled. Configure the region and channels on the radio first. Keep the antenna fitted. Neither image changes the C6 firmware.

![Simulated activity rendered by the firmware](preview.png)

![Built-in Meshtastic chat with simulated traffic](meshtastic.png)

## Switch views with the red × key

Press **F1** on the top row for Meshtastic. Press it again for Nexus. Both views share one running radio session, so switching preserves the forwarding state, selected channels, message history and drafts. The red × is different from the **letter X**, which opens the exit prompt on the Nexus dashboard.

Meshtastic mode is a native view inside Nexus. It supports channel chat, known nodes and slot selection. Opening the separate stock Meshtastic app requires exiting Nexus, which stops forwarding.

- Type directly in chat. Enter submits to the selected MT channel. Esc clears the draft. Up and Down browse this channel’s messages from the last 32 MT entries.
- **F2** (orange triangle) shows up to 64 nodes reported by the radio. Press F2 again for chat.
- **F3** (yellow square) shows the eight MT slots. Use arrows and Enter to apply, or Esc to cancel. Changing slots pauses forwarding. Finish or clear your draft before switching channels.
- Returning to Nexus cancels unconfirmed actions. The M editor and MT chat share one draft. The K editor keeps a separate MeshCore draft. All drafts are temporary and clear on exit or reboot.

## Choose exactly one file

Select **v0.1.0-beta.2** for the F1 switch. Beta 1 remains available for rollback. Standalone beta 1 uses the same partition layout and supports an application-only update through the flasher.

| What you see on startup | File | Installation |
| --- | --- | --- |
| Tanmatsu launcher | AppFS.bin | Install as a second app with BadgeLink. Never write this file at a raw flash address. |
| Dedicated Meshtastic interface | P4-FULL-0x0.bin | Use the standalone USB option in the flasher. It checks the chip, requires a verified backup and replaces the P4 interface and partition table. |

Prefer AppFS when the launcher is available. Press the purple diamond at the launcher home screen to enter USB device mode. With the [official tools](https://github.com/badgeteam/esp32-component-badgelink/releases/download/v0.0.2/tools.zip) installed, put the app beside badgelink.py and run the following in the tools environment. Check the list first to avoid overwriting an existing nxbridge app.

```sh
python badgelink.py appfs list
python badgelink.py appfs upload nxbridge "Mesh Nexus" 2 Mesh-Nexus-Tanmatsu-v0.1.0-beta.2-AppFS.bin
```

For standalone mode, hold minus during power-up to enter P4 bootloader mode. Use [the USB installer](https://anubisdarkwatch.github.io/Nexus-GO/#Tanmatsu-usb) in desktop Chrome or Edge. Keep the private .nxb file. For rollback use the same port and [Advanced and restore](https://anubisdarkwatch.github.io/Nexus-GO/advanced.html#Tanmatsu) with the backup from that exact board. The full file includes the P4 bootloader at 0x2000, the partition table at 0x8000 and the application at 0x10000. Only the merged P4-FULL image starts at 0x0. Never flash either image to the C6, a XIAO or another P4 board.

## Nexus dashboard controls

| Key | Action |
| --- | --- |
| C | Up or Down selects MT or MC. Left or Right selects the local slot. Enter applies. Slot changes pause forwarding. |
| M / K | Compose for MT / MC. Enter submits to that network alone. Esc discards. |
| Up / Down | Older / newer activity. Esc returns to the newest entries. |
| W | Review the wired companion and press Enter to connect. Press W again to disconnect. |
| B | Review both channels and press Enter to forward. B on the home screen pauses and clears pending relays. |
| Letter X | Enter returns to the launcher or restarts standalone. |

The onboard C6 uses UART1 TX16 / RX18 at 38400 8N1, following the [Tanmatsu Meshtastic client](https://github.com/Nicolai-Electronics/tanmatsu-meshtastic-ui). No L2 Pro, XIAO, phone or PC is needed for onboard messaging.

For bridging, use a dedicated MeshCore **serial companion on 3.3 V UART** at 115200 8N1. With both devices off, connect [CATT](https://docs.tanmatsu.cloud/hardware/connectors/external-add-on-port/) pin 2 to ground, pin 5 (GPIO15 TX) to companion RX and pin 6 (GPIO34 RX) to companion TX. Leave supply pins disconnected and power the units separately. Verify your companion exposes its serial protocol on the physical pins. BLE, USB-only companions and Nexus GO receiver firmware are incompatible with this wired interface.

- Connecting drains the companion queue, including private entries, without forwarding the backlog. It keeps polling while paused. Use a dedicated node.
- Forwarding starts paused and requires both links. Enabling drains stale MC traffic again. A detected link loss pauses and clears pending relays. Allow up to 45 seconds of MT silence plus processing time for link detection. Press B to enable again once ready.
- Forwarding exposes sender identifiers and text to another audience. Use private test channels with consent. Direct messages, loops, duplicates and out-of-slot traffic are excluded. The shared bridge queues up to eight relays with five seconds between dispatches. Manual sends bypass the relay queue.
- Compose up to 96 printable ASCII characters. The protocol accepts up to 120 bytes of channel text. MT relays are limited to 104 bytes before adding the tag and node ID. Some previews are clipped and non-ASCII characters may appear as question marks. The last 32 entries and slot selections are volatile.
- Test using separate sending and receiving nodes on opposite networks. Confirm both tags on receivers. A submission count records requests handed to local radios. It cannot confirm delivery.

## Build and test

Use ESP-IDF v5.5.2 and its RISC-V compiler. From this directory in an activated IDF environment run

```sh
idf.py set-target esp32p4
idf.py build
idf.py merge-bin -o build/merged.bin
sh tests/run.sh
(cd release && sha256sum -c SHA256SUMS)
```

The app output is build/mesh_nexus_tanmatsu.bin. The build uses the locked badge BSP and checked-in font atlas. Regenerate the atlas if necessary using Pillow and `python fonts.py /path/to/gh-pages`. Font licenses and component notices are included. The host test uses C++17 and exercises serial framing, both directions, duplicate filtering, consent, timeouts, slot changes and the actual RGB565 renderer. Run tests/flasher.mjs smoke() at the root of a local gh-pages server for image, backup and simulated-write checks. Bench testing is still required for the panel, keyboard, radio link and CATT wiring.
