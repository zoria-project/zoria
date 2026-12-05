# Reference screenshots

Written by `python3 tests/shots.py PRESET [--compositor hyprland|wayfire|labwc] --update` from a private headless
compositor (1280×720, scale 1; no session of yours is touched). `python3 tests/shots.py PRESET` compares fresh shots with
these (mean absolute difference, limit 6); `python3 tests/run.py --shots` runs every comparison there is.

- `*.png` here: Hyprland, on the private stack (`tests/privatewl.py`): a headless Wayfire host with Hyprland nested in it
  and a virtual output, the pointer parked in the bottom-right corner.
- `wayfire/`: a headless Wayfire of its own (`tests/wsession.py`, GLES on the render node).
- `labwc/`: a headless labwc of its own (`tests/lsession.py`, pixman: no blur, as on a machine without GL).

Views: bar (the whole screen with the shell idle), launcher, CONTROL.

The shell sees the 18 applications in `tests/fixtures/xdg` and none of the machine's own (`shots.fixed_apps`), so the
launcher, the dock's pins and the favourites look the same on every machine; their icons are plain shapes. The clock
is real (UTC), which is why no reference matches to the pixel.

Recorded again on 2026-11-12 for Hyprland 0.57 (which reads only Lua configs) and the fixed applications, and for the first
time for Wayfire and labwc. Refresh them (`--update`) after an intended visual change and look at the difference first.
