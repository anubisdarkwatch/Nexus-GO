# Nexus GO lab preview

The lab setup records radio activity and shows it on a portable dashboard. Its receivers listen to LoRa traffic. The [Windows bridge](https://github.com/anubisdarkwatch/Mesh-Nexus) handles cross-network text independently.

**All three previews use demo data.** These builds use private device pairings. This page documents the design and test results. The [public firmware](../README.md) provides serial monitoring on the XIAO and T-Deck Plus.

## Follow a packet

```mermaid
flowchart TD
    T["T-Deck Plus · Meshtastic"] -->|ESP-NOW| N["Nano Vision"]
    W["W10 · MeshCore and sensors"] -->|ESP-NOW| N
    N -->|Record| S["Local microSD"]
    N -->|Local Wi-Fi| D["Tab5 · Read-only dashboard"]
```

In split mode each receiver can stay on a single profile. The T-Deck can also run adaptive CAD. Nano Vision collects the results, so recording works without the Tab5.

| Lab device | Preview version | Role |
| --- | --- | --- |
| LILYGO T-Deck Plus | 0.7.0 | Meshtastic or adaptive reception |
| Meshnology W10 | 0.4.0-atlas | MeshCore reception, GPS, temperature and humidity |
| Seeed XIAO ESP32-S3 Plus with 1.47-inch touch display | 0.7.0 | Nano Vision recording, verification and replay |
| M5Stack Tab5, pre-v3.00 ESP32-P4 | 0.2.0 | Command Center and Atlas preview |

## Nano Vision

![Nano Vision demo screens for split reception, map recording and verified replay](images/nano-vision.png)

The home view shows per-network counts. Tap the main panel to cycle through **Activity**, **Packets**, **Links** and **Summary**. Links shows receiver heartbeat quality and W10 sensor status. A 100% heartbeat reading measures receiver connectivity. It cannot tell you how many LoRa packets the radios missed.

Two earlier recording tests finished with matching totals. USB replay returned 1 Meshtastic and 4 MeshCore packets. Wireless replay completed all 6 entries, with 2 Meshtastic and 4 MeshCore. Replay displays saved observations locally without retransmitting them over LoRa.

## Tab5 Command Center

![Simulated Tab5 overview showing two receivers, activity and W10 telemetry](images/tab5-overview.png)

The overview puts the latest signal values beside a minute of packet activity. Each bar covers two seconds. The receiver panel lets you check the link and sensor state while watching the traffic. The earlier live dashboard displayed both networks and a W10 GPS fix during bench testing.

## Atlas

![Simulated relative trail on the Tab5 with points colored by signal level](images/tab5-atlas.png)

Atlas plots a relative trail with signal samples. This preview uses a simulated route. Outdoor track accuracy remains to be validated. A GPS fix on an earlier W10 build alone does not establish that coordinates reached the recorder.

**Map REC** opts into storing precise positions on the Nano's microSD card. The Tab5 receives a relative trail. Keep tracks, screen photos of actual routes, device backups, credentials and raw session files private. No paired firmware or field recordings are included here.
