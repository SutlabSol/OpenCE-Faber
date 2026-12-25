#!/usr/bin/env python3
"""
Clean-Room Synthesized Audio Generator for FaberCE / FaberSuite.

Replaces the 4 Halo-derived WAV files in port/assets/sounds/ with 100% original
22050 Hz, 16-bit signed mono PCM synthesized audio effects matching skulls.c:
  - grunt_birthday_party.wav: Celebratory synth-pop horn fanfare + sparkles
  - skull_sfx1.wav: Resonant sci-fi crystal pickup chime
  - skull_sfx2.wav: Metallic descending plasma carrier-drop alert
  - skull_sfx3.wav: Seamless loopable ethereal sci-fi floor shimmer
"""

from __future__ import annotations

import argparse
import wave
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parent.parent
SR = 22050


def _write_wav(path: Path, samples: np.ndarray) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    peak = float(np.max(np.abs(samples)))
    if peak > 0.92:
        samples = samples * (0.92 / peak)
    pcm = np.clip(samples * 32767.0, -32768.0, 32767.0).astype("<i2")
    with wave.open(str(path), "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(SR)
        w.writeframes(pcm.tobytes())


def synth_birthday_fanfare() -> np.ndarray:
    dur = 1.45
    t = np.linspace(0.0, dur, int(SR * dur), endpoint=False)
    sig = np.zeros_like(t)
    # Cheerful synth fanfare triad + major-9th arpeggio + sparkle confetti pops
    notes = [
        (0.00, 0.20, 523.25, 0.25),   # C5
        (0.11, 0.22, 659.25, 0.25),   # E5
        (0.22, 0.22, 783.99, 0.28),   # G5
        (0.34, 0.78, 1046.50, 0.34),  # C6 held
        (0.34, 0.78, 659.25, 0.20),   # E5 harmony
        (0.34, 0.78, 783.99, 0.20),   # G5 harmony
        (0.55, 0.45, 1318.51, 0.16),  # E6 shimmer
    ]
    for st, length, freq, amp in notes:
        mask = (t >= st) & (t < st + length)
        lt = t[mask] - st
        env = np.minimum(lt / 0.015, 1.0) * np.exp(-lt * 3.8)
        brass = (
            0.55 * np.sin(2 * np.pi * freq * lt)
            + 0.25 * np.sin(2 * np.pi * freq * 2.0 * lt)
            + 0.12 * np.sin(2 * np.pi * freq * 3.0 * lt)
        )
        sig[mask] += amp * env * brass

    # Subtle filtered noise confetti pop bursts
    rng = np.random.default_rng(42)
    noise = rng.normal(0.0, 1.0, len(t))
    for pop_t in (0.04, 0.18, 0.33, 0.48, 0.66):
        lt = t - pop_t
        m = (lt >= 0.0) & (lt < 0.09)
        env = np.exp(-lt[m] * 45.0)
        sig[m] += 0.14 * env * np.sin(2 * np.pi * (1800.0 + 400.0 * np.cos(80 * lt[m])) * lt[m]) + 0.05 * env * noise[m]
    return sig


def synth_pickup_chime() -> np.ndarray:
    dur = 1.15
    t = np.linspace(0.0, dur, int(SR * dur), endpoint=False)
    sig = np.zeros_like(t)
    # Crystalline ascending resonance + warm sub bass
    sig += 0.35 * np.exp(-t * 4.5) * np.sin(2 * np.pi * 110.0 * t)
    for idx, freq in enumerate((587.33, 880.0, 1174.66, 1760.0)):
        st = idx * 0.055
        m = t >= st
        lt = t[m] - st
        env = np.minimum(lt / 0.008, 1.0) * np.exp(-lt * (3.6 + idx * 0.5))
        sig[m] += 0.22 * env * np.sin(2 * np.pi * freq * lt + 0.4 * np.sin(2 * np.pi * 6.0 * lt))
    return sig


def synth_carrier_drop() -> np.ndarray:
    dur = 1.05
    t = np.linspace(0.0, dur, int(SR * dur), endpoint=False)
    # Descending plasma bell stinger
    sweep_f = 740.0 * np.exp(-t * 1.4) + 180.0
    phase = 2 * np.pi * np.cumsum(sweep_f) / SR
    env = np.minimum(t / 0.01, 1.0) * np.exp(-t * 3.8)
    sig = env * (0.42 * np.sin(phase) + 0.18 * np.sin(2.41 * phase))
    return sig


def synth_floor_hum() -> np.ndarray:
    dur = 2.50
    n = int(SR * dur)
    t = np.linspace(0.0, dur, n, endpoint=False)
    # Integer-cycle harmonic shimmer so start and end phase match seamlessly for looping
    freqs = [110.0, 165.0, 220.0, 330.0, 440.0, 660.0]
    sig = np.zeros_like(t)
    for i, f in enumerate(freqs):
        cycles = round(f * dur)
        exact_f = cycles / dur
        lfo = 0.72 + 0.28 * np.sin(2 * np.pi * (i + 1) * t / dur)
        sig += (0.18 / (i + 1)) * lfo * np.sin(2 * np.pi * exact_f * t)
    return sig


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument(
        "--suite-root",
        default=str(Path(__file__).resolve().parent.parent.parent.parent / "FaberOnline" / "FaberOnline - Testing"),
    )
    args = ap.parse_args()

    clips = {
        "grunt_birthday_party.wav": synth_birthday_fanfare(),
        "skull_sfx1.wav": synth_pickup_chime(),
        "skull_sfx2.wav": synth_carrier_drop(),
        "skull_sfx3.wav": synth_floor_hum(),
    }

    targets = [ROOT / "port/assets/sounds"]
    sr = Path(args.suite_root)
    if (sr / "port/assets/sounds").is_dir():
        targets.append(sr / "port/assets/sounds")

    for d in targets:
        for fn, data in clips.items():
            _write_wav(d / fn, data)
    print(f"Generated 4 original 22050Hz 16-bit WAV clips in {len(targets)} location(s)")


if __name__ == "__main__":
    main()
