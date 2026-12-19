# Mesh Nexus D1001 v0.3.0 release

Open START-HERE.html first. Firmware images are at the kit root under firmware. The assets are the project’s original artwork and fonts. For source notices see d1001/licenses and the licenses in each companion archive.

## Scope and validation

- Built both ESP32-P4 targets with Arduino-ESP32 3.3.7. Verified merged offsets, revision flags, application checksum and hash after offline personalization with disposable test data. The two accepted silicon ranges are 0.1–1.99 and 3.1–3.99. The 16 MB image setting uses the lower flash region. The backup is sized to the detected 16 or 32 MB chip. Installation replaces bootloader, partitions, application and settings in the affected region. No full erase is requested.
- Rendered the D1001 menu, channel picker, keyboard, review, simulated remote activity and receive graph from the C++ renderer. The seven Nano dashboard tabs, packet parsing, stale session cleanup, channel and duplicate filters, direct relay, two-way simulated traffic, dropped links and private message exclusion passed host tests. The display uses the original 180-degree default and saves changes locally.
- Exercised both USB v0.6.0 and the Pi Whisplay preview in simulator mode with the remote adapter. Tested tamper rejection, a C++ to Python AES-GCM round trip, channel changes, read-only operation, enable, pause, manual sends, throttling, expiry and replay rejection. The paired devices share one trust group. Do not give host.json to an untrusted device. Regenerate and redistribute the whole profile if a key is lost.
- Simulated the L2 command handler, relaying, local enable, pause, journal, reconnect and BLE tests. The microcontroller integration did not compile to a verified image. The dependency fetch stopped at TLS validation. The L2 and XIAO radio firmware are separate from the D1001 installation.
- The installer test used a mock flash device. There was no real USB write, screen test, RF test, Pi GPIO test, BLE/Wi-Fi coexistence test or live field verification. Check all links and stop automatic forwarding before switching networks. Host bridge state is independent of remote availability.

## Reproduce the checks

Follow d1001/BUILD.md for the firmware and host simulation. Use Python 3.11 or 3.12 with the kit requirements installed.

1. Run `python tests/test_install.py` in this folder. It creates temporary test credentials and tests both chip variants, esptool validation, wrong revision rejection and mock rollback.
2. Download the USB or Pi 5 Whisplay app from https://anubisdarkwatch.github.io/Nexus-GO/#apps and extract it. Start `python Bridge/nexus.py --simulate --no-browser` in its extracted folder. Keep all live bridge processes stopped. Then run `python tests/test_host.py` here. Repeat with the other archive. The test changes simulated forwarding and sends simulated traffic.
3. On Linux with mbedTLS 3 development headers and libmbedcrypto installed, build `g++ -std=c++17 -Itests/mock -Id1001/src tests/wire.cpp -lmbedcrypto -o wire-test`. With the simulator running, run `python tests/interop.py ./wire-test`. The ESP random shim is for the Linux test only.
The L2 source and radio apps are separate from this D1001 package.

The radio firmware targets are described in the guide. Avoid simultaneous active bridges, keep native TCP ports private, and check a second receiver after each test. Do not modify the production online flasher with a personalized image.
