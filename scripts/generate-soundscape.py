#!/usr/bin/env python3
"""Rebuild SoulHarbor's original PCM assets with Python and NumPy."""

from pathlib import Path
import wave

import numpy as np

RATE = 22050
RNG = np.random.default_rng(20261216)
OUT = Path(__file__).resolve().parents[1] / "client/assets/audio"


def noise(count, low, high):
    frequencies = np.fft.rfftfreq(count, d=1 / RATE)
    gain = (frequencies / np.maximum(frequencies, low)) ** 2
    gain /= 1 + (frequencies / high) ** 4
    signal = np.fft.irfft(np.fft.rfft(RNG.standard_normal(count)) * gain, n=count)
    return signal / signal.std()


def add_loop_event(track, position, sample):
    first = min(len(sample), len(track) - position)
    track[position:position + first] += sample[:first]
    track[:len(sample) - first] += sample[first:]


def audio(name, sample, peak):
    sample *= peak / np.max(np.abs(sample))
    pcm = np.rint(sample * 32767).astype("<i2")
    with wave.open(str(OUT / f"{name}.wav"), "wb") as out:
        out.setparams((1, 2, RATE, len(pcm), "NONE", "not compressed"))
        out.writeframes(pcm.tobytes())


def fire(count):
    track = 0.028 * noise(count, 65, 390) + 0.008 * noise(count, 200, 1900)
    for _ in range(120):
        duration = RNG.uniform(0.018, 0.078)
        t = np.arange(round(duration * RATE)) / RATE
        decay = np.minimum(t / 0.002, 1) * np.exp(-t * RNG.uniform(55, 105))
        snap = noise(len(t), 280, RNG.uniform(1300, 5200)) * decay
        add_loop_event(track, int(RNG.integers(count)), snap * RNG.uniform(0.022, 0.14))
    return track


def rain(count):
    phase = np.linspace(0, 2 * np.pi, count, endpoint=False)
    track = (0.037 + 0.009 * np.sin(3 * phase)) * noise(count, 280, 5500)
    track += 0.018 * noise(count, 120, 450)
    for _ in range(165):
        t = np.arange(round(RNG.uniform(0.014, 0.054) * RATE)) / RATE
        drop = np.sin(2 * np.pi * RNG.uniform(430, 900) * t) + noise(len(t), 900, 5200) * 0.4
        drop *= np.minimum(t / 0.004, 1) * np.exp(-t * 104)
        add_loop_event(track, int(RNG.integers(count)), drop * RNG.uniform(0.016, 0.09))
    return track


def paper(duration):
    t = np.arange(round(RATE * duration)) / RATE
    envelope = np.sin(np.pi * t / duration) ** 2
    motion = 0.72 + 0.28 * np.sin(2 * np.pi * (7 * t + 11 * t * t))
    return (0.76 * noise(len(t), 430, 3900) + 0.24 * noise(len(t), 190, 1800)) * envelope * motion


def cafe(count):
    track = 0.024 * noise(count, 85, 780) + 0.006 * noise(count, 500, 1900)
    for seconds in (1.7, 5.3, 9.6, 10.45, 14.2, 17.8):
        add_loop_event(track, round(seconds * RATE), paper(RNG.uniform(0.28, 0.6)) * RNG.uniform(0.032, 0.075))
    return track


def seal():
    t = np.arange(round(RATE * 0.4)) / RATE
    attack = np.minimum(t / 0.004, 1)
    press = (np.sin(2 * np.pi * 180 * t) + 0.38 * np.sin(2 * np.pi * 273 * t)) * np.exp(-29 * t)
    click = noise(len(t), 900, 4200) * np.exp(-76 * t) * 0.20
    ring = np.sin(2 * np.pi * 1150 * t) * np.exp(-34 * t) * 0.10
    return (press + click + ring) * attack


if __name__ == "__main__":
    OUT.mkdir(parents=True, exist_ok=True)
    for name, generator in (("fireside", fire), ("window-rain", rain), ("cafe-pages", cafe)):
        audio(name, generator(RATE * 19), 0.67)
    audio("wax-seal", seal(), 0.78)
    audio("sticky-paper", paper(0.27), 0.74)
