# T-Deck Plus receive-only setup

Use the SX1262-equipped US 915 MHz T-Deck Plus with 16 MB flash. Confirm the band, attach a suitable antenna and back up the original flash before uploading. A XIAO binary is incompatible with the T-Deck.

## Public v0.2.3-dev

Build with `pio run -e tdeck_plus`. To replace the installed firmware, use `pio run -e tdeck_plus -t upload`. Open USB serial at 115200 baud.

This build leaves the screen uninitialized. A dark screen is expected. Use a serial terminal for commands. The keyboard, GPS and graphical interface are absent from this build.

- Send `d` for adaptive CAD and `s` to view counters. See the [bench record](BENCH-DECK-2026-12-14.md).
- Use `m` for Meshtastic, `c` for MeshCore or `a` for slow alternation.
- Outside adaptive mode, `w` starts the password-protected diagnostics access point. Use `x` to stop it. Keep the serial output containing the password private.

## Hardware reference

| Function | Pin or setting |
| --- | --- |
| SPI clock / MISO / MOSI | GPIO 40 / 38 / 41 |
| SX1262 CS / DIO1 / reset / BUSY | GPIO 9 / 45 / 17 / 13 |
| Peripheral power | GPIO 10 high |
| Display CS / SD CS | GPIO 12 / 39 held high |
| TCXO | 1.8 V |

[Pin reference from SquachWatch-CYD](https://github.com/skizzophrenic/SquachWatch-CYD/blob/master/docs/PINOUT.md)
