# Contributing to ZORIA

Bugs and ideas go to [the issues](https://github.com/zoria-project/zoria/issues). `Meta+Shift+B` on the desktop (or
`bug what happened` in the launcher) saves the screen, the logs, the versions and the settings to
`~/zoria-bugs/<date-time>/`: attach what you are happy to share. Nothing is sent anywhere by itself.

## Tests

`python3 tests/run.py` runs the suite; `--all` adds the screenshot comparisons. Every desktop test runs in a private
headless compositor session with its own home, state and sockets: nothing opens on your desktop and nothing of yours
is read. The reference pictures live in `tests/reference`; `tests/shots.py --tag NAME` saves new ones to `.work/shots`
without comparing.

Python is for tests only: everything ZORIA runs is QML, C++ or shell.

## Sync a development checkout

Run these in the source checkout. The script looks for one running ZORIA shell on the current
Wayland display using `qs list --all`. To select a checkout explicitly, append its directory.
Both checkouts must have the same base commit. Conflicting edits stop the transfer before copying.

```sh
sh scripts/sync-live.sh --list      # preview the files
sh scripts/sync-live.sh --repair-qml ~/Documents/zoria  # restore silent types without IPC
sh scripts/sync-live.sh --fs-only   # build and copy zoriafs, the QML bridge and fish integration
sh scripts/sync-live.sh             # copy, apply and verify a Wayfire or Hyprland session
sh scripts/sync-live.sh --sddm      # also activate the login theme after a verified reload
```

Use `--check` for a summary or `--plain` for logs. Add `--preset-fonts` to replace custom font
families and sizes with the active ATTACHE or WONDERLAND family's defaults. Changes to the
session supervisor take effect at the next login.
