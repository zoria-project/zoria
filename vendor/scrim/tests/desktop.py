"""SCRIM on a desktop: a headless Wayfire of its own (nothing joins the running one). Run by hand: python3 tests/desktop.py
[OUT_FOLDER]. Says for each scene what a second of it costs, and checks that it moves, rests, follows and keeps the last one."""
import json
import os
import re
import select
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SCENES = sorted((ROOT / "scenes").iterdir())


def quiet_card():
    """the card without its own fans: AMD's or Intel's part of the processor"""
    for d in sorted(Path("/sys/class/drm").glob("renderD*")):
        if (d / "device/driver").resolve().name in ("amdgpu", "i915", "xe"):
            return f"/dev/dri/{d.name}"
    return ""


def main():
    out = Path(sys.argv[1]) if len(sys.argv) > 1 else None
    work = Path(tempfile.mkdtemp(prefix="scrim-desk-"))
    run = work / "run"
    run.mkdir(mode=0o700)
    env = {"PATH": "/usr/bin:/bin", "HOME": str(work), "LANG": "C.UTF-8", "XDG_RUNTIME_DIR": str(run), "DBUS_SESSION_BUS_ADDRESS": "unix:path=/nonexistent", "SCRIM_SCENES": str(ROOT / "scenes")}
    (work / "w.ini").write_text("[core]\nplugins = \nxwayland = false\nbackground_color = 0 0 0 1\n[output:HEADLESS-1]\nmode = 1920x1080@60000\n")
    procs = []
    bad = 0

    def ok(what, is_):
        nonlocal bad
        bad += not is_
        print(("ok   " if is_ else "BAD  ") + what, flush=True)
    try:
        log = open(work / "w.log", "w")
        procs.append(subprocess.Popen(["wayfire", "-c", str(work / "w.ini")], env={**env, "WLR_BACKENDS": "headless", "WLR_LIBINPUT_NO_DEVICES": "1", "WLR_RENDERER": "gles2", "WLR_RENDER_DRM_DEVICE": quiet_card()}, stdout=log, stderr=subprocess.STDOUT))
        name = ""
        for _ in range(60):
            m = re.search(r"Using socket name (\S+)", (work / "w.log").read_text(errors="replace"))
            if m:
                name = m.group(1)
                break
            time.sleep(0.2)
        assert name, (work / "w.log").read_text()[-2000:]
        env.update(WAYLAND_DISPLAY=name, QT_QPA_PLATFORM="wayland")

        def look(tag):
            f = work / f"{tag}.png"
            subprocess.run(["grim", str(f)], env=env, check=True, timeout=20)
            if out:
                shutil.copy(f, out / f.name)
            return f.read_bytes()
        p = subprocess.Popen([ROOT / "bin/scrim", "--draw", "--pipe"], env=env, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=open(work / "err", "w"), text=True, bufsize=1)
        procs.append(p)

        def tell(**o):
            p.stdin.write(json.dumps(o) + "\n"), p.stdin.flush()

        def hear():
            return json.loads(p.stdout.readline()) if select.select([p.stdout], [], [], 10)[0] else {}

        def cpu():
            f = Path(f"/proc/{p.pid}/stat").read_text().rsplit(")", 1)[1].split()
            return (int(f[11]) + int(f[12])) / os.sysconf("SC_CLK_TCK")

        def gpu():
            ns, seen = 0, set()
            for f in Path(f"/proc/{p.pid}/fdinfo").iterdir():
                t = f.read_text(errors="replace")
                c, e = re.search(r"drm-client-id:\s*(\d+)", t), re.search(r"drm-engine-gfx:\s*(\d+)", t)
                if c and e and c[1] not in seen:
                    seen.add(c[1])
                    ns += int(e[1])
            return ns / 1e9
        for s in SCENES:
            tell(show=str(s))
            ok(f"{s.name}: up", hear() == {"up": str(s)})
            time.sleep(0.5)
            c, g, t, a = cpu(), gpu(), time.time(), look(s.name)
            time.sleep(4)
            ok(f"{s.name}: moves", look(s.name + "-b") != a)
            d = time.time() - t
            rss = int(re.search(r"VmRSS:\s*(\d+)", Path(f"/proc/{p.pid}/status").read_text())[1]) // 1024
            print(f"     {(cpu() - c) / d * 100:.1f}% of one core, {(gpu() - g) / d * 100:.1f}% of the card, {rss} MB")
        tell(rest=True)
        time.sleep(0.5)
        c, a = cpu(), look("rest")
        time.sleep(3)
        ok("at rest: the same picture", look("rest-b") == a)
        ok("at rest: no work at all", cpu() - c < 0.03)
        tell(show="/etc/hostname")
        ok("not a picture: said so", "trouble" in hear())
        broken = work / "broken"
        broken.mkdir()
        (broken / "scene.json").write_text(json.dumps({"name": "x", "size": [64, 36], "shader": "s.frag", "still": "still.png"})), (broken / "s.frag").write_text("nonsense")
        tell(show=str(broken))
        ok("a broken scene: said so", "trouble" in hear())
        time.sleep(0.3)
        ok("and the one before stays", look("after") == a)
        tell(rest=False)
        tell(show=str(SCENES[0] / "still.png"))
        ok("a plain picture: up", hear().get("up", "").endswith("still.png"))
        time.sleep(0.5)
        c = cpu()
        time.sleep(2)
        ok("a plain picture: drawn once", cpu() - c < 0.03)
        p.stdin.close()
        ok("goes when its shell is gone", p.wait(5) == 0)
        # by itself: one draws, whatever is put up later is followed
        subprocess.run([ROOT / "bin/scrim", "--put", str(SCENES[1])], env=env, check=True)
        time.sleep(1.5)
        a = look("alone")
        subprocess.run([ROOT / "bin/scrim", "--put", str(SCENES[2])], env=env, check=True)
        time.sleep(1.5)
        ok("on its own it follows what is put up", look("alone-b") != a and len(a) > 50000)
        mine = 0
        for q in Path("/proc").glob("[0-9]*"):
            try:
                mine += str(run).encode() in (q / "environ").read_bytes() and b"--draw" in (q / "cmdline").read_bytes()
            except OSError:                                            # somebody else's, or gone meanwhile
                pass
        ok("and there is one of it", mine == 1)
    finally:
        for q in reversed(procs):
            if q.poll() is None:
                q.terminate()
        for q in procs:
            q.wait(10)
        print((work / "err").read_text() if (work / "err").exists() else "")
        shutil.rmtree(work, ignore_errors=True)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
