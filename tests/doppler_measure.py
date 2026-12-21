#!/usr/bin/env python3
"""Can this laptop hear somebody move? A measurement by hand, once, before any code for it exists: the laptop's own
speaker plays a quiet tone too high for most grown-ups to hear (about 19 kHz), its microphone listens, and what moves
shifts the echo by a few dozen Hz. Three takes of 8 s: sit still, wave a hand, walk behind the chair.

    python3 tests/doppler_measure.py             plays the tone through the laptop's speaker and records its microphone
    python3 tests/doppler_measure.py --made-up   the arithmetic on made-up sound: nothing is played, nothing recorded

Children, dogs and cats can hear this tone. Nothing else is played, your default output stays as it is, and the
recording is kept in memory only.
"""
import subprocess
import sys
import time

import numpy as np

RATE, TAKE, LEVEL = 48000, 8.0, 0.12
TONES = (18500, 19000, 19500, 20000)
TAKES = (("still", "sit still, hands off the keyboard"), ("hand", "wave a hand over the keyboard, slowly"),
         ("behind", "get up and walk behind the chair"))


def tone(hz, seconds):
    t = np.arange(int(RATE * seconds)) / RATE
    ramp = np.minimum(1, np.minimum(t, seconds - t) / 0.15)          # no click at either end
    return LEVEL * ramp * np.sin(2 * np.pi * hz * t)


def spectrum(x):
    """Power for every tenth of a second, 5.9 Hz a line."""
    n, hop = 8192, 4800
    w = np.hanning(n)
    return np.array([np.abs(np.fft.rfft(x[i:i + n] * w)) ** 2 for i in range(0, len(x) - n, hop)]), RATE / n


def carrier(x, hz):
    """How far the tone stands out of the noise around it, in dB."""
    p, step = spectrum(x)
    p = p.mean(0)
    at = int(round(hz / step))
    return 10 * np.log10(p[at - 1:at + 2].max() / np.median(p[at - 120:at - 60]))


def motion(x, hz):
    """The echo's shifted part against the tone itself, in dB, for every tenth of a second: 25 to 250 Hz on both sides
    (0.2 to 2.2 m/s towards or away)."""
    p, step = spectrum(x)
    at, a, b = int(round(hz / step)), int(25 / step) + 1, int(250 / step)
    sides = np.concatenate([p[:, at - b:at - a], p[:, at + a:at + b]], axis=1).mean(1)
    return 10 * np.log10(sides / p[:, at - 1:at + 2].max(1))


def device(kind, word):
    out = subprocess.run(["pactl", "list", "short", kind], capture_output=True, text=True, check=True).stdout
    return next((line.split("\t")[1] for line in out.splitlines() if word in line and ".monitor" not in line), None)


def play_and_record(x, speaker, mic):
    data = (np.clip(x, -1, 1) * 32767).astype("<i2").tobytes()
    rec = subprocess.Popen(["pw-record", "--raw", "--target", mic, "--rate", str(RATE), "--channels", "1", "--format", "s16", "-"],
                           stdout=subprocess.PIPE)
    try:
        time.sleep(0.3)
        play = subprocess.Popen(["pw-play", "--raw", "--target", speaker, "--rate", str(RATE), "--channels", "1", "--format", "s16", "-"],
                                stdin=subprocess.PIPE)
        play.stdin.write(data)
        play.stdin.close()
        want = int(RATE * (len(x) / RATE + 0.2)) * 2
        got = rec.stdout.read(want)
        play.wait(5)
    finally:
        rec.terminate()
        rec.wait(5)
    return np.frombuffer(got[:len(got) // 2 * 2], "<i2")[int(RATE * 0.7):-int(RATE * 0.5)] / 32768


def verdict(level, takes):
    print(f"\nthe tone stands {level:.0f} dB above the noise" + ("" if level > 20 else ": too weak, this microphone or speaker drops it"))
    limit = np.percentile(takes["still"], 95) + 3
    print(f"{'':8}{'median':>9}{'loudest':>9}   above the limit of sitting still ({limit:.0f} dB)")
    share = {}
    for name, m in takes.items():
        share[name] = float((m > limit).mean())
        print(f"{name:8}{np.median(m):8.0f} {np.percentile(m, 95):8.0f}    {share[name]:4.0%} of the time")
    good = {n: level > 20 and share[n] > 0.4 for n in ("hand", "behind")}
    print("\nhand:   " + ("heard" if good["hand"] else "not heard reliably") + "\nbehind: " + ("heard" if good["behind"] else "not heard reliably"))
    return good


def made_up():
    rng = np.random.default_rng(1)
    def take(speed, echo):
        t = np.arange(int(RATE * 6)) / RATE
        way = speed / (2 * np.pi * 0.7) * np.sin(2 * np.pi * 0.7 * t)          # to and fro
        return 0.05 * np.sin(2 * np.pi * 19000 * t) + echo * np.sin(2 * np.pi * 19000 * (t - 2 * way / 343)) + rng.normal(0, 1e-3, len(t))
    x = {"still": take(0, 0.002), "hand": take(0.8, 0.002), "behind": take(1.0, 0.00001)}
    good = verdict(carrier(x["still"], 19000), {n: motion(v, 19000) for n, v in x.items()})
    ok = good == {"hand": True, "behind": False}                              # an echo under the noise must not count
    print("\nthe arithmetic is " + ("right" if ok else "WRONG"))
    return 0 if ok else 1


def main():
    if "--made-up" in sys.argv:
        return made_up()
    speaker, mic = device("sinks", "Speaker"), device("sources", "Mic1")
    if not speaker or not mic:
        print("no laptop speaker or microphone found", file=sys.stderr)
        return 2
    print("looking for the tone this laptop plays and hears best…")
    levels = {hz: carrier(play_and_record(tone(hz, 2.5), speaker, mic), hz) for hz in TONES}
    print("  " + "   ".join(f"{hz / 1000:g} kHz {v:.0f} dB" for hz, v in levels.items()))
    hz = max(levels, key=levels.get)
    takes = {}
    for name, what in TAKES:
        print(f"\n{name}: {what}", end="", flush=True)
        for n in (3, 2, 1):
            print(f"  {n}", end="", flush=True)
            time.sleep(1)
        print("  now", flush=True)
        takes[name] = motion(play_and_record(tone(hz, TAKE), speaker, mic), hz)
    verdict(levels[hz], takes)
    return 0


if __name__ == "__main__":
    sys.exit(main())
