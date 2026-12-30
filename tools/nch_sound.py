"""The Northern Channel's own sounds, made from numbers alone.

Run by tools/northern_channel.py, which writes them to the pack's effects/
folder (git-ignored, like its pictures).
"""
import math
import os
import random
import struct
import wave

RATE = 22050


def band(noise, freq, q):
    """Noise through a band-pass whose middle moves: freq(t) in Hz (a state-variable filter)."""
    low = mid = 0.0
    out = []
    for i, n in enumerate(noise):
        f = 2 * math.sin(math.pi * min(freq(i / RATE), RATE / 6.5) / RATE)
        low += f * mid
        mid += f * (n - low - q * mid)
        out.append(mid)
    return out


def jet():
    """The Gargoyle Spout's jet, as long as the jet itself (90 frames, 1.5 s):
    a burst as it breaks out, a hard rushing hiss with a rumble and a gurgle
    under it, and a short run-out."""
    length, tail = 1.5, 0.3
    n = int((length + tail) * RATE)
    rnd = random.Random(90)
    noise = [rnd.uniform(-1, 1) for _ in range(n)]
    hiss = band(noise, lambda t: 2600 + 700 * math.exp(-t * 9) + 160 * math.sin(t * 41), 0.9)
    body = band(noise, lambda t: 760 + 520 * math.exp(-t * 12) + 90 * math.sin(t * 23 + 1), 0.6)
    rumble = band(noise, lambda t: 170, 0.8)
    wander, drift = 0.0, []
    for _ in range(n):  # a slow, uneven swell, so that it isn't a flat hiss
        wander += (rnd.uniform(-1, 1) - wander) * 0.004
        drift.append(wander)
    out = []
    for i in range(n):
        t = i / RATE
        rise = min(1.0, t / 0.02)
        burst = 1 + 0.9 * math.exp(-t * 11)
        end = 1.0 if t < length - 0.06 else math.exp(-(t - length + 0.06) * 14)
        gurgle = 0.85 + 0.15 * math.sin(t * math.tau * 17 + 5 * drift[i]) + 2.0 * drift[i]
        out.append((0.5 * hiss[i] + 1.0 * body[i] * gurgle + 1.3 * rumble[i]) * rise * burst * end)
    close = int(0.02 * RATE)
    for k in range(close):
        out[n - 1 - k] *= k / close
    top = max(abs(v) for v in out)
    return [v / top * 0.9 for v in out]


def write(folder):
    os.makedirs(folder, exist_ok=True)
    with wave.open(os.path.join(folder, "spout_jet.wav"), "wb") as f:
        f.setnchannels(1)
        f.setsampwidth(2)
        f.setframerate(RATE)
        f.writeframes(b"".join(struct.pack("<h", int(v * 32767)) for v in jet()))
