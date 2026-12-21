#!/usr/bin/env python3
"""Can this laptop hear somebody move? A measurement by hand, once, before any code for it exists: the laptop's own
speaker plays a quiet tone too high for most grown-ups to hear (about 19 kHz), its microphone listens, and what moves
shifts the echo by a few dozen Hz. Three takes of 8 s: sit still, wave a hand, walk behind the chair.

    python3 tests/doppler_measure.py             plays the tone through the laptop's speaker and records its microphone
    python3 tests/doppler_measure.py --empty     false alarms: 20 s to leave the room, then it listens until you come back
                                                 and press Enter (9 minutes at the most, before the screen locks)
    python3 tests/doppler_measure.py --made-up   the arithmetic on made-up sound: nothing is played, nothing recorded

Children, dogs and cats can hear this tone. Nothing else is played, your default output stays as it is, and the
recording is kept in memory only.
"""
import subprocess
import sys
import threading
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


def play_and_record(x, speaker, mic, hz):
    """What the microphone heard while the tone played, without its ends; None when the tone is not whole in it. The
    recording is read all the while: left in the pipe it would stop after 0.7 s and give back noise."""
    data = (np.clip(x, -1, 1) * 32767).astype("<i2").tobytes()
    rec = subprocess.Popen(["pw-record", "--raw", "--target", mic, "--rate", str(RATE), "--channels", "1", "--format", "s16", "-"],
                           stdout=subprocess.PIPE)
    got = []
    reader = threading.Thread(target=lambda: got.append(rec.stdout.read()), daemon=True)
    reader.start()
    try:
        time.sleep(0.3)
        subprocess.run(["pw-play", "--raw", "--target", speaker, "--rate", str(RATE), "--channels", "1", "--format", "s16", "-"],
                       input=data, timeout=len(x) / RATE + 10, check=True)
        time.sleep(0.3)
    finally:
        rec.terminate()
        rec.wait(5)
        reader.join(5)
    raw = got[0] if got else b""
    return whole_tone(np.frombuffer(raw[:len(raw) // 2 * 2], "<i2") / 32768, hz, len(x) / RATE)


def whole_tone(y, hz, seconds):
    """The part of a recording where the tone sounds, 0.3 s off each end; None when it is too short or has holes."""
    n = RATE // 10
    if len(y) < n * 10:
        return None
    wave = np.exp(-2j * np.pi * hz * np.arange(n) / RATE)
    level = np.array([abs((y[i:i + n] * wave).sum()) for i in range(0, len(y) - n + 1, n)])
    on = np.flatnonzero(level > np.percentile(level, 90) / 10)
    if not len(on) or on[-1] - on[0] + 1 < seconds * 10 * 0.85 or len(on) < 0.97 * (on[-1] - on[0] + 1):
        return None
    return y[(on[0] + 3) * n:(on[-1] - 2) * n]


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


def alarms(m, limit, hold=5):
    """Where the motion stays over the limit for half a second: the starts, in tenths of a second."""
    over, out, run = m > limit, [], 0
    for i, o in enumerate(over):
        run = run + 1 if o else 0
        if run == hold:
            out.append(i - hold + 1)
    return out


def empty(speaker, mic, hz, leave=20, longest=540, chunk=10):
    """An empty room: how often would it wake the screen for nobody, and does it hear you come back?"""
    back = []
    threading.Thread(target=lambda: (sys.stdin.readline(), back.append(time.time())), daemon=True).start()
    print(f"\nleave the room now, for about 7 minutes; you have {leave} s. When you are back, press Enter.", flush=True)
    time.sleep(leave)
    began, takes, lost = time.time(), [], 0
    while not back and time.time() - began < longest:
        at = time.time()
        x = play_and_record(tone(hz, chunk), speaker, mic, hz)
        if x is None or carrier(x, hz) < 20:
            lost += 1
        else:
            takes.append((at, motion(x, hz)))
    here = back[0] - 20 if back else float("inf")                  # the last 20 s before Enter are you, coming in
    away = [(at, m) for at, m in takes if at + chunk < here]
    mine = [m for at, m in takes if at + chunk >= here]
    if len(away) < 6:
        print("too short: under a minute of an empty room", file=sys.stderr)
        return 2
    quiet = np.concatenate([m for _, m in away])
    base = float(np.median(quiet))
    print(f"\n{len(quiet) / 600:.1f} minutes of an empty room heard" + (f", {lost} pieces lost" if lost else "") + f"; median {base:.0f} dB, loudest {quiet.max():.0f} dB")
    for over in (6, 10, 14, 18):
        hits = [at + i / 10 for at, m in away for i in alarms(m, base + over)]
        times = ", ".join(time.strftime("%H:%M:%S", time.localtime(t)) for t in hits[:6])
        woke = ("you: " + ("heard" if any(alarms(m, base + over) for m in mine) else "NOT heard")) if mine else "you: no Enter, not measured"
        print(f"  limit {base + over:4.0f} dB: {len(hits):2d} false alarms   {woke}" + (f"   ({times}{', …' if len(hits) > 6 else ''})" if hits else ""))
    return 0


def main():
    if "--made-up" in sys.argv:
        return made_up()
    speaker, mic = device("sinks", "Speaker"), device("sources", "Mic1")
    if not speaker or not mic:
        print("no laptop speaker or microphone found", file=sys.stderr)
        return 2
    print("looking for the tone this laptop plays and hears best…")
    heard = {hz: play_and_record(tone(hz, 2.5), speaker, mic, hz) for hz in TONES}
    levels = {hz: carrier(x, hz) for hz, x in heard.items() if x is not None}
    if not levels:
        print("the microphone did not get the tone whole even once: nothing measured", file=sys.stderr)
        return 2
    print("  " + "   ".join(f"{hz / 1000:g} kHz {v:.0f} dB" for hz, v in levels.items()))
    hz = max(levels, key=levels.get)
    if "--empty" in sys.argv:
        return empty(speaker, mic, hz, *(int(a) for a in sys.argv[sys.argv.index("--empty") + 1:]))
    takes = {}
    for name, what in TAKES:
        print(f"\n{name}: {what}", end="", flush=True)
        for n in (3, 2, 1):
            print(f"  {n}", end="", flush=True)
            time.sleep(1)
        print("  now", flush=True)
        x = play_and_record(tone(hz, TAKE), speaker, mic, hz)
        if x is None or carrier(x, hz) < 20:
            print("the tone is not whole in this recording: nothing measured, run it again", file=sys.stderr)
            return 2
        print(f"  heard for {len(x) / RATE:.1f} s, {carrier(x, hz):.0f} dB above the noise")
        takes[name] = motion(x, hz)
    verdict(levels[hz], takes)
    return 0


if __name__ == "__main__":
    sys.exit(main())
