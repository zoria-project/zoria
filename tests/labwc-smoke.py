#!/usr/bin/env python3
"""Start a real isolated headless labwc and ReviSH, exercise protocols and reloads."""
from pathlib import Path
import contextlib, json, os, subprocess, tempfile, time, sys, shutil
ROOT=Path(__file__).resolve().parents[1]
if "--inside" in sys.argv:
    work=Path(os.environ["REVISH_TEST_DIR"])
    env=dict(os.environ,QT_QPA_PLATFORM="wayland",QT_QUICK_BACKEND="software")
    result=subprocess.run([str(ROOT/"bin/revish-workspaces"),"state"],capture_output=True,text=True,check=True)
    assert "COUNT 4" in result.stdout,result.stdout
    subprocess.run([str(ROOT/"bin/revish-workspaces"),"switch","2"],check=True)
    result=subprocess.run([str(ROOT/"bin/revish-workspaces"),"state"],capture_output=True,text=True,check=True)
    assert "CUR 2" in result.stdout,result.stdout
    with (work/"shell.log").open("w") as log:
        shell=subprocess.Popen(["qs","-p",str(ROOT)],env=env,stdout=log,stderr=subprocess.STDOUT)
        def ipc(*args):
            # Applying a preset reloads the whole shell, which on the software renderer takes a while for the heavy ones.
            # A call that outlasts its time (a busy machine, the shell still loading) counts as not answered: the loops retry.
            try:
                return subprocess.run(["qs","-p",str(ROOT),"ipc","call",*args],env=env,capture_output=True,text=True,timeout=60 if args[:2]==("action","preset") else 10)
            except subprocess.TimeoutExpired:
                return subprocess.CompletedProcess(args,124,"","timed out")
        def run0(*args,**kw):
            # labwc's -S spawn hands this driver process a closed stdin; wl-clipboard
            # aborts on a genuinely-closed fd 0/1/2 as a safety check, so every child
            # we spawn here gets an explicit (open, discarded) stdio instead.
            kw.setdefault("stdin",subprocess.DEVNULL)
            kw.setdefault("env",env)
            kw.setdefault("check",True)
            return subprocess.run(args,**kw)
        try:
            # the shell may take a while to load on the software renderer of a busy machine: a call that finds it still
            # loading waits; up to a minute in all
            for attempt in range(60):
                time.sleep(.25)
                if shell.poll() is not None: raise RuntimeError((work/"shell.log").read_text())
                r=ipc("action","inspect")
                if r.returncode==0 and r.stdout.strip().startswith("{"): break
            else: raise RuntimeError((work/"shell.log").read_text())
            state=json.loads(r.stdout); assert state["backend"]=="labwc",state
            print("STATE",r.stdout,flush=True)
            for preset, expected in (("SKY GLASS","aero-orb"),("SLAB WORKSPACE","nextstep")):
                r=ipc("action","preset",preset); assert r.returncode==0 and r.stdout.strip()=="true",(r.stdout,r.stderr)
                time.sleep(1.6)
                for attempt in range(100):
                    r=ipc("action","inspect")
                    try: state=json.loads(r.stdout)
                    except json.JSONDecodeError: state={}
                    if state.get("terminal")==expected: break
                    time.sleep(.25)
                else: raise RuntimeError("Preset failed: " + preset + " " + r.stdout + "\n" + (work/"shell.log").read_text())
                print("RELOAD",preset,state["terminal"],flush=True)
                if preset == "SKY GLASS":
                    assert ipc("panel", "open", "cfg").returncode == 0
                    time.sleep(.8)
                    assert json.loads(ipc("panel", "state", "cfg").stdout)["open"]
                    screenshot = work / "aero-control-panel.png"
                    subprocess.run(["grim", str(screenshot)], env=env, check=True)
                    proof = ROOT / ".work/labwc-verification"
                    proof.mkdir(parents=True, exist_ok=True)
                    shutil.copy2(screenshot, proof / screenshot.name)
                    run0("wtype", "-M", "ctrl", "-k", "4", "-m", "ctrl")
                    time.sleep(.3)
                    run0("wtype", "-M", "alt", "-k", "Left", "-m", "alt")
                    time.sleep(.3)
                    subprocess.run(["grim", str(proof / "aero-navigation-back.png")], env=env, check=True)
                    run0("wtype", "-M", "alt", "-k", "Right", "-m", "alt")
                    time.sleep(.3)
                    subprocess.run(["grim", str(proof / "aero-navigation-forward.png")], env=env, check=True)
                    assert ipc("panel", "minimize", "cfg").returncode == 0
                    time.sleep(.4)
                    assert json.loads(ipc("panel", "state", "cfg").stdout)["minimized"]
                    minimized_state = json.loads(ipc("panel", "state", "cfg").stdout)
                    # labwc hides the panels from the foreign-toplevel list on purpose (skipTaskbar in revish-helper labwc), so the shell
                    # cannot read the native state there (None); where it can be read it must agree.
                    assert minimized_state["nativeMinimized"] in (True, None), minimized_state
                    assert ipc("panel", "open", "cfg").returncode == 0
                    time.sleep(.4)
                    assert not json.loads(ipc("panel", "state", "cfg").stdout)["minimized"]
                    assert json.loads(ipc("panel", "state", "cfg").stdout)["nativeMinimized"] in (False, None)
                    ipc("panel", "close", "cfg")
                    print("SKY GLASS panel open/minimize/restore/close passed", flush=True)
                if preset == "SLAB WORKSPACE":
                    client=subprocess.Popen([sys.executable,"-c", "from PySide6.QtWidgets import QApplication,QWidget; app=QApplication([]); app.setDesktopFileName('revish-probe'); w=QWidget(); w.setWindowTitle('ReviSH probe'); w.setStyleSheet('background:#cc2222'); w.resize(700,500); w.show(); app.exec()"], env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
                    try:
                        for _ in range(60):
                            time.sleep(.2)
                            r=ipc("action","window","maximize","revish-probe")
                            if r.stdout.strip()=="true": break
                        else: raise RuntimeError("Native toplevel missing")
                        time.sleep(.6)
                        screenshot=work/"nextstep-maximized.png"
                        subprocess.run(["grim",str(screenshot)],env=env,check=True)
                        from PySide6.QtGui import QImage
                        im=QImage(str(screenshot))
                        for y in (100,150,200,250):
                            assert im.pixelColor(im.width()-35,y).name()=="#cc2222", ("Dock covers app",y,im.pixelColor(im.width()-35,y).name())
                        proof=ROOT/".work/labwc-verification"; proof.mkdir(parents=True,exist_ok=True)
                        shutil.copy2(screenshot,proof/screenshot.name)
                        assert ipc("action","window","minimize","revish-probe").stdout.strip()=="true"
                        time.sleep(.4)
                        desktop=work/"nextstep-desktop.png"
                        subprocess.run(["grim",str(desktop)],env=env,check=True)
                        shutil.copy2(desktop,proof/desktop.name)
                        assert ipc("action","window","activate","revish-probe").stdout.strip()=="true"
                        assert ipc("action","window","close","revish-probe").stdout.strip()=="true"
                        client.wait(timeout=5)
                        print("NATIVE window activate/minimize/maximize/close and NEXTSTEP below applications",flush=True)
                    finally:
                        if client.poll() is None: client.terminate();client.wait(timeout=5)

            result=subprocess.run([str(ROOT/"bin/revish-helper"),"displays","read"],env=env,capture_output=True,text=True)
            assert result.returncode==0,result.stderr
            print("DISPLAYS",result.stdout,flush=True)
            outputs=json.loads(result.stdout)["outputs"]
            draft=[dict(name=o["name"],enabled=o["enabled"],mode=o["currentModeId"],scale=o["scale"],x=o["pos"]["x"],y=o["pos"]["y"],rotation="none") for o in outputs]
            applied=subprocess.run([str(ROOT/"bin/revish-helper"),"displays","apply",json.dumps(draft)],env=env,capture_output=True,text=True)
            assert applied.returncode==0,applied.stderr
            token=json.loads(applied.stdout)["pending"]["token"]
            confirmed=subprocess.run([str(ROOT/"bin/revish-helper"),"displays","confirm",token],env=env,capture_output=True,text=True)
            assert confirmed.returncode==0,confirmed.stderr
            print("OUTPUT transaction apply/confirm passed",flush=True)

            # output auto-rollback watchdog: apply without confirming, then wait for the
            # detached 20s "watch" subprocess (revish-helper displays) to revert on
            # its own. Previously only the confirm path was exercised.
            pending_path=Path(os.environ["XDG_STATE_HOME"])/"revish"/"display-pending.json"
            draft2=[dict(d,scale=2.0) for d in draft]
            applied2=subprocess.run([str(ROOT/"bin/revish-helper"),"displays","apply",json.dumps(draft2)],env=env,capture_output=True,text=True)
            assert applied2.returncode==0,applied2.stderr
            for _ in range(30):
                time.sleep(1)
                if not pending_path.exists(): break
            else: raise RuntimeError("Auto-rollback watchdog did not fire within 30s")
            reverted=json.loads(subprocess.run([str(ROOT/"bin/revish-helper"),"displays","read"],env=env,capture_output=True,text=True,check=True).stdout)["outputs"]
            assert reverted[0]["scale"]==outputs[0]["scale"],reverted
            print("OUTPUT auto-rollback watchdog reverted an unconfirmed change after ~20s",flush=True)

            # clipboard round-trip (wl-copy/wl-paste), no hardware involved. wl-copy forks
            # and returns before its background copy of itself is ready to serve the
            # selection, so give it a moment before pasting.
            run0("wl-copy","revish-smoke-clip",stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL)
            time.sleep(.5)
            pasted=run0("wl-paste","-n",capture_output=True,text=True).stdout
            assert pasted=="revish-smoke-clip",pasted
            print("CLIPBOARD roundtrip ok",flush=True)

            # notification server: a real D-Bus notification, tracked in history.
            run0("notify-send","ReviSH smoke","hello",stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL)
            for _ in range(40):
                time.sleep(.25)
                r=ipc("action","inspect")
                try: state=json.loads(r.stdout)
                except json.JSONDecodeError: state={}
                if state.get("notifs",0)>=1: break
            else: raise RuntimeError("Notification not tracked: "+r.stdout)
            print("NOTIFICATION tracked",flush=True)

            # Real shortcuts: inject actual key events (virtual-keyboard protocol) instead
            # of calling the IPC action directly, so this exercises the labwc-generated
            # keybind (revish-helper labwc) the same way a physical keypress would.
            run0("wtype","-M","logo","-k","space","-m","logo")
            for _ in range(40):
                time.sleep(.25)
                r=ipc("action","inspect")
                try: state=json.loads(r.stdout)
                except json.JSONDecodeError: state={}
                if state.get("launcherOpen"): break
            else: raise RuntimeError("W-space did not open the launcher: "+r.stdout)
            print("SHORTCUT W-space opened the launcher (real key injection)",flush=True)
            run0("wtype","-M","logo","-k","space","-m","logo")
            for _ in range(40):
                time.sleep(.25)
                r=ipc("action","inspect")
                try: state=json.loads(r.stdout)
                except json.JSONDecodeError: state={}
                if not state.get("launcherOpen"): break
            else: raise RuntimeError("W-space did not close the launcher: "+r.stdout)

            # W-Return spawns Alacritty as a native labwc action, bypassing Quickshell.
            before=json.loads(ipc("action","inspect").stdout)["windows"]
            run0("wtype","-M","logo","-k","Return","-m","logo")
            for _ in range(80):
                time.sleep(.25)
                r=ipc("action","inspect")
                try: state=json.loads(r.stdout)
                except json.JSONDecodeError: state={}
                if state.get("windows",0)>before: break
            else: raise RuntimeError("W-Return did not spawn a terminal window: "+r.stdout)
            print("SHORTCUT W-Return spawned a terminal (real key injection)",flush=True)
            closed=ipc("action","window","close","Alacritty")
            if closed.stdout.strip()!="true":
                print("WARN: could not close the spawned terminal by appId 'Alacritty':",closed.stdout,closed.stderr,flush=True)

            # Windows.activate() workspace hunt: the foreign-toplevel protocol never says
            # which workspace a toplevel is on (integrations/labwc/README.md), so a window
            # opened on workspace 1, activated while parked on workspace 3, must make the
            # shell itself step through workspaces until it lands back on 1.
            subprocess.run([str(ROOT/"bin/revish-workspaces"),"switch","1"],env=env,check=True)
            time.sleep(.3)
            wsclient=subprocess.Popen([sys.executable,"-c", "from PySide6.QtWidgets import QApplication,QWidget; app=QApplication([]); app.setDesktopFileName('revish-ws-probe'); w=QWidget(); w.resize(300,200); w.show(); app.exec()"], env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            try:
                for _ in range(60):
                    time.sleep(.2)
                    if ipc("action","window","maximize","revish-ws-probe").stdout.strip()=="true": break
                else: raise RuntimeError("Workspace-hunt probe window never mapped")
                assert ipc("action","window","minimize","revish-ws-probe").stdout.strip()=="true"
                subprocess.run([str(ROOT/"bin/revish-workspaces"),"switch","3"],env=env,check=True)
                for _ in range(20):
                    time.sleep(.25)
                    r=ipc("action","inspect")
                    try: state=json.loads(r.stdout)
                    except json.JSONDecodeError: state={}
                    if state.get("workspace")==3: break
                else: raise RuntimeError("Never actually landed on workspace 3: "+r.stdout)
                assert ipc("action","window","activate","revish-ws-probe").stdout.strip()=="true"
                for _ in range(40):
                    time.sleep(.25)
                    r=ipc("action","inspect")
                    try: state=json.loads(r.stdout)
                    except json.JSONDecodeError: state={}
                    if state.get("workspace")==1: break
                else: raise RuntimeError("activate() on a window parked on workspace 1 never brought workspace 1 into view (still on "+str(state.get('workspace'))+"): "+r.stdout)
                print("WORKSPACE-HUNT activate() on another workspace switched back to it",flush=True)
                assert ipc("action","window","close","revish-ws-probe").stdout.strip()=="true"
                wsclient.wait(timeout=5)
            finally:
                if wsclient.poll() is None: wsclient.terminate();wsclient.wait(timeout=5)

            output=(work/"shell.log").read_text()
            bad=[l for l in output.splitlines() if any(s in l for s in ("Failed to load configuration","ReferenceError","TypeError","Cannot assign to non-existent","Binding loop"))]
            assert not bad,"\n".join(bad)
            (work/"passed").write_text("PASS")
        except BaseException:
            import traceback
            (work/"failed").write_text(traceback.format_exc())
            raise
        finally:
            shell.terminate()
            try: shell.wait(timeout=5)
            except subprocess.TimeoutExpired: shell.kill();shell.wait()
            # A failed assertion must not leave labwc running: the outer command would wait out its whole timeout.
            subprocess.run(["labwc","--exit"],env=env,capture_output=True)
    sys.exit(0)
with tempfile.TemporaryDirectory(prefix="revish-labwc-test-") as tmp:
    work=Path(tmp); (work/"runtime").mkdir(mode=0o700)
    env=dict(os.environ, REVISH_BASE_CONFIG_HOME=str(work/"config"), REVISH_BASE_STATE_HOME=str(work/"state"), LABWC_PID="", XDG_CONFIG_HOME=str(work/"config"),XDG_STATE_HOME=str(work/"state"),XDG_DATA_HOME=str(work/"data"),XDG_CACHE_HOME=str(work/"cache"),XDG_RUNTIME_DIR=str(work/"runtime"),REVISH_TEST_DIR=tmp,REVISH_TEST="1",REVISH_NOTES_DIR=str(work/"notes"),REVISH_GRINDER_DIR=str(work/"grinder"),
             REVISH_COMPOSITOR="labwc",REVISH_LABWC_CONFIG=str(work/"config/labwc"),XDG_CURRENT_DESKTOP="labwc",QT_QPA_PLATFORMTHEME="qt6ct",WLR_BACKENDS="headless",WLR_HEADLESS_OUTPUTS="1",WLR_RENDERER="pixman",LIBGL_ALWAYS_SOFTWARE="1")
    # Use a system-installed theme: private XDG_DATA_HOME intentionally excludes
    # the user's locally installed YAMIS theme.
    subprocess.run([str(ROOT/"bin/revish-helper"),"labwc","set","iconTheme","breeze"],env=env,check=True)
    (work/"config/xdg-desktop-portal").mkdir(parents=True)
    (work/"config/xdg-desktop-portal/labwc-portals.conf").write_text("[preferred]\ndefault=gtk\n")
    (work/"config/labwc/autostart").write_text("#!/bin/sh\n")
    import shlex
    # The compositor's helpers (portals, dbus monitors) keep the output pipes open after the test is done, so waiting for
    # the pipes to close waits out the whole timeout. Wait for the verdict the inside half leaves instead, then stop the lot.
    import signal
    out=(work/"stdout.txt").open("w"); err=(work/"stderr.txt").open("w")
    proc=subprocess.Popen(["dbus-run-session","--","labwc","-C",str(work/"config/labwc"),"-S",shlex.join([sys.executable,str(Path(__file__).resolve()),"--inside"])],env=env,text=True,stdout=out,stderr=err,start_new_session=True)
    deadline=time.time()+240
    while time.time()<deadline and proc.poll() is None and not (work/"passed").exists() and not (work/"failed").exists(): time.sleep(.5)
    timed_out = proc.poll() is None and not (work/"passed").exists() and not (work/"failed").exists()
    time.sleep(.5)
    with contextlib.suppress(ProcessLookupError): os.killpg(proc.pid, signal.SIGTERM)
    with contextlib.suppress(subprocess.TimeoutExpired): proc.wait(timeout=10)
    with contextlib.suppress(ProcessLookupError): os.killpg(proc.pid, signal.SIGKILL)
    out.close(); err.close()
    result=type("R",(),{"stdout":(work/"stdout.txt").read_text(errors="replace"),"stderr":(work/"stderr.txt").read_text(errors="replace")})
    if (work/"failed").exists(): result.stderr=(work/"failed").read_text()+"\n"+result.stderr
    if timed_out: print("TIMED OUT after 240s with no verdict")
    print("\n".join(l for l in result.stdout.splitlines() if l.startswith(("SKY GLASS", "CUR", "COUNT", "STATE", "RELOAD", "DISPLAYS", "NATIVE", "OUTPUT", "CLIPBOARD", "NOTIFICATION", "SHORTCUT", "WORKSPACE-HUNT", "WARN"))))
    if not (work/"passed").exists():
        lines=result.stderr.splitlines()
        start=next((i for i,l in enumerate(lines) if "Traceback" in l),max(0,len(lines)-30))
        if (work/"shell.log").exists(): print((work/"shell.log").read_text()[-6000:])     # the verdict goes last: it is what gets read
        print((work/"failed").read_text() if (work/"failed").exists() else "\n".join(lines[start:start+30]))
        sys.exit(1)
    print("PASS real labwc workspaces, shell startup, preset reloads and output discovery")
