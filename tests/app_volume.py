#!/usr/bin/env python3
"""The volume of an application that is not playing (services/Audio.qml, the Sound page and the bar's AUDIO popup), in
a private session: only applications running now are offered (a process of a name WirePlumber has seen play, or a client
connected to the sound server), one row for all the names of one application; a volume set for one of them is kept in
the setting audioAppVolumes; when that application starts to play, its sound gets that volume.
The sound server is the test's own PipeWire and WirePlumber, with every device monitor off (no sound card is ever
opened) and a null sink as the only output; the sound is silence.

    python3 tests/app_volume.py
"""
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from lsession import ROOT, session  # noqa: E402

WP = r'''Output/Audio:application.name:Zoplayer={"volume":0.125000, "channelMap":["FL", "FR"], "channelVolumes":[0.125000, 0.125000], "mute":false}
Output/Audio:application.name:Zoplayer.exe={"volume":1.000000, "mute":false}
Output/Audio:application.name:PipeWire\sALSA\s\ozoalsa\c={"volume":1.000000, "mute":false}
Output/Audio:application.name:Zolongname-Win64-Shipping.exe={"volume":1.000000, "mute":false}
Output/Audio:application.name:game={"volume":1.000000, "mute":false}
Output/Audio:application.name:Game.exe={"volume":1.000000, "mute":false}
Output/Audio:application.name:pactl={"volume":1.000000, "mute":false}
Output/Audio:application.name:Zogone={"volume":1.000000, "mute":false}
Output/Audio:application.name:cpal-pulseaudio-101219={"volume":1.000000, "mute":false}
Output/Audio:media.role:Zorole={"volume":1.000000, "mute":false}
Input/Audio:application.name:Zoinput={"volume":1.000000, "mute":false}
'''
RUNNING = ("zoplayer", "zoalsa", "Zolongname-Win64-Shipping.exe", "zorole", "zoinput", "Game.exe")     # processes of these names (sleep, copied)


def main():
    fails = []

    def check(ok, what):
        print(("ok    " if ok else "FAIL  ") + what, flush=True)
        if not ok:
            fails.append(what)

    pwrun = Path(tempfile.mkdtemp(prefix="zoria-pw-"))
    os.chmod(pwrun, 0o700)
    pwenv = {k: v for k, v in os.environ.items() if not k.startswith(("REVISH_", "ZAIAC_", "ZORIA_", "PIPEWIRE_", "PULSE_"))}
    pwenv.update(XDG_RUNTIME_DIR=str(pwrun), PIPEWIRE_RUNTIME_DIR=str(pwrun), DBUS_SESSION_BUS_ADDRESS="disabled:")
    conf = pwrun / "config/wireplumber/wireplumber.conf.d"
    conf.mkdir(parents=True)
    (conf / "90-test.conf").write_text("wireplumber.profiles = {\n  main = {\n" + "".join(f"    {m} = disabled\n" for m in (
        "monitor.alsa", "monitor.alsa-midi", "monitor.bluez", "monitor.bluez.midi", "monitor.bluez.seat-monitoring", "monitor.v4l2",
        "monitor.libcamera", "support.dbus", "support.reserve-device")) + "  }\n}\n")
    pwenv.update(XDG_CONFIG_HOME=str(pwrun / "config"), XDG_STATE_HOME=str(pwrun / "state"))
    pw = subprocess.Popen(["pipewire"], env=pwenv, stdout=subprocess.DEVNULL, stderr=open(pwrun / "pipewire.log", "w"))
    wp = play = None
    others = []
    try:
        t0 = time.time()
        while time.time() - t0 < 10 and not (pwrun / "pipewire-0").exists():
            time.sleep(0.2)
        check((pwrun / "pipewire-0").exists() and pw.poll() is None, "a PipeWire of the test's own")
        wp = subprocess.Popen(["wireplumber"], env=pwenv, stdout=open(pwrun / "wireplumber.log", "w"), stderr=subprocess.STDOUT)
        time.sleep(1.5)
        subprocess.run(["pw-cli", "create-node", "adapter", "{ factory.name=support.null-audio-sink node.name=dummy media.class=Audio/Sink "
                        "object.linger=true audio.position=[FL FR] }"], env=pwenv, capture_output=True, timeout=10)
        time.sleep(1)
        status = subprocess.run(["wpctl", "status"], env=pwenv, capture_output=True, text=True, timeout=10).stdout
        devices = status.split("Devices:")[1].split("Sinks:")[0] if "Devices:" in status else "?"
        check(wp.poll() is None and not re.search(r"\d+\. ", devices), "its WirePlumber opened no device (no sound card)" + ("" if not re.search(r"\d+\. ", devices) else ": " + devices))
        # the shell's own state folder may be a ZORIA profile's: WirePlumber's file is read from the session's base one
        base = pwrun / "base-state"
        with session("STANDARD", env_extra={"PIPEWIRE_RUNTIME_DIR": str(pwrun), "ZORIA_BASE_STATE_HOME": str(base)}) as env:
            state = base / "wireplumber"
            state.mkdir(parents=True, exist_ok=True)
            (state / "stream-properties").write_text(WP)

            def ipc(*a):
                return subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", "appvolume", *a], env=env, capture_output=True, text=True, timeout=30).stdout.strip()

            for name in RUNNING:
                shutil.copy(shutil.which("sleep"), pwrun / name)
                others.append(subprocess.Popen([str(pwrun / name), "300"], env=pwenv))
            others.append(subprocess.Popen(["pipewire-pulse"], env=pwenv, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL))
            t0 = time.time()
            while time.time() - t0 < 10 and not (pwrun / "pulse/native").exists():
                time.sleep(0.2)
            others.append(subprocess.Popen(["pactl", "subscribe"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
                                           env={**pwenv, "PULSE_SERVER": f"unix:{pwrun}/pulse/native", "PULSE_PROP": "application.name=Zoclient"}))
            time.sleep(1)
            ipc("refresh")          # what showing the Sound page does
            time.sleep(2)

            idle = dict(json.loads(ipc("idle") or "[]"))
            check(idle.get("Zoplayer") == 0.5, "a running application is offered with the volume WirePlumber kept (as shown): " + str(idle))
            check("Zoplayer.exe" not in idle, "its other name makes no second row")
            check("PipeWire ALSA [zoalsa]" in idle, "an escaped name is read back and matched")
            check("Zolongname-Win64-Shipping.exe" in idle, "a name longer than the kernel keeps is matched")
            check("Zoclient" in idle, "an application connected to the sound server is offered, though it never played")
            check("pactl" not in idle, "nor a second row by its process's name (Zoclient is a pactl)")
            check("Game.exe" in idle and "game" not in idle, "a name any program could have is not taken for the same one with .exe")
            check("Zogone" not in idle and not any(k.startswith("cpal-") for k in idle), "what is not running is not offered")
            check("Zorole" not in idle and "Zoinput" not in idle, "roles and inputs are not applications to turn down")
            check(not {k.lower() for k in idle} & {"quickshell", "wireplumber", "pipewire", "kded6"}, "the desktop's own programs are not offered")
            ipc("set", "Zoplayer", "30")
            time.sleep(1)
            check(json.loads(ipc("saved")).get("zoplayer") == 0.3, "a volume set while it is not playing is kept: " + ipc("saved"))
            check(dict(json.loads(ipc("idle"))).get("Zoplayer") == 0.3, "and shown")
            others[0].terminate()
            others[0].wait(5)
            ipc("refresh")
            time.sleep(2)
            check("Zoplayer" not in dict(json.loads(ipc("idle"))), "once it is closed its row goes")
            check(json.loads(ipc("saved")).get("zoplayer") == 0.3, "and its volume stays kept")

            silent = pwrun / "silence.wav"
            subprocess.run(["ffmpeg", "-v", "quiet", "-f", "lavfi", "-i", "anullsrc=r=48000:cl=stereo", "-t", "120", "-y", str(silent)], check=True)
            penv = {**pwenv}
            play = subprocess.Popen(["pw-cat", "--playback", "-P", '{ application.name = "Zoplayer" }', str(silent)], env=penv,
                                    stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            got = []
            t0 = time.time()
            while time.time() - t0 < 10:
                got = json.loads(ipc("playing") or "[]")
                if any(k == "Zoplayer" and abs(v - 0.3) < 0.02 for k, v in got):
                    break
                time.sleep(0.5)
            check(any(k == "Zoplayer" for k, v in got), "the shell sees Zoplayer play: " + str(got))
            check(any(k == "Zoplayer" and abs(v - 0.3) < 0.02 for k, v in got), "its sound got the volume set while it was not playing")
            check("Zoplayer" not in dict(json.loads(ipc("idle"))), "while it plays it is no longer among the ones not playing")
            ipc("set", "Zoplayer", "55")
            time.sleep(1)
            got = json.loads(ipc("playing"))
            check(any(k == "Zoplayer" and abs(v - 0.55) < 0.02 for k, v in got), "turning a playing one changes its sound: " + str(got))
            check(json.loads(ipc("saved")).get("zoplayer") == 0.55, "and is kept for the next time")
            play.terminate()
            play.wait(5)
            time.sleep(1)
            play = subprocess.Popen(["pw-cat", "--playback", "-P", '{ application.name = "Zoplayer.exe" }', str(silent)], env=penv,
                                    stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            t0 = time.time()
            while time.time() - t0 < 10:
                got = json.loads(ipc("playing") or "[]")
                if any(k == "Zoplayer.exe" and abs(v - 0.55) < 0.02 for k, v in got):
                    break
                time.sleep(0.5)
            check(any(k == "Zoplayer.exe" and abs(v - 0.55) < 0.02 for k, v in got), "a sound under its other name (.exe) gets the same volume: " + str(got))
            log = (Path(env["ZORIA_WORK"]) / "qs2.log").read_text(errors="replace")
            bad = [ln for ln in log.splitlines() if "Audio.qml" in ln or "SoundSettings.qml" in ln]
            check(not bad, "no QML error from Audio or the Sound page" + "".join("\n      " + ln for ln in bad[:4]))
    finally:
        for p in (play, *others, wp, pw):
            if p and p.poll() is None:
                p.terminate()
                try:
                    p.wait(5)
                except subprocess.TimeoutExpired:
                    p.kill()

    print("PASS" if not fails else f"FAIL ({len(fails)})")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
