#!/bin/sh
# as-tester.sh — a new user on a machine with only the revish package: setup, the first start of a labwc session from its
# own autostart (headless, software rendering), the welcome, then the packaged greeter against tests/mock_greetd.py.
set -u
out=/out
shot() { grim "$out/$1.png" 2>>"$out/grim.txt"; }
# labwc carries cap_sys_nice, which a rootless container may not grant on exec: a plain copy of it runs
mkdir -p ~/bin && cp /usr/bin/labwc ~/bin/labwc && export PATH="$HOME/bin:$PATH"
revish-setup --deps-json > "$out/deps.json"
revish-setup --check > "$out/check.txt" 2>&1; echo "check exit $?" >> "$out/check.txt"
revish-setup --labwc > "$out/setup.txt" 2>&1; echo "setup exit $?" >> "$out/setup.txt"
cp ~/.config/labwc/autostart "$out/autostart.txt" 2>/dev/null
ls -la ~/.local/share/icons > "$out/icons.txt" 2>&1
python3 -c "from pathlib import Path; p = Path('/usr/share/revish/assets/cursors'); print(p, p.is_dir(), list(p.glob('*/'))[:3])" >> "$out/icons.txt" 2>&1

export XDG_RUNTIME_DIR="/tmp/run-$(id -u)"
mkdir -p -m 700 "$XDG_RUNTIME_DIR"
export WLR_BACKENDS=headless WLR_RENDERER=pixman WLR_HEADLESS_OUTPUTS=1 WLR_LIBINPUT_NO_DEVICES=1 XKB_DEFAULT_LAYOUT=us
dbus-run-session -- labwc > "$out/labwc.log" 2>&1 &
labwc_job=$!
for i in $(seq 1 50); do ls "$XDG_RUNTIME_DIR"/wayland-? >/dev/null 2>&1 && break; sleep 0.3; done
export WAYLAND_DISPLAY=$(basename "$(ls "$XDG_RUNTIME_DIR"/wayland-? | head -n 1)")
wlr-randr --output HEADLESS-1 --custom-mode 1280x720 2>>"$out/grim.txt"
# the first start: the shell from labwc's autostart, and the welcome by itself
for i in $(seq 1 60); do revish ipc call welcome done >/dev/null 2>&1 && break; sleep 1; done
sleep 6
shot session-1
revish ipc call welcome step 1; sleep 2; shot session-2
revish ipc call welcome step 3; sleep 2; shot session-3
revish ipc call welcome finish; sleep 2; shot session-4
echo "welcome done: $(revish ipc call welcome done 2>&1)" > "$out/welcome.txt"
revish log > "$out/shell.log" 2>&1
for f in "$XDG_RUNTIME_DIR"/quickshell/by-id/*/log.qslog; do qs log -p "$f" >> "$out/qs-all.log" 2>&1; done
cp -r ~/.local/state/revish "$out/state" 2>/dev/null
kill "$labwc_job" 2>/dev/null; pkill -x labwc; pkill -x qs; pkill -x "Qs (ReviSH)"; sleep 2; rm -f "$XDG_RUNTIME_DIR"/wayland-*

# the packaged greeter, as greetd would start it, talking to the mock instead of greetd
python3 /tests/mock_greetd.py "$XDG_RUNTIME_DIR/greetd.sock" "$out/greetd-requests.log" &
mock=$!
sleep 1
GREETD_SOCK="$XDG_RUNTIME_DIR/greetd.sock" REVISH_GREETER_DRY=1 XDG_STATE_HOME="$HOME/greeter-state" revish-greeter > "$out/greeter.log" 2>&1 &
greeter=$!
for i in $(seq 1 50); do ls "$XDG_RUNTIME_DIR"/wayland-? >/dev/null 2>&1 && break; sleep 0.3; done
export WAYLAND_DISPLAY=$(basename "$(ls -t "$XDG_RUNTIME_DIR"/wayland-? | head -n 1)")
wlr-randr --output HEADLESS-1 --custom-mode 1280x720 2>>"$out/grim.txt"
sleep 5
wtype -k End; sleep 0.5
shot greeter-1
# the mock knows "tester" with "test-pass" only
wtype test-pass -k Return; sleep 4
echo "greeter running after login: $(kill -0 $greeter 2>/dev/null && echo yes || echo no)" > "$out/greeter.txt"
kill "$mock" "$greeter" 2>/dev/null
exit 0
