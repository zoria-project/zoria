# ReviSH on labwc

The login manager's existing **labwc** session starts ReviSH through `~/.config/labwc/autostart`. No Plasma or KWin process is required. The session supervises Quickshell, a polkit agent and swayidle; it uses hyprlock, PipeWire, NetworkManager and the wlroots/GTK desktop portals.

Install with `./install.sh --labwc` (it builds the workspace helper and runs `bin/revish-helper labwc install`). The installer backs up the previous labwc configuration and qt6ct preferences. Generated files live in `~/.config/labwc`; persistent native settings live in `~/.config/revish/labwc.json`. Session appearance (GTK, qt6ct, the prompts) lives in `~/.config/revish/profiles/labwc`, so nothing reaches the files KDE reads. The shell repository remains the single source for UI code.

## Integration

- Native labwc server decorations: Aero split gradients, NEXTSTEP square frames, Porcelain left-side close button, theme colours and rounded/shadowed modern frames.
- Foreign toplevel protocol for live application lists, activation, minimizing, maximizing and closing. Native ReviSH window overview.
- `ext-workspace-v1` for reading and selecting workspaces. The small client (`bin/revish-workspaces`) is built from the system protocol XML, rather than simulating keystrokes; `watch` keeps it connected and reports every change at once. The session rebuilds it whenever its source is newer.
- The dock's "only this workspace's windows": labwc tells no client which workspace a window is on, but it only ever activates a window on the workspace in front, so the shell learns each window's workspace from that (`services/LabwcWindows.qml`): a new window, a window being activated, and the active window when the workspace changes under it (Send to desktop follows the window). A window not seen active since the shell started is listed everywhere.
- Background-layer wallpaper; NEXTSTEP dock on the bottom layer, below applications and above wallpaper.
- Output management through wlr-randr, with an independent 20-second rollback watchdog. Confirmed arrangements are restored on login when the monitor list matches.
- Quickshell notifications and clipboard, grim/slurp screenshots, wf-recorder, gammastep, logind power actions and swayidle/hyprlock.
- User shortcuts are generated as native labwc bindings. Super+Space opens the launcher; Super+Return opens Alacritty; Super+1…9 changes workspace; Super+Shift+1…9 moves a window.
- Qt applications launched within the session use its private qt6ct palette and icon settings. KDE session colour exports are disabled on labwc; the private config path and Qt theme are not published to the user-wide D-Bus activation environment.
- Preset selection and preset undo persist settings, then reload the complete Quickshell configuration.

## Migration and rollback

`bin/revish-helper kde-cleanup` prints the exact cleanup plan. `--apply` archives identified ReviSH/GITS autostarts, KWin scripts and decorations, generated KDE colour schemes and the marked Plasma lock-screen override. It removes project shortcut keys while preserving unrelated configuration. It restores the default Plasma panel and BreezeDark when original backups are unavailable. The manifest records this distinction; these defaults are not presented as an exact recovery of the old desktop.

Each cleanup backup is under `~/.config/revish/migration-backups/<timestamp>`, with original relative paths and `manifest.json`. The marker `~/.config/revish/labwc-migrated` prevents accidental launches under KDE from recreating the integrations. For a deliberate rollback, restore the archived files and remove this marker; the transitional KWin code is still in the repository.

## Verification and limits

`python3 tests/labwc-smoke.py` runs a real headless labwc with private config, state, display and D-Bus. It exercises workspace switching, whole-shell preset reloads, native window actions, NEXTSTEP stacking (pixel assertions), and output apply/confirm. Screenshots are saved under `.work/labwc-verification`. Python regression tests cover palette contrast, package validation and migration boundaries.

The headless test does not validate the physical GPU, PAM password entry, audio routing or real monitor hotplug. These need a login into labwc. The standard foreign-toplevel protocol does not expose each window's workspace or geometry: the window list panel spans workspaces, the dock learns workspaces as described above, and dodge mode hides for any focused application on that output. The layout indicator follows changes made through ReviSH; external XKB group toggles are not reported by labwc over a global client protocol. KWin-only settings are not claimed as available native labwc features.
