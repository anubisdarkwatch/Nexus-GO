# NEXUS GO

By Anubis Darkwatch — Two networks. One radio.

Experimental portable Meshtastic / MeshCore gateway. First target: Seeed XIAO ESP32-S3 + Wio SX1262 (915 MHz, B2B connector). Initial milestone is receive-only RF bring-up; no packet decoding or forwarding yet. Transmission must remain disabled until authorized channel mappings, loop prevention and rate limits are validated.

Architecture reference: [SquachWatch-CYD](https://github.com/skizzophrenic/SquachWatch-CYD) (GPL-3.0). Any adapted GPL code must retain notices and comply with GPL distribution terms. Desktop Mesh Nexus remains separate.

Build with PlatformIO; CI artifacts are intended for bench testing only. Back up existing firmware before flashing. Attach a suitable antenna. Serial console: 115200 baud.

## Bench milestone — adaptive dual-profile RX (2026-12-14)

XIAO B2B v0.2.3-dev demonstrated 4 MT LongFast and 6 MC US raw packets during one adaptive session with no manual retuning, 639 CAD scans, 25 hits, 614 misses, 21 timeouts, 0 radio errors and 0 recoveries. See [bench record](docs/BENCH-2026-12-14.md). This is sequential single-radio reception, not simultaneous reception, decoding or bridging.

T-Deck Plus v0.2.3-dev also passed adaptive dual-profile raw RX bench validation: 4 MT, 5 MC, 296 scans, 26 hits, 270 misses, 22 timeouts, zero reported radio errors/recoveries. See [Deck bench record](docs/BENCH-DECK-2026-12-14.md). Serial-only firmware; graphical UI and bridging remain unimplemented.
