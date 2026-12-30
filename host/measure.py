"""What the driver hears in recordings of the test tones: the level of every speaker in every ear.

Usage: python measure.py <file.wav> [...]
The test music has one sine per speaker: 600 Hz left, 1000 Hz right, 100 Hz subwoofer.
"""
import struct
import sys

import numpy as np

TONES = {"left": 600, "right": 1000, "sub": 100}


def read(path):
    data = open(path, "rb").read()
    at, fmt, pcm = 12, None, b""
    while at + 8 <= len(data):
        name, size = data[at:at + 4], struct.unpack("<I", data[at + 4:at + 8])[0]
        if name == b"fmt ":
            fmt = data[at + 8:at + 8 + size]
        if name == b"data":
            pcm = data[at + 8:at + 8 + size] if size else data[at + 8:]
        at += 8 + size + size % 2
    kind, channels, rate, _, _, bits = struct.unpack("<HHIIHH", fmt[:16])
    if kind == 0xFFFE:
        kind = struct.unpack("<H", fmt[24:26])[0]
    dtype, scale = {(1, 16): ("<i2", 32768), (3, 32): ("<f4", 1), (1, 32): ("<i4", 2 ** 31)}[kind, bits]
    x = np.frombuffer(pcm[:len(pcm) // (channels * bits // 8) * (channels * bits // 8)], dtype).astype(float) / scale
    return x.reshape(-1, channels), rate


def level(x, rate, hz):
    """Amplitude of one sine in every channel; whole periods only"""
    n = int(len(x) // (rate / 100) * (rate / 100))
    w = np.exp(-2j * np.pi * hz * np.arange(n) / rate)
    return 2 * np.abs(w @ x[:n]) / n


def db(v):
    return 20 * np.log10(np.maximum(v, 1e-6))


def swing(x, rate, hz):
    """dB peak to peak in 10 ms windows: level and balance between the ears"""
    step = rate // 100
    v = np.array([db(level(x[i:i + step], rate, hz)[:2]) for i in range(0, len(x) - step, step // 4)])
    total = db(np.sqrt((10 ** (v / 10)).sum(1)))
    balance = v[:, 0] - v[:, 1]
    return np.ptp(total), np.ptp(balance)


for path in sys.argv[1:]:
    x, rate = read(path)
    print(f"{path.replace(chr(92), '/').rsplit('/', 1)[-1]}: {len(x) / rate:.2f} s, {rate} Hz, {x.shape[1]} channels")
    if len(x) < rate:
        print("    too short")
        continue
    middle = x[int(0.8 * rate):int(0.8 * rate) + int((len(x) / rate - 0.9) * 10) * rate // 10]
    for name, hz in TONES.items():
        a = db(level(middle, rate, hz))
        line = f"    {name:5s} left ear {a[0]:7.1f} dB   right ear {a[1]:7.1f} dB   difference {a[0] - a[1]:6.1f} dB"
        if a.max() > -60:
            line += "   swings: level %.1f dB, balance %.1f dB" % swing(middle, rate, hz)
        if x.shape[1] > 2:
            line += "   other channels " + " ".join(f"{v:.0f}" for v in a[2:])
        print(line)
