# T-Deck Plus bench record — 2026-12-14

Firmware v0.2.3-dev, source commit `9153f13e3e6f5e1d613c744c29ab7774a0f24e39`. Windows COM15, Miniterm DTR=0 RTS=0 115200. Operator reported working serial-only firmware, blank screen as expected. Adaptive session received:

```text
RX MC US bytes=135 RSSI=-96.0 SNR=7.2 total=1
RX MC US bytes=37 RSSI=-19.0 SNR=13.0 total=2
RX MC US bytes=39 RSSI=-93.0 SNR=9.0 total=3
RX MC US bytes=85 RSSI=-19.0 SNR=13.0 total=4
RX MC US bytes=87 RSSI=-91.0 SNR=9.2 total=5
RX MT LongFast bytes=28 RSSI=-19.0 SNR=6.2 total=1
RX MT LongFast bytes=25 RSSI=-19.0 SNR=6.2 total=2
RX MT LongFast bytes=25 RSSI=-45.0 SNR=5.5 total=3
RX MT LongFast bytes=26 RSSI=-51.0 SNR=5.5 total=4
CAD mode=adaptive ready=1 scans=296 hits=26 misses=270 timeouts=22 errors=0 recoveries=0 MT=4 MC=5 lockHeaders=4 lockPreambles=4
```

Pass: nonzero raw reception on both profiles in one adaptive session with zero reported radio errors and recoveries. Not proven: unique messages, delivery ratio, simultaneous reception, extended reliability, decoding, transmission or bridging. Next: display integration with shared-SPI arbitration and scheduling regression checks. Keep known-good serial firmware as rollback.
