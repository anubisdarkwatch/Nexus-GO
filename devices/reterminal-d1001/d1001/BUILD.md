# Building the Mesh Nexus Command Center for reTerminal D1001

The firmware directory at the kit root holds the merged templates. See START-HERE.html for pairing and installation. The original Nano Live dashboard now shares a display with a selector, simulation, a two-client Wi-Fi radio bridge and a remote console. The source uses the D1001 P4 and the factory C6 link. The generated images include a single 388-byte blank configuration record in the application.

## Display and transport tests

From this directory on Linux with GCC, run the following commands. The PPM files contain simulated data.

```sh
mkdir -p test-output
for src in display test radio
do
  g++ -std=c++17 -Wall -Wextra -Werror -fsanitize=address,undefined -no-pie -Isrc "$src.cpp" -o "test-output/$src" || exit 1
  (cd test-output && ./"$src") || exit 1
done
```

## Physical acceptance checks

1. Back up flash and confirm the P4 revision. Keep the existing C6 firmware.
2. Check the full panel, touch, Flip screen, backlight and calibration after a cold start.
3. Verify NANO LIVE outside preview mode. Compare receiver state and fresh packet counts with Nano.
4. Check a known GPS route using Map REC, then end recording on Nano. Verify that the saved file remains on the recorder.
5. Test automatic recovery after cycling an idle Nano. For diagnostics, check USB CDC at 115200 for C6, WIFI, FRESH and PREVIEW flags. Remove sensitive identifiers before sharing logs.

## Rebuild

Release environment used Arduino CLI 1.3.1, Espressif Arduino ESP32 3.3.7, the corresponding bundled IDF libraries and Python esptool 5.2.0. Use a Python 3.11 or 3.12 virtual environment. Bash example from this directory follows.

```sh
python3 -m venv .build-env
. .build-env/bin/activate
python -m pip install esptool==5.2.0
INDEX=https://espressif.github.io/arduino-esp32/package_esp32_index.json
arduino-cli core update-index --additional-urls "$INDEX"
arduino-cli core install esp32:esp32@3.3.7 --additional-urls "$INDEX"
for chip in prev3 postv3
do
  arduino-cli compile --fqbn "esp32:esp32:esp32p4:ChipVariant=$chip,PSRAM=enabled,FlashSize=16M,PartitionScheme=huge_app,FlashMode=dio,USBMode=hwcdc,CDCOnBoot=cdc" --build-path "$PWD/build/$chip" src/NexusD1001 || exit 1
done
```

In the Arduino data directory, locate packages/esp32/tools/esp32p4_es-libs and packages/esp32/tools/esp32p4-libs. Select the version folders for the installed core that each contain bin/bootloader_dio_80m.elf and sdkconfig. Use the matching SDK paths as the second and third arguments below. Work in a separate copy since the merge step replaces the release images and checksums.

```sh
python merge.py build /path/to/esp32p4_es-libs/VERSION /path/to/esp32p4-libs/VERSION
```

The script checks the payloads against the Arduino output, supplies the SDK revision limits to elf2image, verifies SHA-256 trailers and assembles each compact binary. The Arduino 16 MB flash setting uses the lower part of the device. Physical capacity is detected separately for full backup. The merged image starts at 0x0, with the P4 bootloader at 0x2000, partitions at 0x8000, OTA initialization at 0xe000 and the app at 0x10000. Never put a merged image at the app offset. Copy the two outputs and SHA256SUMS.txt from d1001/firmware to the kit firmware directory before running setup.py. Never share a populated profile or a flash backup. The accepted SDK revision ranges are 1–199 and 301–399 in major × 100 + minor notation. Unsupported revisions stop. The launcher does not erase the whole chip during installation. The restore option rewrites all P4 flash.

