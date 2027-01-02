#!/usr/bin/env python3
"""
Nexus GO USB I/Q Bridge (GPL-3.0)
Connects to any ESP32-S3 Nexus GO handheld (T-Deck Plus, Wio Tracker L2 Pro,
ThinkNode M9, SenseCAP MeshPager X2) while on RF Suite -> SDR tab.

Streams framed 16 MS/s 10-bit raw I/Q snapshots ("NXIQ") over USB Serial:
  - Retunes live from 1830..2799 MHz (Starlink D2C PCS-G, LTE, SiriusXM, BLE/Wi-Fi)
  - Optionally writes standard complex float32 (.cf32) IQ files for Inspectrum /
    GNU Radio / esp32-space-observatory offline decoders
  - Prints live snapshot rate & peak power telemetry

Usage:
  pip install pyserial
  python tools/nexus_iq_bridge.py --port COM25 --freq 1995 --out starlink_1995.cf32
"""
import argparse
import math
import struct
import sys
import time

try:
    import serial
except ImportError:
    print("Install pyserial first: pip install pyserial", file=sys.stderr)
    sys.exit(1)

MAGIC = b"NXIQ"


def sign_extend_10(v: int) -> int:
    v &= 0x3FF
    return v - 1024 if (v & 0x200) else v


def unpack_iq10_to_cf32(payload: bytes) -> tuple[bytes, float]:
    n = len(payload) // 4
    out = bytearray(n * 8)
    pwr_sum = 0.0
    for i in range(n):
        (w,) = struct.unpack_from("<I", payload, i * 4)
        ii = sign_extend_10(w & 0x3FF) / 512.0
        qq = -sign_extend_10((w >> 10) & 0x3FF) / 512.0  # iq_invert=1 fix
        struct.pack_into("<ff", out, i * 8, ii, qq)
        pwr_sum += ii * ii + qq * qq
    rms_dbfs = 10.0 * math.log10(max(pwr_sum / max(n, 1), 1e-12))
    return bytes(out), rms_dbfs


def main() -> None:
    ap = argparse.ArgumentParser(description="Nexus GO USB I/Q Stream Bridge")
    ap.add_argument("--port", required=True, help="Serial port (e.g. COM25 or /dev/ttyACM0)")
    ap.add_argument("--baud", type=int, default=921600, help="Baud rate (default 921600)")
    ap.add_argument("--freq", type=int, default=0, help="Optional center freq in MHz (1830..2799)")
    ap.add_argument("--out", default="", help="Optional .cf32 output file for complex float32 IQ")
    ap.add_argument("--frames", type=int, default=0, help="Stop after N frames (0 = run until Ctrl+C)")
    args = ap.parse_args()

    out_f = open(args.out, "wb") if args.out else None
    ser = serial.Serial(args.port, args.baud, timeout=0.5)
    time.sleep(0.15)
    ser.reset_input_buffer()

    if args.freq:
        ser.write(f"TUNE {args.freq}\n".encode("ascii"))
        time.sleep(0.05)
    ser.write(b"START\n")

    buf = bytearray()
    frames = 0
    t_start = time.monotonic()
    last_print = t_start
    print(f"[Nexus IQ Bridge] Streaming from {args.port} (Ctrl+C to stop)...")

    try:
        while True:
            chunk = ser.read(4096)
            if chunk:
                buf.extend(chunk)
            while True:
                idx = buf.find(MAGIC)
                if idx < 0:
                    if len(buf) > 3:
                        del buf[:-3]
                    break
                if idx > 0:
                    del buf[:idx]
                if len(buf) < 16:
                    break
                ver, center_mhz, rate_ksps, n_samp, ts_us = struct.unpack_from("<HHHHI", buf, 4)
                if ver != 1 or n_samp not in (256, 1024):
                    del buf[:4]
                    continue
                need = 16 + n_samp * 4
                if len(buf) < need:
                    break
                payload = bytes(buf[16:need])
                del buf[:need]

                cf32, rms_dbfs = unpack_iq10_to_cf32(payload)
                if out_f:
                    out_f.write(cf32)
                frames += 1

                now = time.monotonic()
                if (now - last_print) >= 1.0:
                    fps = frames / max(now - t_start, 1e-3)
                    print(
                        f"  frame #{frames:5d} | {center_mhz} MHz @ {rate_ksps/1000:.1f} MS/s "
                        f"| {n_samp} samp | {fps:4.1f} snap/s | RMS {rms_dbfs:5.1f} dBFS"
                    )
                    last_print = now

                if args.frames and frames >= args.frames:
                    return
    except KeyboardInterrupt:
        pass
    finally:
        try:
            ser.write(b"STOP\n")
            ser.close()
        except Exception:
            pass
        if out_f:
            out_f.close()
        print(f"[Nexus IQ Bridge] Done. Captured {frames} snapshots.")


if __name__ == "__main__":
    main()
