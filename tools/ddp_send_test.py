#!/usr/bin/env python3
"""Send a moving RGB test frame over DDP (for testing ddp2colorlight without xLights).

usage: ddp_send_test.py HOST WIDTH HEIGHT [--fps 20] [--frames 0] [--port 4048]
"""
import argparse
import socket
import struct
import time

MAX_DATA = 1440  # bytes per DDP packet (480 RGB pixels), same as xLights


def frame_bytes(w, h, n):
    out = bytearray(w * h * 3)
    for y in range(h):
        for x in range(w):
            i = (y * w + x) * 3
            out[i] = (x * 255) // max(1, w - 1)       # red ramp left->right
            out[i + 1] = (y * 255) // max(1, h - 1)   # green ramp top->bottom
            out[i + 2] = 255 if x == n % w else 0     # moving blue column
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("host")
    ap.add_argument("width", type=int)
    ap.add_argument("height", type=int)
    ap.add_argument("--fps", type=float, default=20)
    ap.add_argument("--frames", type=int, default=0, help="0 = run forever")
    ap.add_argument("--port", type=int, default=4048)
    a = ap.parse_args()

    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    seq, n = 1, 0
    while a.frames == 0 or n < a.frames:
        data = frame_bytes(a.width, a.height, n)
        for off in range(0, len(data), MAX_DATA):
            chunk = data[off:off + MAX_DATA]
            last = off + MAX_DATA >= len(data)
            flags = 0x40 | (0x01 if last else 0)  # version 1, push on last packet
            hdr = struct.pack(">BBBBIH", flags, seq, 0x0B, 1, off, len(chunk))
            sock.sendto(hdr + chunk, (a.host, a.port))
            seq = seq % 15 + 1
        n += 1
        time.sleep(1.0 / a.fps)


if __name__ == "__main__":
    main()
