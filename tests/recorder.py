#!/usr/bin/env python3
"""The screen recorder (services/Rec.qml, scripts/record.sh) in a private headless Wayfire: what to record is pointed at
as for a screenshot, nothing runs or counts before that, Esc is no failure, a stop while choosing takes the picker away,
and the files are what was asked. Its sound is that of the speakers, there without asking for it: a tone played on a sound
server of the test's own, with no sound card, is in the file (nothing is heard here).

    python3 tests/recorder.py
"""
import json
import os
import re
import subprocess
import sys
import tempfile
import time
from pathlib import Path
from urllib.parse import quote

sys.path.insert(0, str(Path(__file__).resolve().parent))
from shots import ROOT  # noqa: E402
from wsession import session  # noqa: E402

HELPER = str(ROOT / "bin/zoria-helper")


class Sound:
    """A PipeWire, a WirePlumber that opens no device and a PulseAudio server of the test's own, with a tone on their only output."""
    def __init__(self, run):
        run.mkdir(mode=0o700)
        self.env = {k: v for k, v in os.environ.items() if not k.startswith(("REVISH_", "ZAIAC_", "ZORIA_", "PIPEWIRE_", "PULSE_"))}
        self.env.update(XDG_RUNTIME_DIR=str(run), PIPEWIRE_RUNTIME_DIR=str(run), DBUS_SESSION_BUS_ADDRESS="disabled:",
                        XDG_CONFIG_HOME=str(run / "config"), XDG_STATE_HOME=str(run / "state"), PULSE_SERVER=f"unix:{run}/pulse/native")
        conf = run / "config/wireplumber/wireplumber.conf.d"
        conf.mkdir(parents=True)
        (conf / "90-test.conf").write_text("wireplumber.profiles = {\n  main = {\n" + "".join(f"    {m} = disabled\n" for m in (
            "monitor.alsa", "monitor.alsa-midi", "monitor.bluez", "monitor.bluez.midi", "monitor.bluez.seat-monitoring", "monitor.v4l2",
            "monitor.libcamera", "support.dbus", "support.reserve-device")) + "  }\n}\n")
        self.run, self.programs = run, []

    def start(self, *cmd):
        self.programs.append(subprocess.Popen(cmd, env=self.env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL))

    def ask(self, *cmd):
        return subprocess.run(cmd, env=self.env, capture_output=True, text=True, timeout=10).stdout.strip()

    def wait(self, test):
        t0 = time.time()
        while time.time() - t0 < 15:
            if test():
                return True
            time.sleep(0.2)
        return False

    def __enter__(self):
        try:
            self.start("pipewire")
            self.wait((self.run / "pipewire-0").exists)
            self.start("wireplumber")
            self.start("pipewire-pulse")
            self.wait((self.run / "pulse/native").exists)
            self.ask("pw-cli", "create-node", "adapter", "{ factory.name=support.null-audio-sink node.name=dummy media.class=Audio/Sink "
                     "object.linger=true audio.position=[FL FR] }")
            self.ready = self.wait(lambda: self.ask("pactl", "get-default-sink") == "dummy")
            self.sinks = self.ask("pactl", "list", "short", "sinks")
            tone = self.run / "tone.wav"
            subprocess.run(["ffmpeg", "-v", "error", "-f", "lavfi", "-i", "sine=frequency=440:sample_rate=48000", "-t", "120", "-ac", "2", str(tone)], check=True)
            if self.ready and len(self.sinks.splitlines()) == 1:       # never on anything but the output of its own
                self.start("pw-cat", "--playback", str(tone))
        except BaseException:
            self.__exit__()
            raise
        return self

    def __exit__(self, *_):
        for p in reversed(self.programs):
            p.terminate()
        for p in self.programs:
            try:
                p.wait(5)
            except subprocess.TimeoutExpired:
                p.kill()


def loudness(file):
    """The mean volume of the file's sound in dB, or None when it has no sound track."""
    r = subprocess.run(["ffmpeg", "-hide_banner", "-nostdin", "-i", str(file), "-vn", "-af", "volumedetect", "-f", "null", "-"], capture_output=True, text=True)
    m = re.search(r"mean_volume: (-?[\d.]+) dB", r.stderr)
    return float(m.group(1)) if m else None


def main():
    fails = []

    def check(ok, what):
        print(("ok    " if ok else "FAIL  ") + what, flush=True)
        if not ok:
            fails.append(what)

    with tempfile.TemporaryDirectory(prefix="zoria-rec-") as tmp:
        work = Path(tmp)
        (work / "bin").mkdir()

        def stand_in(name, text):
            (work / "bin" / name).write_text("#!/bin/sh\n" + text)
            (work / "bin" / name).chmod(0o755)

        path = f"{work / 'bin'}:{os.environ['PATH']}"
        stand_in("wf-recorder", f'echo "$@" > {work}/args\n')
        for audio in ("1", "0"):
            subprocess.run(["sh", str(ROOT / "scripts/record.sh"), "run", "screen", str(work / "x.mp4"), "30", audio, "DP-9"],
                           env={"PATH": path, "HOME": tmp, "ZORIA_COMPOSITOR": "wayfire"}, check=True)
            args = (work / "args").read_text().split()
            check(("--audio=@DEFAULT_MONITOR@" in args) == (audio == "1") and "--audio" not in args and args[args.index("-o") + 1] == "DP-9",
                  f"sound {audio}: the speakers or nothing, never the microphone; the screen by its name ({args})")
        (work / "bin/wf-recorder").unlink()

        stand_in("notify-send", f'echo "$@" >> {work}/notes\n')
        out = work / "out"
        with Sound(work / "snd") as sound, \
             session("STANDARD", extra={"config.crtEffects": False, "config.recordDir": str(out), "config.recordAudio": False},      # the last is the old switch, off in every look saved before
                     env_extra={"PATH": path, "PIPEWIRE_RUNTIME_DIR": str(work / "snd"), "PULSE_SERVER": sound.env["PULSE_SERVER"]}, plugins_extra=("stipc",)) as env:
            check(sound.ready and "dummy" in sound.sinks and len(sound.sinks.splitlines()) == 1, f"a sound server of the test's own, with no sound card ({sound.sinks!r})")
            heard = []

            def ipc(*a):
                return subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", *a], env=env, capture_output=True, text=True, timeout=30).stdout.strip()

            def wf(method, data):
                subprocess.run([HELPER, "wf", method, json.dumps(data)], env=env, capture_output=True)
                time.sleep(0.15)

            def until(test, secs=8):
                t0 = time.time()
                while time.time() - t0 < secs:
                    if test():
                        return True
                    time.sleep(0.1)
                return False

            def key(name):
                for down in (True, False):
                    wf("stipc/feed_key", {"key": name, "state": down})

            def said():
                text = (work / "notes").read_text() if (work / "notes").exists() else ""
                (work / "notes").unlink(missing_ok=True)
                return text

            def picking():
                return json.loads(ipc("screenshot", "pickState") or "{}").get("active")

            def saved():
                """Stops, waits for the file, and says how big its picture is."""
                time.sleep(2)
                ipc("record", "stop")
                until(lambda: ipc("record", "state").startswith("idle") and (work / "notes").exists())
                note = said()
                files = list(out.glob("*.mp4"))
                if len(files) != 1:
                    return None, note
                r = subprocess.run(["ffprobe", "-v", "error", "-select_streams", "v:0", "-show_entries", "stream=width,height,duration", "-of", "csv=p=0", str(files[0])], capture_output=True, text=True)
                heard.append(loudness(files[0]))
                files[0].rename(files[0].with_suffix(".seen"))
                w, h, secs = (r.stdout.strip().split(",") + ["", "", "0"])[:3]
                return f"{w},{h}" if float(secs or 0) > 1.2 else f"{w},{h}, only {secs} s", note

            until(lambda: "wlroots" in ipc("record", "state"))
            whole = json.loads(ipc("action", "inspect")).get("screen", [])
            ipc("record", "start", "screen")
            started, asked, note = until(lambda: ipc("record", "state").startswith("recording")), picking(), said()
            check(started and not asked and note == "", f"the only screen: it records at once, with no balloon in the picture ({started}, {asked}, {note.strip()})")
            check(until(lambda: json.loads(ipc("desk", "barFrame") or "{}").get("transient")), "the bar shows that it records, and stops it at a click, in every preset")
            got, note = saved()
            check(got == f"{whole[0]},{whole[1]}" and "saved" in note, f"the whole screen, {whole} ({got}, {note.strip()})")
            check(bool(heard) and heard[-1] is not None and heard[-1] > -40, f"with what the speakers played, though nobody switched it on ({heard} dB)")
            ipc("settings", "apply", quote(json.dumps({"config.recordSound": False})))
            time.sleep(0.5)

            ipc("record", "start", "region")
            check(until(picking) and ipc("record", "state") == "choosing", "a region: the screenshot's picker asks, and nothing counts yet")
            time.sleep(0.6)
            wf("stipc/move_cursor", {"x": 300, "y": 200})
            wf("stipc/feed_button", {"combo": "BTN_LEFT", "mode": "press"})
            wf("stipc/move_cursor", {"x": 400, "y": 260})
            wf("stipc/move_cursor", {"x": 620, "y": 380})
            wf("stipc/feed_button", {"combo": "BTN_LEFT", "mode": "release"})
            check(until(lambda: ipc("record", "state").startswith("recording")), "the area dragged is recorded")
            got, note = saved()
            check(got == "320,180" and "saved" in note, f"and it is that area, though nothing moves in it ({got})")
            check(len(heard) == 2 and heard[-1] is None, f"switched off, the file has no sound track ({heard})")

            ipc("record", "start", "region")
            until(picking)
            time.sleep(0.6)
            key("KEY_ESC")
            check(until(lambda: ipc("record", "state").startswith("idle")) and said() == "" and not list(out.glob("*.mp4")), "Esc: nothing recorded, and nothing called a failure")

            ipc("record", "toggle", "region")
            until(picking)
            ipc("record", "toggle", "region")
            check(until(lambda: not picking() and ipc("record", "state").startswith("idle")), "the same key again while choosing takes the picker away")
            time.sleep(0.8)
            check(said() == "" and not list(out.glob("*.mp4")), "and nothing starts after it")

    print("the screen recorder: " + ("all good" if not fails else f"{len(fails)} failed"))
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
