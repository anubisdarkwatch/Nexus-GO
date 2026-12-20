# Mesh Nexus Micro Bridge v0.1.0-beta.1

For generic ESP32-S3 development boards with 4, 8 or 16 MB of standard flash, use [Universal Bridge](UNIVERSAL.md). The instructions below are for the bare XIAO.

[Web flasher](https://anubisdarkwatch.github.io/Nexus-GO/#Micro) · [USB setup](https://anubisdarkwatch.github.io/Nexus-GO/micro.html) · [Field guide](https://anubisdarkwatch.github.io/Nexus-GO/docs.html#micro) · [Factory package](https://anubisdarkwatch.github.io/Nexus-GO/apps/Mesh-Nexus-Micro-Bridge-v0.1.0-beta.1.zip)

A bare Seeed XIAO ESP32-S3 (8 MB) links two external radios. The bridge runs without an L2 Pro, a Wio module or a computer after setup. The XIAO + Wio SX1262 receiver is a separate target. This is a bench beta. Only software simulations and an ESP32-S3 build have been verified. Tanmatsu interoperability, Wi-Fi and BLE coexistence, flashing and RF delivery still require physical tests.

## First run

1. Fit the antennas and power the radios. Use a Meshtastic gateway that accepts the Meshtastic TCP API on port 4403. On a Tanmatsu, test reading its configuration over TCP first. Close other clients. Reserve its local IPv4 address. Use a dedicated MeshCore BLE companion with a stable address, six-digit PIN, Nordic UART service, negotiated MTU of at least 160 and named channel. Disconnect other Bluetooth clients.
2. Choose two channels where both audiences have agreed to relay text. Verify their numeric slots on the radios. Index zero can be public. Disable other bridges between them.
3. Connect only the spare 8 MB XIAO to the computer. Attach its Wi-Fi antenna. Open the flasher in desktop Chrome or Edge and select **XIAO S3 Micro Bridge**. Save the original backup before confirming. For manual boot, hold BOOT, tap RESET and release BOOT. After writing, press RESET alone.
4. Open USB setup, select **Connect XIAO**, enter a trusted 2.4 GHz SSID and password, the MT radio IP and MT slot. Scan for the companion. Verify its address, enter the PIN and MC slot and save. After reboot reconnect over USB. The XIAO stores settings in unencrypted flash. Keep backups private.
5. Wait for both Ready indicators. Check the two channels and choose **Enable bridge**. The user LED pulses when ready and stays lit while forwarding. After startup, hold BOOT for 2.5 seconds to toggle when ready. Switching power sources restarts the bridge. Every reboot or detected link loss pauses forwarding and clears the outbound queue. Connections retry automatically. Re-enable manually.
6. Send a unique short broadcast from a different MT node and check for [NEXUS MT] on another MC receiver. Wait six seconds and reverse direction for [NEXUS MC]. This relays inbound texts. Messages typed on the connected MT gateway itself are excluded. Counters represent submissions, never proof that someone received the message.

**Queue behavior** — The bridge consumes the MC companion’s pending queue even when paused. Initial backlog, direct messages and messages on other channels are discarded. Use a dedicated radio. Disconnecting a phone may leave it without unread messages. A new scan pauses forwarding and defers BLE reconnect for one minute. For stale bonds, reset saved settings through USB setup and forget the corresponding bond on the companion.

**Network** — Prefer a private, trusted LAN with client communication enabled. The experimental hotspot uses 192.168.4.1. Join the MT radio first and check its actual DHCP address before enabling. Use the current private dashboard link shown over USB for LAN control. The random link changes on reboot. The local panel uses HTTP and MT uses plain TCP. Keep them off public networks. Anyone with USB access can read recent traffic and control the device.

## Manual installation and recovery

The factory ZIP includes one merged image named Mesh-Nexus-Micro-Bridge-v0.1.0-beta.1-FLASH-0x0.bin. Back up the entire XIAO first. Write this image at **0x0** only on the bare 8 MB Seeed XIAO ESP32-S3. Do not flash it onto either gateway. Use Advanced & restore with a matching .nxb backup to roll back. The guided flasher refuses a recognized different Nexus target. Use a spare board.

## Protocol and limits

- Meshtastic uses a framed TCP configuration handshake, node ID, active slot, matching config completion ID and periodic heartbeats. Only decoded, non-self channel broadcasts on TEXT_MESSAGE_APP are eligible. MQTT ingress and packets without IDs are ignored. Source attribution uses the numeric node ID.
- MeshCore uses authenticated encrypted BLE, device query, app start, channel and clock checks, sync, wakeups and periodic polling. A companion acceptance is distinct from radio delivery. The UI holds eight recent received entries in RAM. Activity may include duplicates and paused traffic.
- Single-line UTF-8 input is limited to 104 bytes on MT for forwarding and 120 bytes on MC including sender text. Messages tagged by Nexus are excluded. The shared engine tracks up to 128 IDs for ten minutes, queues up to eight sends and submits at most once every five seconds. MC duplicate IDs use timestamp and a hash of the sender-prefixed text. Never rely on text tags to prevent loops through third-party bridges.
- The USB setup protocol is newline-delimited JSON over USB CDC at 115200. Send `{"cmd":"status"}` for diagnostics. Do not share raw status output as it may contain the private control URL and message text. Use the supplied UI for settings.

## Build from the repository root

The release build uses the Linux x86-64 scripts in this directory, Arduino-ESP32 2.0.17, NimBLE-Arduino 1.4.3, ArduinoJson 6.21.5 and esptool 4.8.1. Use Python 3, curl, tar and unzip. Start in a new empty build directory for each clean build. The tool archives are pinned by SHA-256. The application does not require PSRAM.

```sh
d="$PWD/devices/micro-bridge"
python3 "$d/web/generate.py"
mkdir micro-build && cd micro-build
python3 -m venv .venv
. .venv/bin/activate
python -m pip install esptool==4.8.1
python "$d/fetch.py"
python "$d/build.py"
python -m esptool image_info obj/app.bin
```

The merged output is obj/Micro.bin. The stand-alone PlatformIO project is an alternative build configuration for development and was not used for the published binary. Running web/generate.py with a Pages checkout path also writes micro.html, micro.js and micro.css there. Rebuild after changing the embedded dashboard.

## Tests from the repository root

```sh
g++ -std=c++17 -Wall -Wextra -Werror -Iinclude -Idevices/micro-bridge/src devices/micro-bridge/tests/protocol.cpp -o micro_test
./micro_test
g++ -std=c++17 -Wall -Wextra -Werror -Iinclude tests/bridge_test.cpp -o bridge_test
./bridge_test
```

Protocol references include [Meshtastic protobufs](https://github.com/meshtastic/protobufs/blob/5aea52024471beafe234564f123bc6dc961d0cd9/meshtastic/mesh.proto) and the [MeshCore companion](https://github.com/meshcore-dev/MeshCore/blob/0ec908371c9e3e6c9244edff323990cfcf794a88/examples/companion_radio/MyMesh.cpp). The package contains third-party notices under licenses. The scripts fetch build dependencies and the Arduino core source for local relinking.
