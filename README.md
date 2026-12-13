# NEXUS GO

By Anubis Darkwatch — Two networks. One radio.

Experimental portable Meshtastic / MeshCore gateway. First target: Seeed XIAO ESP32-S3 + Wio SX1262 (915 MHz, B2B connector). Initial milestone is receive-only RF bring-up; no packet decoding or forwarding yet. Transmission must remain disabled until authorized channel mappings, loop prevention and rate limits are validated.

Architecture reference: [SquachWatch-CYD](https://github.com/skizzophrenic/SquachWatch-CYD) (GPL-3.0). Any adapted GPL code must retain notices and comply with GPL distribution terms. Desktop Mesh Nexus remains separate.

Build with PlatformIO; CI artifacts are intended for bench testing only. Back up existing firmware before flashing. Attach a suitable antenna. Serial console: 115200 baud.
