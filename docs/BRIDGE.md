# Shared bridge engine

The [Micro Bridge beta](../devices/micro-bridge/) uses this engine with an external Meshtastic TCP gateway and a dedicated MeshCore BLE companion. The root receiver firmware remains receive-only.

The shared module starts paused, checks the two selected channel indices, bounds pending messages and duplicate history, adds attribution and rejects Nexus-marked traffic. Its five-second dispatch interval limits queue output. The radio operators are responsible for airtime and regional configuration. Use a single bridge per channel pair and verify delivery independently.

Protocol filtering, connections and USB control live in the device adapter. See the [setup and tests](../devices/micro-bridge/README.md) before using the beta. The host tests exercise the engine without radio hardware.
