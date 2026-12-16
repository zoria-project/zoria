#!/usr/bin/env python3
"""One test command for everything.

    python3 tests/run.py                unit tests only (a few seconds, no compositor)
    python3 tests/run.py --session      + the behaviour tests, each in its own private headless compositor
    python3 tests/run.py --shots        + the screenshot comparisons (Hyprland, Wayfire and labwc: tests/reference)
    python3 tests/run.py --all          all of the above
    python3 tests/run.py --list         what would run, and what is skipped on this machine, without running anything
    python3 tests/run.py --only NAME    just the stages whose name contains NAME (repeatable); looks at all of them
    python3 tests/run.py -x             stop at the first failure

A stage needs its compositor installed (and for some a render node); without it the stage is SKIPPED, not failed, and the
summary says why. Exit status is 1 if any stage failed. Nothing here touches your running session.
"""
import argparse
import shutil
import subprocess
import sys
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent
PY = sys.executable

# name, command (relative to the repo root), what it needs on PATH, seconds before it is called hung
SESSION = [
    ("native-presets", ["tests/native_presets.py"], ["Hyprland", "wayfire"], 900),
    ("native-settings", ["tests/native_settings.py"], ["Hyprland"], 300),
    ("welcome", ["tests/welcome.py"], ["Hyprland"], 300),
    ("hyprland-commands", ["tests/hyprcommands.py"], ["Hyprland"], 300),
    ("hyprland-minimize", ["tests/minimize.py"], ["Hyprland"], 300),
    ("multi-monitor", ["tests/multimonitor.py"], ["Hyprland"], 400),
    ("multi-monitor-wayfire", ["tests/wmultimonitor.py"], ["wayfire"], 300),
    ("multi-monitor-labwc", ["tests/lmultimonitor.py"], ["labwc"], 300),
    ("dock-per-workspace", ["tests/dockperworkspace.py", "hyprland"], ["Hyprland"], 300),
    ("dock-per-workspace-wayfire", ["tests/dockperworkspace.py", "wayfire"], ["wayfire"], 300),
    ("dock-per-workspace-labwc", ["tests/dockperworkspace.py", "labwc"], ["labwc"], 300),
    ("tasks-panel", ["tests/check_tasks.qml.py"], ["qs"], 60),
    ("tasks-hyprland", ["tests/tasks_switch.py", "hyprland"], ["Hyprland", "alacritty", "wtype"], 300),
    ("tasks-wayfire", ["tests/tasks_switch.py", "wayfire"], ["wayfire", "alacritty", "wtype"], 300),
    ("media-cover", ["tests/media_cover.py"], ["labwc", "grim", "ffmpeg"], 300),
    ("media-clock", ["tests/media_clock.py"], ["labwc", "busctl", "gdbus"], 300),
    ("strata-plays", ["tests/strata_plays.py"], ["labwc", "gdbus"], 300),
    ("strata-look", ["tests/strata_look.py"], ["labwc", "grim"], 300),
    ("calendar-place", ["tests/calendar_place.py"], ["wayfire", "grim"], 500),
    ("media-popup-gap", ["tests/media_popup_gap.py"], ["wayfire", "grim"], 400),
    ("hypr-overview", ["tests/hypr_overview.py"], ["Hyprland", "alacritty"], 300),
    ("nav-keys-wayfire", ["tests/nav_keys.py", "wayfire"], ["wayfire", "foot"], 300),
    ("nav-keys-hyprland", ["tests/nav_keys.py", "hyprland"], ["Hyprland", "alacritty"], 300),
    ("safe-apply", ["tests/safeapply.py"], ["Hyprland"], 300),
    ("wallpaper-terminal", ["tests/wallpaper_terminal.py"], ["Hyprland"], 300),
    ("parts", ["tests/parts.py"], ["Hyprland"], 300),
    ("retro", ["tests/retro.py"], ["Hyprland"], 600),
    ("wayfire-clicks", ["tests/clicks.py"], ["wayfire"], 300),
    ("wayfire-frames", ["tests/wdeco.py"], ["wayfire", "alacritty", "c++"], 600),
    ("wayfire-popup-glass", ["tests/popup_blur.py"], ["wayfire"], 300),
    ("scanner", ["tests/scanner.py", "hyprland"], ["Hyprland", "foot", "wtype"], 300),
    ("scanner-wayfire", ["tests/scanner.py", "wayfire"], ["wayfire", "foot"], 300),
    ("scanner-labwc", ["tests/scanner.py", "labwc"], ["labwc", "foot"], 300),
    ("dock-dodge", ["tests/dock_dodge.py"], ["wayfire", "foot", "grim"], 300),
    ("dock-dodge-hyprland", ["tests/dock_dodge.py", "hyprland"], ["Hyprland", "foot", "grim"], 300),
    ("gestures", ["tests/gestures_config.py"], ["wayfire", "Hyprland"], 400),
    ("desk-keys", ["tests/desk_keys.py"], ["wayfire", "foot", "grim"], 300),
    ("wheel-pointer", ["tests/wheel_pointer.py"], ["wayfire", "foot"], 300),
    ("sonar-panel", ["tests/sonar_panel.py"], ["Hyprland"], 400),
    ("labwc-smoke", ["tests/labwc-smoke.py"], ["labwc"], 300),
    ("greeter", ["tests/greeter.py"], ["labwc", "wtype"], 200),
    ("keyboard-settings", ["tests/keyboard_settings.py"], ["labwc", "wtype"], 300),
    ("terminal-follows", ["tests/terminal_follows.py"], ["labwc", "grim", "alacritty"], 300),
    ("notification-picture", ["tests/notification_picture.py"], ["labwc", "grim", "ffmpeg", "notify-send"], 300),
    ("kde-apps", ["tests/kde_apps.py"], ["labwc", "grim", "ffmpeg", "gwenview"], 300),
    ("media-players", ["tests/media_players.py"], ["labwc", "ffmpeg", "gdbus"], 300),
    ("kde-apps-theme", ["tests/kde_apps_theme.py"], ["labwc", "grim", "ffmpeg"], 300),
    ("avatar-crop", ["tests/avatar_crop.py"], ["labwc", "grim", "ffmpeg", "wtype"], 300),
    ("pins-keep", ["tests/pins_keep.py"], ["labwc"], 300),
    ("launcher-panels", ["tests/launcher_panels.py"], ["labwc", "wtype"], 300),
    ("app-actions", ["tests/app_actions.py"], ["labwc", "grim", "ffmpeg"], 300),
    ("apps-theme", ["tests/apps_theme.py"], ["labwc", "grim", "ffmpeg"], 400),
    ("alerts-bar", ["tests/alerts_bar.py"], ["labwc", "grim"], 300),
    ("nox-local-only", ["tests/nox_local_only.py"], ["labwc", "grim"], 300),
    ("nox-places", ["tests/nox_places.py"], ["labwc"], 300),
    ("compute-models", ["tests/compute_models.py"], ["labwc", "grim", "curl"], 300),
    ("nox-agent", ["tests/nox_agent.py"], ["labwc", "grim"], 300),
    ("nox-panel", ["tests/nox_panel.py"], ["labwc", "grim"], 300),
    ("strata-panel", ["tests/strata_panel.py"], ["labwc", "grim"], 300),
    ("strata-duties", ["tests/strata_duties.py"], ["labwc", "grim"], 300),
    ("index-remind", ["tests/index_remind_session.py"], ["labwc"], 300),
    ("zoria-session", ["tests/zoria_session.py", "labwc"], ["labwc"], 400),
    ("zoria-session-wayfire", ["tests/zoria_session.py", "wayfire"], ["wayfire"], 400),
    ("raven", ["tests/raven_session.py"], ["labwc", "grim", "openssl"], 300),
    ("quicklook", ["tests/quicklook_session.py"], ["labwc", "grim", "wtype", "pdftoppm"], 300),
    ("locket-files", ["tests/locket_files_panel.py"], ["labwc", "grim", "gpg"], 300),
    ("locket-panel", ["tests/locket_panel.py"], ["labwc", "grim", "gnome-keyring-daemon", "secret-tool", "wl-paste"], 300),
    ("portals-labwc", ["tests/portals_session.py", "labwc"], ["labwc", "grim", "gnome-keyring-daemon", "secret-tool", "pipewire", "pw-link",
                                                             "gst-launch-1.0", "/usr/lib/xdg-desktop-portal", "/usr/lib/xdg-desktop-portal-wlr",
                                                             "/usr/lib/xdg-desktop-portal-gtk", "/usr/lib/xdg-permission-store"], 300),
    ("portals-wayfire", ["tests/portals_session.py", "wayfire"], ["wayfire", "grim", "gnome-keyring-daemon", "secret-tool", "pipewire", "pw-link",
                                                                  "gst-launch-1.0", "/usr/lib/xdg-desktop-portal", "/usr/lib/xdg-desktop-portal-wlr",
                                                                  "/usr/lib/xdg-desktop-portal-gtk", "/usr/lib/xdg-permission-store"], 300),
    ("safe-mode", ["tests/safe_mode.py"], ["labwc", "grim"], 200),
    ("start-time", ["tests/start_time.py"], ["labwc"], 200),
    ("panels-config", ["tests/panels_config.py"], ["labwc", "grim"], 300),
    ("hosted-app", ["tests/hosted_app.py"], ["labwc", "grim"], 300),
    ("lock-session", ["tests/lock_session.py"], ["labwc", "grim", "wtype"], 300),
    ("runtime-warnings", ["tests/runtime_warnings.py"], ["Hyprland"], 1800),
]


def shot_presets(compositor=""):
    """The presets that have screenshot references, from the file names (<preset>-bar.png and so on): Hyprland's in
    tests/reference, Wayfire's and labwc's in tests/reference/wayfire and tests/reference/labwc."""
    return sorted({p.name[: -len("-bar.png")] for p in (HERE / "reference" / compositor).glob("*-bar.png")})


def stages(args):
    out = [("unit", [PY, "-B", "-m", "unittest", "discover", "-s", "tests", "-p", "test_*.py"], [], 600)]
    out += [
        ("nox-fs", ["sh", "tests/test_nox_fs.sh"], ["pkg-config"], 180),
        ("zoria-events", ["sh", "tests/test_zoria_events.sh"], ["pkg-config"], 180),
        ("weles-editor", ["sh", "tests/test_weles.sh"], ["clangd", "pkg-config"], 240),
        ("weles-vi", ["sh", "tests/test_weles_vi.sh"], ["pkg-config"], 120),
    ]
    everything = args.all or bool(args.only)        # --only searches every stage, not just the ones switched on
    if args.session or everything:
        out += [(n, [PY, *c], need, t) for n, c, need, t in SESSION]
    if args.shots or everything:
        out += [(f"shots:{p}", [PY, "tests/shots.py", p], ["Hyprland", "grim"], 300) for p in shot_presets()]
        for comp, need in (("wayfire", "wayfire"), ("labwc", "labwc")):
            out += [(f"shots-{comp}:{p}", [PY, "tests/shots.py", p, "--compositor", comp], [need, "grim"], 300) for p in shot_presets(comp)]
    if args.only:
        out = [s for s in out if any(o in s[0] for o in args.only)]
    return out


def missing(need):
    return [tool for tool in need if not shutil.which(tool)]


def run_stage(name, command, timeout):
    started = time.time()
    try:
        result = subprocess.run(command, cwd=ROOT, capture_output=True, text=True, timeout=timeout)
        ok, output = result.returncode == 0, result.stdout + result.stderr
    except subprocess.TimeoutExpired as error:
        tail = error.stdout or ""
        if isinstance(tail, bytes):
            tail = tail.decode(errors="replace")
        ok, output = False, f"timed out after {timeout}s\n{tail[-2000:]}"
    return ok, output, time.time() - started


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--session", action="store_true")
    parser.add_argument("--shots", action="store_true")
    parser.add_argument("--all", action="store_true")
    parser.add_argument("--list", action="store_true")
    parser.add_argument("--only", action="append", default=[])
    parser.add_argument("-x", dest="stop", action="store_true")
    args = parser.parse_args()

    plan = stages(args)
    if args.list:
        for name, command, need, _ in plan:
            lack = missing(need)
            print(f"{'SKIP' if lack else 'run '}  {name}" + (f"   (needs {', '.join(lack)})" if lack else ""))
        return 0

    results = []
    for name, command, need, timeout in plan:
        lack = missing(need)
        if lack:
            results.append((name, "SKIP", 0, f"needs {', '.join(lack)}"))
            print(f"SKIP  {name}  (needs {', '.join(lack)})", flush=True)
            continue
        print(f"....  {name}", flush=True)
        ok, output, seconds = run_stage(name, command, timeout)
        results.append((name, "PASS" if ok else "FAIL", seconds, ""))
        print(f"{'PASS' if ok else 'FAIL'}  {name}  ({seconds:.0f}s)", flush=True)
        if not ok:
            print("\n".join("      " + line for line in output.strip().splitlines()[-25:]), flush=True)
            if args.stop:
                break

    failed = [r for r in results if r[1] == "FAIL"]
    print("\n" + "-" * 60)
    for status in ("PASS", "FAIL", "SKIP"):
        names = [r[0] for r in results if r[1] == status]
        if names:
            print(f"{status} {len(names):3d}  " + ", ".join(names))
    print(f"{len(results)} stages, {len(failed)} failed, {sum(r[2] for r in results):.0f}s")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
