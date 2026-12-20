# Mesh Nexus Universal Bridge v0.1.0-beta.1

[Flash a generic ESP32-S3](https://anubisdarkwatch.github.io/Nexus-GO/#Universal) · [USB setup](https://anubisdarkwatch.github.io/Nexus-GO/universal.html) · [Field guide](https://anubisdarkwatch.github.io/Nexus-GO/docs.html#universal)

This headless bridge relays incoming channel text between two external radios. It shares the [Micro Bridge](README.md) radio protocols, channel filters, pause behavior, local dashboard and message limits. The generic build has separate firmware identification, settings and USB setup. No LoRa module, L2 Pro, PSRAM or ongoing computer connection is required.

**Bench beta** — Cross-compiled for ESP32-S3. Protocol and flasher simulations passed. Real board flashing, USB and UART behavior, Bluetooth pairing, combined Wi-Fi and BLE operation, Tanmatsu compatibility and end-to-end radio delivery need hardware tests.

## Board requirements

- Use a spare, unprotected ESP32-S3 development board with standard SPI flash supporting DIO at 80 MHz, an antenna and suitable power. Select Universal Bridge once. The flasher detects the chip and flash capacity. It cannot identify a board’s pin assignments or power circuit.
- Both native USB Serial/JTAG (GPIO19 and 20) and UART0 (TX43, RX44, 115200 baud) accept setup commands. Use one cable at a time. Keep the other pins clear and physically secure. Each interface has a separate line buffer and replies only on the requesting interface. GPIO0 should be BOOT or unused. The firmware leaves status LEDs and displays alone.
- Excludes octal flash, protected devices and boards with conflicting peripherals. Octal PSRAM alone does not indicate octal flash. The program runs from internal RAM and flash without enabling PSRAM.
- For a Seeed XIAO ESP32-S3 with 8 MB, choose [Micro Bridge](https://anubisdarkwatch.github.io/Nexus-GO/#Micro) for its status LED. The XIAO + Wio receiver is a separate device role.

| Detected flash | Factory image suffix | Arduino partition table | App slot size |
| --- | --- | --- | --- |
| 4 MB | Universal-4MB.bin | default.csv | 0x140000 |
| 8 MB | Universal-8MB.bin | default_8MB.csv | 0x330000 |
| 16 MB | Universal-16MB.bin | default_16MB.csv | 0x640000 |

## First run

1. Verify the Meshtastic node is reachable by a Meshtastic client over Wi-Fi TCP 4403. Close that client and reserve the gateway’s private IPv4 address. A Tanmatsu needs this API in its installed firmware. Prepare a dedicated MeshCore BLE companion with a stable address, Nordic UART service, authenticated six-digit PIN, MTU of at least 160 and a named channel. Disconnect any phone app.
2. Use a trusted 2.4 GHz LAN. Keep both gateway radios on their own firmware. Connect only the bridge to a computer. In desktop Chrome or Edge, open the flasher. Select the USB serial port. For manual download mode, hold BOOT, tap EN or RESET, then release BOOT. Check the capacity, save a full private .nxb backup, review the selected board and approve the installation.
3. Release BOOT and press RESET once if necessary. Choose USB setup, Connect S3 and check the reported capacity. Enter Wi-Fi credentials, the MT address and channel, scan for the companion, verify the BLE address, enter its PIN and select its channel. Save and reconnect after restart.
4. Check both radios are Ready. Test incoming messages while paused. Verify both audiences consent and no other bridge links the pair. Channel zero can be public. Choose Enable bridge. Use the USB page or open the private dashboard URL on the same trusted LAN. After normal startup you can also hold BOOT for 2.5 seconds to toggle once both radios are ready. There is no LED indication.
5. Send a unique short broadcast from a different MT node and check for [NEXUS MT] on an independent MC receiver. Wait six seconds. Reverse the test for [NEXUS MC]. Locally generated MT gateway messages are excluded. Submission counts do not confirm delivery. Disconnect a gateway and verify the queue clears and the bridge pauses. After reconnecting or cycling power, manually enable again.

**Privacy** — The companion queue is consumed even while paused. Old backlog, direct messages and messages outside the selected channels are discarded. Settings are stored in flash. Serial access allows control and reading the current dashboard link. The link changes on restart. Treat backups and links as private. MT TCP and the local HTTP dashboard use plain text. Use trusted networks without port forwarding.

## Recovery and development

For rollback, choose [Advanced & restore](https://anubisdarkwatch.github.io/Nexus-GO/advanced.html#Universal) with the original .nxb backup for that chip. For manual installation only, each merged factory image above starts at **0x0**. A full install overwrites settings. Use exactly the matching capacity. An app-only update is a different file and is handled by the flasher.

Build on Linux x86-64 from the root of the repository or the unpacked source package. Use a clean build directory, Python 3, curl, tar and unzip. The pinned dependencies and licenses are described in the [shared project](README.md).

```sh
d="$PWD/devices/micro-bridge"
python3 "$d/web/generate.py"
mkdir universal-build && cd universal-build
python3 -m venv .venv
. .venv/bin/activate
python -m pip install esptool==4.8.1
python "$d/fetch.py"
python "$d/build.py" --universal
```

The outputs are in obj-universal. The three factory images share one executable. Each uses a bootloader and app header matching the detected capacity, together with a capacity-specific partition table. The default build command without the flag and the existing PlatformIO target are for the XIAO only.

Run the C++ tests from the shared project. To run the flasher simulation, copy tests/flasher.mjs from this directory into the root of a local gh-pages checkout, serve the checkout on localhost and run `await (await import('./flasher.mjs')).smoke()` from the flasher page console. It uses the real compressed images with a simulated loader. It never requests a serial port.
