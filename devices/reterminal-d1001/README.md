# reTerminal D1001 Command Center v0.3.0

[Flash a D1001](https://anubisdarkwatch.github.io/Nexus-GO/#D1001) · [Setup kit with both P4 templates](https://anubisdarkwatch.github.io/Nexus-GO/apps/Mesh-Nexus-D1001-Command-Center-v0.3.0.zip) · [Connection guide](https://anubisdarkwatch.github.io/Nexus-GO/docs.html#d-live)

The D1001 runs the bridge with two compatible Wi-Fi radios or operates as a console for a separate host. The firmware includes an offline simulator and a read-only Nano Vision dashboard. The existing L2 release cannot provide L2 Remote. That option requires a separate compatible L2 build. No companion radio, L2 or C6 firmware is installed.

The source tree omits the generated images and illustrated HTML. Download the setup kit for ready-to-use templates or rebuild both P4 versions before running setup or installer tests.

## Choose one setup

- For Nano Vision only, power down other dashboards, choose v0.3.0 and load your Nano's original .nxkey. Choose Nexus GO Atlas on the D1001. Look for NANO LIVE and compare the counts. The new key option on older firmware cannot recover an existing pairing.
- For standalone or remote use, extract the setup kit. Read START-HERE.html. Run Setup-Windows.cmd or use Python 3.11 or 3.12 to run setup.py. Enter your private 2.4 GHz Wi-Fi and the addresses for the modes you want. Include your Nano key here if you also want Atlas. Use the resulting private/D1001.nxprofile with the browser flasher. For the optional desktop or Pi adapter, keep private/host.json on that host. Start it in view-only mode as described in the kit.
- Each profile replaces the entire previous pairing. Never commit or share your private directory, backups or customized binaries. Only the unpaired templates are public. They require provisioning before use. Save your backup, confirm the device and use a single active bridge per channel pair.
- Download [the computer and Pi applications](https://anubisdarkwatch.github.io/Nexus-GO/#apps) separately. The [Pi 5 and Whisplay Plus instructions](https://anubisdarkwatch.github.io/Nexus-GO/Mesh-Nexus-Pi5-Whisplay-Plus-Setup.pdf) include optional Pi Remote setup.

## Release notes

Both supported P4 ranges use the same v0.3.0 firmware as the 0.3.0 development package. The release adds profile export for the browser and preserves the offline installer. Existing 0.3.0 users with a working profile can keep it. No reflash is required solely for the version label.

For hardware compatibility, see [BUILD.md](d1001/BUILD.md). For software checks, see [TESTING.md](TESTING.md). This release passed software checks. Physical D1001 installation, touchscreen, Wi-Fi and radio delivery remain unverified for this build. The earlier v0.1.1 offline demo was tested on hardware. Use a separate destination node to confirm message delivery.
