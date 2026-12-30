"""Synthesise every sound of the demo: an own 32-second loop and the test tones. No samples are used.

Usage: python make_audio.py <output folder>

Music_LRC.wav    one file, three channels: left speaker, right speaker, subwoofer (in the centre channel)
Music_LR_LFE.wav the same music with the subwoofer in the LFE channel, to show why this is a trap
Music_Left.wav, Music_Right.wav, Music_Sub.wav   the same music as three separate files
Test_LRC.wav, Test_LR_LFE.wav                    one sine per channel, so that a recording shows who plays from where
Part0..3_LRC/Left/Right/Sub.wav       four music fragments of two bars for a random container, each on its own chord
Tone0..3_LRC/Left/Right/Sub.wav       the same for a measurement: the frequency tells which fragment a speaker plays
"""
import pathlib
import struct
import sys

import numpy as np

RATE = 48000
BPM = 120
BEAT = RATE * 60 // BPM
BARS = 16
FRAGMENTS = 4
TONES = (600, 1000, 100)  # left, right, sub, Hz; whole periods in the two seconds of the file
TONE_STEP = 20  # Hz between the fragments
CHORDS = [((57, 60, 64, 67), 33), ((53, 57, 60, 64), 29), ((48, 55, 60, 64), 36), ((55, 59, 62, 65), 31)]  # Am7 Fmaj7 C G7
L, R, C, LFE = 1, 2, 4, 8
rng = np.random.default_rng(7)


def hz(note):
    return 440 * 2 ** ((note - 69) / 12)


def add(track, start, sound):
    """The tail of the last notes goes to the beginning of the loop, so there is no gap at the seam."""
    index = (int(start) + np.arange(len(sound))) % len(track)
    np.add.at(track, index, sound)


def pluck(note, seconds, bright=8):
    t = np.arange(int(seconds * RATE)) / RATE
    f = hz(note)
    out = np.zeros_like(t)
    for k in range(1, bright + 1):
        if f * k < 16000:
            out += np.sin(2 * np.pi * f * k * t) / k * np.exp(-t * (4 + 2.2 * k))
    return out * np.minimum(1, t / 0.002)


def stab(notes, seconds):
    t = np.arange(int(seconds * RATE)) / RATE
    out = np.zeros_like(t)
    for n in notes:
        for detune in (-0.06, 0.06):
            f = hz(n + detune)
            for k in range(1, 12):
                if f * k < 9000:
                    out += np.sin(2 * np.pi * f * k * t + k) / k * np.exp(-t * (1.2 + 0.7 * k))
    return out * np.minimum(1, t / 0.004) * np.minimum(1, (seconds - t) / 0.05)


def bass(note, seconds):
    t = np.arange(int(seconds * RATE)) / RATE
    f = hz(note)
    out = np.sin(2 * np.pi * f * t) + 0.35 * np.sin(4 * np.pi * f * t)
    return out * np.minimum(1, t / 0.006) * np.minimum(1, (seconds - t) / 0.03) * np.exp(-t * 1.5)


def kick():
    t = np.arange(int(0.32 * RATE)) / RATE
    return np.sin(2 * np.pi * (48 * t + 90 * (1 - np.exp(-t * 32)) / 32)) * np.exp(-t * 11) * np.minimum(1, (0.32 - t) / 0.02)


def hat(seconds):
    n = int(seconds * RATE)
    noise = np.diff(rng.standard_normal(n + 1))
    return noise * np.exp(-np.arange(n) / RATE * 55)


def music(bars):
    left, right, sub = (np.zeros(len(bars) * 4 * BEAT) for _ in range(3))
    for bar, (chord, root) in enumerate(bars):
        at = bar * 4 * BEAT
        # The left speaker: a running arpeggio
        steps = [0, 1, 2, 3, 2, 1, 3, 2] * 2
        for s, k in enumerate(steps):
            octave = 12 if (s + bar) % 5 == 0 else 0
            add(left, at + s * BEAT / 4, pluck(chord[k] + 12 + octave, 0.5) * (0.5 if s % 4 else 0.7))
        # The right speaker: chords between the beats and a hi-hat
        for beat in (0.5, 1.5, 2.5, 3.25):
            add(right, at + beat * BEAT, stab(chord, 0.45) * 0.24)
        for s in range(8):
            add(right, at + (s + 0.5) * BEAT / 2, hat(0.09) * 0.07)
        # The subwoofer: kick and bass
        for beat in range(4):
            add(sub, at + beat * BEAT, kick())
        for beat, length in ((0.5, 0.2), (1.0, 0.2), (1.75, 0.3), (2.5, 0.2), (3.5, 0.22)):
            add(sub, at + beat * BEAT, bass(root, length) * 0.7)
    return [x / np.abs(x).max() * peak for x, peak in ((left, 0.5), (right, 0.5), (sub, 0.7))]


def write(path, channels, mask=0):
    """WAVEFORMATEXTENSIBLE: only it says which channel belongs to which speaker."""
    data = (np.clip(np.stack(channels, 1), -1, 1) * 32767).round().astype("<i2").tobytes()
    n = len(channels)
    if n == 1:
        fmt = struct.pack("<HHIIHH", 1, 1, RATE, RATE * 2, 2, 16)
    else:
        guid = bytes.fromhex("0100000000001000800000aa00389b71")
        fmt = struct.pack("<HHIIHHHHI", 0xFFFE, n, RATE, RATE * n * 2, n * 2, 16, 22, 16, mask) + guid
    path.write_bytes(b"RIFF" + struct.pack("<I", 20 + len(fmt) + len(data)) + b"WAVE"
                     + b"fmt " + struct.pack("<I", len(fmt)) + fmt + b"data" + struct.pack("<I", len(data)) + data)


def split(out, name, channels):
    write(out / f"{name}_LRC.wav", channels, L | R | C)
    for speaker, x in zip(("Left", "Right", "Sub"), channels):
        write(out / f"{name}_{speaker}.wav", [x])


def main():
    out = pathlib.Path(sys.argv[1])
    out.mkdir(parents=True, exist_ok=True)
    left, right, sub = music([CHORDS[bar % 4] for bar in range(BARS)])
    write(out / "Music_LRC.wav", [left, right, sub], L | R | C)
    write(out / "Music_LR_LFE.wav", [left, right, sub], L | R | LFE)
    for name, x in (("Left", left), ("Right", right), ("Sub", sub)):
        write(out / f"Music_{name}.wav", [x])
    t = np.arange(2 * RATE) / RATE
    tones = [0.25 * np.sin(2 * np.pi * f * t) for f in TONES]
    write(out / "Test_LRC.wav", tones, L | R | C)
    write(out / "Test_LR_LFE.wav", tones, L | R | LFE)
    for k in range(FRAGMENTS):
        split(out, f"Part{k}", music([CHORDS[k]] * 2))
        split(out, f"Tone{k}", [0.25 * np.sin(2 * np.pi * (f + k * TONE_STEP) * t[:RATE]) for f in TONES])
    print(*(f"{p.name} {p.stat().st_size}" for p in sorted(out.glob("*.wav"))), sep="\n")


if __name__ == "__main__":
    main()
