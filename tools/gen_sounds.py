#!/usr/bin/python3
"""Synthesise Bliep's warning sounds into design/sounds/*.wav (16 kHz mono, 16 bit: what the board plays).

Plain Python, no numpy: every sound is built from a few small instruments (an FM bell, a wooden tick, a gliding
tone, a noise crackle), then gets a short echo, a high-pass for the small speaker and a peak normalisation.
The output is deterministic, so regenerating only changes the files when this script changes.
"""

from __future__ import annotations

import math
import random
import struct
import wave
from pathlib import Path

RATE = 16000
OUT = Path(__file__).resolve().parents[1] / "design" / "sounds"
SPEAKER_LOW_HZ = 280  # the board's speaker hardly reproduces anything lower
TAU = 2 * math.pi


def hz(midi: float) -> float:
    return 440.0 * 2 ** ((midi - 69) / 12)


def silence(seconds: float) -> list[float]:
    return [0.0] * int(seconds * RATE)


def mix(buf: list[float], at: float, part: list[float], gain: float = 1.0) -> None:
    start = int(at * RATE)
    for i, value in enumerate(part):
        if start + i < len(buf):
            buf[start + i] += value * gain


def envelope(i: int, attack: float, decay: float) -> float:
    t = i / RATE
    if t < attack:
        return t / attack
    return math.exp(-(t - attack) / decay)


def bell(freq: float, seconds: float, decay: float = 0.35, ratio: float = 2.0, index: float = 2.5) -> list[float]:
    """Soft FM bell: the brightness (modulation index) fades faster than the tone itself.

    The index is capped so the strongest sidebands (Carson's rule) stay below half the sample rate: above it they
    would fold back as a metallic, out-of-tune ring. The last 15 % fades out, so a bell never stops abruptly.
    """
    index = min(index, max(0.0, (RATE / 2 - freq) / (freq * ratio) - 1))
    count = int(seconds * RATE)
    release = int(count * 0.15)
    out = []
    for i in range(count):
        t = i / RATE
        mod = index * math.exp(-t / (decay * 0.4)) * math.sin(TAU * freq * ratio * t)
        tone = math.sin(TAU * freq * t + mod) + 0.18 * math.sin(TAU * freq * 3.01 * t)
        out.append(tone * envelope(i, 0.004, decay) * min(1.0, (count - i) / release))
    return out


def tick(freq: float, seconds: float = 0.06) -> list[float]:
    """Wooden tick: a short, slightly inharmonic knock."""
    out = []
    for i in range(int(seconds * RATE)):
        t = i / RATE
        tone = math.sin(TAU * freq * t) + 0.5 * math.sin(TAU * freq * 2.76 * t) * math.exp(-t / 0.008)
        out.append(tone * envelope(i, 0.001, 0.018))
    return out


def glide(start: float, end: float, seconds: float, vibrato: float = 0.0, fade: float = 0.0,
          gate: list[tuple[float, float]] | None = None) -> list[float]:
    """Rounded tone (sine plus a little third harmonic) that glides exponentially from start to end Hz.

    vibrato is its depth in semitones; fade the share of the end that fades out; gate a list of (from, to)
    seconds in which the tone is silent, for a stuttering signal.
    """
    out = []
    phase = 0.0
    wobble = 0.0
    gain = 0.0
    soften = 1 - math.exp(-1 / (0.003 * RATE))  # gate edges ramp in ~3 ms instead of clicking
    count = int(seconds * RATE)
    for i in range(count):
        t = i / RATE
        progress = i / count
        freq = start * (end / start) ** progress
        if vibrato:
            wobble += TAU * (6 - 4 * progress) / RATE  # the vibrato slows from 6 to 2 Hz
            freq *= 2 ** (vibrato * math.sin(wobble) / 12)
        phase += TAU * freq / RATE
        level = min(1.0, t / 0.01)
        if fade and progress > 1 - fade:
            level *= (1 - progress) / fade
        if gate and any(a <= t < b for a, b in gate):
            level = 0.0
        gain += soften * (level - gain)
        out.append(gain * (math.sin(phase) + 0.2 * math.sin(3 * phase)))
    return out


def crackle(seconds: float, rng: random.Random, density: float) -> list[float]:
    """Sparse clicks of noise, like a bad connection."""
    out = [0.0] * int(seconds * RATE)
    i = 0
    while i < len(out):
        if rng.random() < density:
            burst = rng.randint(20, 90)
            for j in range(burst):
                if i + j < len(out):
                    out[i + j] = rng.uniform(-1, 1) * (1 - j / burst)
            i += burst
        i += 40
    return out


def smooth(samples: list[float], seconds: float) -> list[float]:
    """One-pole low-pass: softens the crackle."""
    alpha = 1 - math.exp(-1 / (seconds * RATE))
    out = []
    value = 0.0
    for sample in samples:
        value += alpha * (sample - value)
        out.append(value)
    return out


def echo(buf: list[float], delay: float, feedback: float) -> list[float]:
    step = int(delay * RATE)
    out = buf + [0.0] * step * 3
    for i in range(step, len(out)):
        out[i] += out[i - step] * feedback
    return out


def finish(buf: list[float], peak: float) -> list[float]:
    """High-pass for the speaker, soft clip, normalise to the given peak and fade the very end."""
    alpha = 1 / (1 + TAU * SPEAKER_LOW_HZ / RATE)
    out = []
    prev_in = prev_out = 0.0
    for sample in buf:
        prev_out = alpha * (prev_out + sample - prev_in)
        prev_in = sample
        out.append(prev_out)
    top = max(abs(s) for s in out) or 1.0
    out = [math.tanh(1.2 * s / top) for s in out]
    top = max(abs(s) for s in out) or 1.0
    out = [s / top * peak for s in out]
    tail = int(0.03 * RATE)
    for i in range(tail):
        out[-1 - i] *= i / tail
    return out


def battery_low() -> list[float]:
    """Bliep runs out of energy: a friendly descending arpeggio that slows down, then a tone that sags and dies."""
    buf = silence(2.4)
    for at, note, gain in ((0.00, 84, 1.0), (0.17, 79, 0.85), (0.38, 76, 0.75), (0.64, 72, 0.7)):
        mix(buf, at, bell(hz(note), 0.9, decay=0.3), gain)
    mix(buf, 0.95, glide(hz(72), hz(65), 1.1, vibrato=0.25, fade=0.6), 0.6)
    mix(buf, 2.0, bell(hz(60), 0.35, decay=0.08, ratio=1.0, index=0.8), 0.7)  # a last, tired blip
    return finish(echo(buf, 0.13, 0.28), 0.8)


def claude_limit() -> list[float]:
    """Running out of room: ticks that speed up and climb like a filling gauge, then a questioning rising chime."""
    buf = silence(2.5)  # room for the last bell to ring out
    at = 0.0
    interval = 0.21
    step = 0
    while at < 1.25:
        base = 1500 if step % 2 else 1800
        mix(buf, at, tick(base * 2 ** (at / 2.5)), 0.9)
        at += interval
        interval = max(0.075, interval * 0.84)
        step += 1
    mix(buf, 0.0, glide(hz(69), hz(76), 1.3, fade=0.15), 0.08)  # the gauge filling up under the ticks
    mix(buf, 1.38, bell(hz(79), 1.0, decay=0.4, ratio=3.5, index=1.6), 0.8)
    mix(buf, 1.56, bell(hz(86), 0.85, decay=0.45, ratio=3.5, index=1.6), 0.85)  # up a fifth: "hm?"
    return finish(echo(buf, 0.11, 0.3), 0.85)


def site_down() -> list[float]:
    """A site went offline: a clear two-tone call, twice, then a signal that stutters, crackles and drops away."""
    rng = random.Random(7)
    buf = silence(2.6)
    for at in (0.0, 0.42):
        mix(buf, at, bell(hz(81), 0.4, decay=0.18, ratio=1.0, index=1.2), 1.0)
        mix(buf, at + 0.17, bell(hz(77), 0.45, decay=0.2, ratio=1.0, index=1.2), 1.0)
    gaps = []
    t = 0.12
    while t < 0.95:
        length = rng.uniform(0.02, 0.07)
        gaps.append((t, t + length))
        t += length + rng.uniform(0.04, 0.12)
    mix(buf, 0.92, glide(1250, 260, 1.0, fade=0.35, gate=gaps), 0.75)
    mix(buf, 1.0, smooth(crackle(0.9, rng, 0.05), 0.00015), 0.7)
    mix(buf, 2.05, bell(hz(64), 0.45, decay=0.12, ratio=1.0, index=0.6), 0.9)  # offline: one dull knock
    return finish(echo(buf, 0.09, 0.22), 0.9)


def volume() -> list[float]:
    """Feedback for the volume buttons: a short, bright two-note blip, played at the new volume."""
    buf = silence(0.25)
    mix(buf, 0.0, bell(hz(81), 0.12, decay=0.05, ratio=1.0, index=0.8), 0.8)
    mix(buf, 0.06, bell(hz(88), 0.18, decay=0.07, ratio=1.0, index=0.8), 1.0)
    return finish(buf, 0.8)


def connected() -> list[float]:
    """Bluetooth link made: three quick notes climbing a major chord, the last one ringing on with a bright shimmer."""
    buf = silence(0.75)
    for at, note, gain in ((0.0, 76, 0.7), (0.07, 80, 0.8), (0.14, 83, 1.0)):
        mix(buf, at, bell(hz(note), 0.5 if note == 83 else 0.2, decay=0.18 if note == 83 else 0.07, index=1.5), gain)
    mix(buf, 0.14, bell(hz(95), 0.35, decay=0.1, ratio=1.0, index=0.5), 0.25)  # shimmer an octave up
    return finish(echo(buf, 0.08, 0.2), 0.8)


def disconnected() -> list[float]:
    """Bluetooth link lost: two notes stepping down, the second one sagging away like a signal fading out."""
    buf = silence(0.8)
    mix(buf, 0.0, bell(hz(79), 0.22, decay=0.08, index=1.2), 0.9)
    mix(buf, 0.12, bell(hz(72), 0.3, decay=0.12, index=1.2), 0.8)
    mix(buf, 0.16, glide(hz(72), hz(66), 0.45, fade=0.8), 0.35)
    return finish(echo(buf, 0.08, 0.2), 0.75)


SOUNDS = {"battery_low": battery_low, "claude_limit": claude_limit, "site_down": site_down, "volume": volume,
          "connected": connected, "disconnected": disconnected}


def write(path: Path, samples: list[float]) -> None:
    with wave.open(str(path), "wb") as out:
        out.setnchannels(1)
        out.setsampwidth(2)
        out.setframerate(RATE)
        out.writeframes(b"".join(struct.pack("<h", round(s * 32767)) for s in samples))


def main() -> None:
    OUT.mkdir(parents=True, exist_ok=True)
    for name, make in SOUNDS.items():
        samples = make()
        write(OUT / f"{name}.wav", samples)
        print(f"{name}.wav: {len(samples) / RATE:.2f} s")


if __name__ == "__main__":
    main()
