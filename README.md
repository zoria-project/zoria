# ZORIA

<img src="assets/app-icons/zoria.svg" width="96" alt="ZORIA: a hare leaning on a pocket watch">

*Zorya: the dawn, in Slavic myth. Called ZAIAC (zając, the hare) until 2026-12-16 and ReviSH before that. Since
2026-12-18 the programs, folders, variables and the package carry the name too (`zoria-*`, `ZORIA_*`, `~/.config/zoria`).
The earlier names still work: `scripts/rename-to-zoria.sh` (run by the session start and by `zoria-setup`) moves the
folders and leaves links with the old names, a session started before reads `REVISH_*` and `ZAIAC_*`, and the `zaiac`
command, `$XDG_RUNTIME_DIR/zaiac` (a link to the mount), `ZAIAC_FS` and the TUI entries and settings saved under it
are still understood.*

A desktop shell for Hyprland and Wayfire, built on Quickshell. Ten families of presets (modern, gothic,
light, glass, retro, retrofuture, neon, workstation, surreal, and one for a kind of laptop; twenty-eight looks with their variants), each a whole desktop: bar, dock, launcher, window
frames, colours, cursor, lock screen and login screen. Switch the whole look, or mix parts of several.

![A tour of the desktop: the start menu, the desktops as a grid, a notification, a countdown, the menu for everything, CONTROL, the shortcut sheet and the session screen](docs/showcase/tour.gif)

<details>
<summary>More: the presets, the launcher, the window scanner, Weles</summary>

Twelve of the presets, one after another:

![Twelve presets dissolving into one another](docs/showcase/presets.gif)

The launcher and CONTROL in STANDARD, PORCELAIN and DAWNWATCH:

![The launcher and CONTROL in three presets](docs/showcase/launcher.gif)

The window scanner in GHOST:

![The window scanner marking the open windows](docs/showcase/scanner.gif)

Weles, the code editor, and the wheel menu on its window:

![Weles: a short C file typed out, then the wheel menu of window actions](docs/showcase/weles.gif)

</details>

The recordings are made by `tests/showcase.py` in a private session, with a made-up user.

Not released yet.

## Install (Arch Linux)

As a package:

```sh
packaging/arch/build.sh
sudo pacman -U packaging/arch/zoria-*.pkg.tar.zst
zoria-setup              # as your user: cursors, your first preset, the ZORIA part of your own compositor config
```

From a checkout:

```sh
git clone <this repository> ~/.config/quickshell/zoria
~/.config/quickshell/zoria/install.sh     # asks what you want, shows the plan, then sets up your user
~/.config/quickshell/zoria/install.sh --plan   # the same questions and the plan, nothing changed
```

In the installer, use the arrows to browse, Space to select and Enter to continue. Wide terminals show
the preset palette and font. Use PgUp and PgDn to read a long plan before confirming. Press q to cancel.
Use `NO_COLOR=1` for monochrome pages or `--plain` for line prompts.

The first page is a welcome: it lists what can be undone (presets, desktop edits, backups, `--uninstall`), so
try what looks interesting. Then **how much of ZORIA**:

- **full:** everything (what `--yes` takes);
- **minimal:** the shell, its presets and the themes made from them (terminals, GTK, Qt, KDE, the login look), the
  cursors, icons and frames, and no program that runs as an application of its own;
- **pick and choose:** the **Parts** page, one part at a time: the cursor and icon themes, the desktop filesystem
  and the `zoria` command, the shell it lives in (fish, rc or both; rc is ticked where one is installed), the
  window frames, the menu entries, and each program (Weles, INDEX, LACQUER, TRAWL, NOX, RAVEN, CART's helper).
  A part says which packages it would add.

What you picked is kept (`~/.config/zoria/parts-out`): the next run starts from it, the session builds only what is
in, and a program left out says so when started. To change it later, only the parts:

```sh
./install.sh --parts                           # full, minimal or part by part, and the packages they need
./install.sh --without icons,fish --with rc    # in the full setup; names from: bin/zoria-helper install --parts
```

Quickshell is ZORIA's pinned one: the commit the full test run last passed on (`packaging/quickshell.pin`), built
against your Qt, as you, into `~/.local/share/zoria/quickshell`, so a system update does not swap the framework under
the shell. The plan lists its download before anything happens. The session uses that build; after a Qt update it
rebuilds it in the background from the source it keeps, and uses the system's quickshell meanwhile.

```sh
./install.sh --system-quickshell               # leave Quickshell to the system's package instead
sh scripts/build-quickshell.sh --check         # what is pinned, built, and against which Qt
```

Then log out and pick **ZORIA (Hyprland)** or **ZORIA (Wayfire)**.
The first start opens a short welcome: a look, what is missing, default apps, the keys. `Meta+/` shows every key.

## SDDM login theme

In TUNER → Desktop → Lock screen, preview the current preset or apply the ZORIA theme for all users.
The terminal asks for sudo when installing the theme or removing its override. The change takes effect
at the next login. The desktop never restarts SDDM. Later preset changes update the picture and colours.

```sh
./scripts/install-sddm.sh --preview
./install.sh --sddm-only --plan
./install.sh --sddm-only
./scripts/install-sddm.sh --restore
```

For an existing SDDM installation, `--sddm-only` uses the active preset or an explicit `--preset NAME`.
For a full install, select **Optional software → Login screen → ZORIA SDDM theme** or pass `--sddm`.
This includes the SDDM package if missing and leaves the choice of display manager alone.
Choose **Install, with sudo** to apply the theme or **Install, no root** to print the command.
Selecting the SDDM package alone keeps the existing theme.
The separate `--greeter` option stages a greeter for greetd.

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

## Desktop menu

In TUNER → Desktop → Behaviour, edit **Desktop right-click menu**. Turn actions and panels
on or off, then move them with the arrows. The desktop terminal stays accessible while it is running.
**Reset** restores this list. The middle-click window list has its own switch. Menu choices
survive preset changes. Use `sh scripts/sync-live.sh --desktop-menu` for this update alone.

## Arranging the desktop

Right-click the empty desktop and choose **Edit Desktop…**. The edit mode is laid out as Plasma 6's:

- **Toolbar:** **Add Widgets…**, **Add Panel ▾**, **Configure Desktop and Wallpaper…**, Undo
  and **Exit Edit Mode**.
- **Add Widgets…:** opens the Widgets sidebar, with a search box and a tile per widget (clock,
  system info, TAPEDECK, CPU/memory graph, note). A click puts one on the screen. Drag a
  widget to move it, drag a corner to resize it. Widgets snap to a 24 px grid and to each
  other; **Snap to grid** turns that off. A selected widget has a handle beside it: a
  note's text, and remove.
- **Add Panel ▾:** Default Panel, Empty Panel, Side Panel, or a whole layout to start from
  (Islands, Taskbar, Top bar + dock, Side rail).
- **Panel Settings:** click the bar, the dock or one of your panels. The settings open
  beside it:
  - **Position**, **Width** (Fit Content or Fill Width) and **Alignment**;
  - **Visibility** (Always Visible, Auto Hide, Dodge Windows, Windows Go Below);
  - the bar's **Style** (One Panel, or Separate Pieces floating apart), **Floating** and
    **Height**, and the dock's icon size;
  - the widgets in a panel, to move or take out;
  - **Add Widgets…**, **Add Spacer** and **Delete Panel**;
  - **More Options…** for the bar's and dock's look, everything the bar shows, and the
    order of its groups.
- **Keys:** Esc keeps the layout, Ctrl+Z undoes, Delete removes the selected widget.

A left click on the empty desktop does nothing, as in Plasma. TUNER → Behaviour →
**Left-click the desktop** set to `edit` opens the edit mode with it. Each widget is a
window of its own on the desktop layer, so the rest of the desktop still takes your
clicks. The layout is settings (`config.desktopWidgets`, `config.userPanels`,
`config.barOrder`) and survives preset changes.

## Settings

Settings is an application of its own: a window in a process apart from the shell, so a
crash there takes nothing else down and closing it gives its memory back. Open it from
the launcher (**Settings**), the bar, or a terminal, with the path of the checkout the
session runs from:

```sh
qs -p /path/to/zoria ipc call panel bring cfg
```

HOURGLASS, SIPHON, FATHOM and RAVEN, like SCRIBE, TAPEDECK, STRATA and ALMANAC, are
applications of their own too. The shell keeps their work (countdowns, downloads,
readings, RAVEN's engine) and the window shows it, so closing one stops nothing.

The window writes nothing itself. Each change goes to the shell, which applies it,
writes `settings.json` and runs whatever the setting triggers. The window
follows `settings.json`, so a change made in the desktop's edit mode or by hand in the
file shows there at once. On the Bar, Dock, Workspaces and Panels pages, **Arrange on
desktop** closes the window and opens the edit mode.

## CART

A full-screen screen for the couch: pivots for home, games, music, video, pictures, apps
and settings, in large type with the preset's accent colour. Open it from the launcher
(`cart`) or a shortcut bound to **CART — the couch screen**:

- **Arrows:** move between tiles.
- **Enter:** opens.
- **Q / E:** change the pivot.
- **X:** plays or pauses.
- **Esc:** goes home, then back to the desktop.

A gamepad works while CART is open (read from /dev/input: your account needs the
`input` group). CART's own music is an MPRIS player too, so the bar, the media keys and `playerctl`
control it, and it keeps playing after you leave CART (Settings → System →
Session).

## Temporary visual preview

From the checkout in a Wayland session run `qs -p ./preview.qml`. Use 1, 2 and 3 to compare
retro startup animations against the current desktop. The POST rows are illustrative.
Press 4 for the real clock component with an approximate lunar phase beside it.
Press 5 to compare Cormorant Garamond, IBM Plex Serif and Noto Serif with Polish
labels at 14, 16 and 21 pixels. Start there with `ZORIA_PREVIEW=type qs -p ./preview.qml`.
Space replays,
Escape or a background click closes. The overlay times out after 45 seconds. It never writes
the current settings or installs an animation at startup.

## Desktop controls

The POWER, ACT, NET and BAT lights are read-only indicators.
Choose **Desktop → Bar → Tasks → Task display** in TUNER to show icons,
icons with names, or names alone. **Workspaces → Desktop icons**
controls desktop captions independently.

Enable **Desktop rabbit** in Behaviour. Left- or right-click the rabbit to open its care card.
Give it a carrot, bounce a ball, brush its coat or put it down for a nap.
The hare lies on its side and wakes up when rested. Choose **Wake** to wake
it sooner. Reduced motion keeps a static pose for each activity. Middle-click
feeds it directly. Use the card footer to move or hide it. Needs pause while it is away.

## Pixel-art wallpapers

On native desktops, **TUNER → Desktop → Behaviour → Animate pixel art wallpapers**
controls candlelight, server lights and neon signs on the corresponding bundled
wallpapers. Enabled by default, these details pause on battery, during a lock,
with reduced motion or behind a fullscreen window on that display.

## Fastfetch

The bundled Fastfetch theme shows system, session and hardware details beside
the preset's own logo, drawn in braille in the preset's colours:

| Logo | Preset |
|---|---|
| Penguin | STANDARD and its variants |
| Pentagram | VESPER |
| Death rune | LANTERN and ASHEN |
| Tea bowl | PORCELAIN |
| Mountains in a ring | CIRRUS |
| Cow | HALCYON |
| Lop-eared ghost | GHOST |
| Horned demon with wings | REDLINE |
| Coffee mug | SLAB WORKSPACE |
| Grinning cat | WONDERLAND |
| Attaché case | ATTACHE |

The logos and their colours are in `integrations/fastfetch/logos` (`logos.json`).
The shell writes the current preset's logo to `~/.cache/zoria/fetch-logo.txt`
(`services/FetchLogo.qml`), with a copy of the config beside it
(`fetch.jsonc`). While TUNER → THEMES → **the preset's fetch** is on, `fastfetch`
in fish and the admin panel's OVERVIEW run with that config, even when you have
one of your own. Turned off, both files go and your own `~/.config/fastfetch` is
used as it is (or the hare, without one). Your own config is never written to,
and a `--config` of yours always wins.

Preview the bundled theme from the repository root with
`env XDG_CONFIG_HOME="$PWD/integrations" fastfetch`. Append `--logo none` for
narrow terminal panes.

## Application presets

On Wayfire and Hyprland, open TUNER → Appearance → Themes → Application
presets. Choose a built-in preset separately for Qt/KDE and GTK 3/4.
For example, use VESPER for Dolphin and PORCELAIN for Nemo. Each choice
applies to the whole toolkit and survives desktop preset changes. Choose
**Follow desktop** to restore the shared theme. Apps inherit the interface
font, text sizes and scale from TUNER → Appearance → Fonts and the desktop
scale setting. Kate uses the terminal monospace font for code. A separate
application preset overrides the font settings it defines and inherits the
rest. Reopen apps that cache
their colours. Apps with their own styles may ignore toolkit colours.
Zed has a separate switch on the same page.

## Desktop terminals

Right-click empty space and choose **Desktop Terminal…** to open a shell behind
the windows on this workspace. The terminal has no frame, task button or Alt+Tab
entry. Hold **Ctrl+Shift** and drag with the left button to move or the right
button to resize. You can also drag any edge or corner directly.

Right-click the terminal and choose **Fill Wallpaper**. Right-click a pane to
**Split Right** or **Split Below**, then drag a shared edge to resize. Each pane
has its own shell. Run `exit` to close the pane and reclaim its space. When one
pane remains, choose **Restore Floating Size** to leave wallpaper mode.

Run `lavalamp` for a pixel-art glass lamp with flowing wax. The palette uses
the active preset’s accent and amber colours. Ctrl+C returns to the prompt. Restart to pick up new colours.
Use `lavalamp --help` for the palette list and all options.

```sh
lavalamp -p rose -m drift -s small --speed 0.6
lavalamp --preset lagoon --mode bubbles --size 28 --fps 24
lavalamp --wax ff456c --glass 844da0 --no-glow
```

Choose `classic`, `drift`, `bubbles`, `pulse` or `orbit` for motion. Sizes are
`auto`, `tiny`, `small`, `medium`, `large` or 6–110 terminal rows. The live lamp
shrinks to fit its pane. Use `--frame` for a single ANSI frame.

Other terminal programs such as `cbonsai -l` work in the same shell.
Right-click empty space and reopen **Desktop Terminal…** to toggle **Transparent
Background** or **Click Through** independently. Choose **Enable Input** to
interact again. Software rendering dims the entire terminal instead of removing
the background. Ctrl+Shift+C and Ctrl+Shift+V copy and paste.

Switching workspaces keeps the process alive. Exiting the shell, reloading
Quickshell or logging out ends the session. Requires Qt 6 QMLTermWidget.
The lamp is part of `zoria-helper` and needs a truecolour terminal.

## FATHOM notifications

Switch **Notify me about new hosts** off in FATHOM or use **Mute FATHOM** on a new-host notification.
TUNER → Desktop → Behaviour → Notifications has the same setting. It survives preset changes.
The open panel still refreshes. The background check for new hosts stops while muted.
The separate upload alert has its own threshold in Notifications. Set it to zero to disable it.

## Calendar subscriptions

In TUNER → Desktop → Behaviour → Calendars, paste an HTTPS or webcal link
to an iCalendar feed and click **Subscribe**. ZORIA fetches webcal links over
HTTPS. The agenda combines these events with local .ics files and vdir folders.
Subscriptions are read-only. STRATA tasks stay on this machine.

Refresh from the clock or use **Sync now** in TUNER. The default is manual.
Automatic refresh runs every 15 minutes, every hour or every six hours while
the shell is running. If a download fails, the last good copy stays visible.
**Remove** deletes the local subscription and its cached events.

Requires curl and flock. The limit is 12 feeds of up to 5 MiB each. Treat a
private link like a password. ZORIA stores it in plain text in a user-only
file under Quickshell's calendar-feeds state directory and excludes it from
preset exports.

## Portable plugins

Use the CLI to move installed plugins between machines without a network
connection or a mounted desktop filesystem.

```sh
zoria plugins list
zoria plugins export ./my-plugins
zoria plugins verify ./my-plugins
zoria plugins restore ./my-plugins
```

Export to a new directory and copy the entire directory to the other machine.
It contains the packages and a generated `plugins.lock.json` with each ID,
version and SHA-256 digest per file. Keep the lock file unchanged. Verification
requires GNU sha256sum. Only restore trusted bundles. The checks detect changes
relative to the included lock file and cannot authenticate the publisher.

Restore checks all packages before installing any, skips identical copies and
stops on conflicts. It leaves unrelated plugins and enablement preferences
alone. In TUNER → Apps → Plugins, click **Refresh**. Previously enabled IDs
can load when refreshed. Enable new plugins there after reviewing them.

## Desktop filesystem

Use `zoria status` in fish to read the desktop overview. The usual mount is
`$XDG_RUNTIME_DIR/zoria`. Set `ZORIA_FS_MOUNT` before starting the session for a custom
location, or `ZORIA_FS` to point the CLI at a specific mount. `zoria doctor` checks the
checkout, daemon and readable mount without starting or stopping anything.

The tree, made from its one description (`tools/fs/nodes.hpp`, printed by `bin/zoriafs nodes`).
"Seen from" is the least namespace profile that shows a top-level entry (`zoria ns`), and
"Over 9P" what `zoria 9p` exports (writes only with `9p serve --controls`). A `*` is a name the
desktop gives: a window's number, a panel's key, a task's file.

<!-- zoria-nodes: made by scripts/zoria-nodes-readme.sh from `bin/zoriafs nodes --markdown`; tests/test_zoriafs.py checks it -->
| Path | Kind | Write | Seen from | Over 9P | What it is |
|---|---|---|---|---|---|
| `README` | file |  | minimal | read | this tree, with the mount's path, the preset and the counts |
| `ctl` | file | yes | full |  | shell commands: preset NAME, workspace N, notify TEXT, lock, reload |
| `why` | file |  | nox |  | why the last refused write was refused |
| `events` | stream |  | nox |  | changes as JSON lines: the recent ones, then waits for more |
| `events.log` | file |  | nox | read | the recent changes only, and ends |
| `desktop.md` | file |  | minimal |  | the desktop as Markdown |
| `preset` | file | yes | minimal | read | the preset's name; a write switches |
| `workspace` | file | yes | minimal | read, write | the workspace's number; a write goes there |
| `selection` | file | yes | work |  | one literal object for STYX's default action |
| `styx.log` | file |  | nox |  | what STYX routed lately, and by which rule |
| `styx.rules` | file | yes | work |  | STYX's live rules (port=NAME, -> port:NAME) |
| `styx/` | dir |  | nox |  | STYX: what to route, and its ports |
| `styx/send` | file | yes | nox |  | objects or pipelines for STYX to route |
| `styx/index` | file |  | nox |  | port, readers now, messages delivered |
| `styx/port/` | dir |  | nox |  | one file a port |
| `styx/port/*` | stream |  | nox |  | a read waits for the port's next message |
| `wires/` | dir |  | full | read | session rules |
| `wires/status` | file |  | full | read | the rules, as JSON |
| `wires/ctl` | file | yes | full |  | rules JSON, pause ID, resume ID or stop |
| `win/` | dir |  | nox | read | the open windows |
| `win/index` | file |  | nox | read | id, app, workspace, state, pid, cpu, title |
| `win/current` | link |  | nox | read | the focused window |
| `win/*/` | dir |  | nox | read | one window; its number stays while it lives |
| `win/*/app` | file |  | nox | read | the application's id |
| `win/*/title` | file |  | nox | read | the title |
| `win/*/pid` | file |  | nox | read | the process (Wayfire; 0 elsewhere) |
| `win/*/ws` | file |  | nox | read | the workspace |
| `win/*/geom` | file |  | nox | read | X Y W H (Wayfire; empty elsewhere) |
| `win/*/cpu` | file |  | nox | read | the process's CPU, in percent |
| `win/*/state` | file |  | nox | read | focused, minimized, floating, pinned or normal |
| `win/*/ctl` | file | yes | nox | read | focus, close, minimize, ws N ... |
| `win/*/event` | stream |  | nox |  | a line a change; gone when it closes |
| `clip/` | dir |  | work |  | the clipboard |
| `clip/now` | file | yes | work |  | the selection now (text, at most 1 MiB); a write sets it |
| `clip/history` | file |  | work |  | the history |
| `media/` | dir |  | work | read | the MPRIS player |
| `media/now` | file |  | work | read | what plays |
| `media/ctl` | file | yes | work | read, write | play, pause, toggle, next, prev |
| `audio/` | dir |  | work | read | PipeWire's audio |
| `audio/volume` | file | yes | work | read | 0..100; +N and -N step |
| `audio/mute` | file | yes | work | read | on or off; mute, unmute, toggle |
| `audio/mic` | file | yes | work | read | the microphone: volume and muted or live |
| `audio/sinks` | file |  | work | read | the outputs |
| `audio/streams` | file |  | work | read | what plays through them |
| `audio/ctl` | file | yes | work | read, write | mute, unmute, toggle, volume N, mic, sink, stream |
| `timers/` | dir | yes | work | read | HOURGLASS's countdowns and the stopwatch |
| `timers/index` | file |  | work | read | id, state, left, length, label |
| `timers/stopwatch` | file |  | work | read | running or stopped, the time, the laps |
| `timers/new` | file | yes | work | read | DURATION [LABEL] starts one |
| `timers/ctl` | file | yes | work | read | add, pause, resume, toggle, restart, rm, plus, clear, sw |
| `timers/*` | file | yes | work | read | one countdown; rm cancels it |
| `downloads/` | dir | yes | work | read | SIPHON's queue |
| `downloads/index` | file |  | work | read | id, status, percent, speed, eta, tool, title, file |
| `downloads/new` | file | yes | work | read | [MODE] [FROM-TO] URL adds one |
| `downloads/ctl` | file | yes | work | read | add, cancel, retry, rm, clear |
| `downloads/*` | file | yes | work | read | one download; rm cancels or forgets it |
| `alerts/` | dir |  | work |  | critical alerts and notifications |
| `alerts/active` | file |  | work |  | the alerts now |
| `alerts/history` | file |  | work |  | the notifications |
| `alerts/ctl` | file | yes | work |  | notify TEXT, dismiss ... |
| `sonar/` | dir |  | nox |  | network connections and the firewall |
| `sonar/hosts` | file |  | nox |  | the hosts programs talk to |
| `sonar/listen` | file |  | nox |  | the ports that listen |
| `sonar/firewall` | file |  | nox |  | the firewall; watching=0 while SONAR is closed |
| `sonar/notifications` | file |  | nox |  | on or off |
| `sonar/ctl` | file | yes | nox |  | refresh, mute, unmute, block HOST ... |
| `peers/` | dir |  | work | read | RAVEN's peers on the LAN |
| `peers/index` | file |  | work | read | slug, name, address, known or new |
| `peers/*/` | dir |  | work |  | one peer |
| `peers/*/info` | file |  | work |  | the peer, as JSON |
| `peers/*/drop/` | dir | yes | work |  | a file put here is sent to the peer |
| `peers/*/drop/*` | file | yes | work |  | a file on its way |
| `nox/` | dir |  | work |  | the local AI agent |
| `nox/state` | file |  | work |  | offline, ready or busy, and the mode |
| `nox/ask` | file | yes | work |  | a question |
| `nox/attach` | file | yes | work |  | a file or text to talk about |
| `nox/ctl` | file | yes | work |  | NOX's commands |
| `locket/` | dir |  | full |  | secrets' names and file crypto, never the secrets |
| `locket/entries` | file |  | full |  | the entries' names |
| `locket/keys` | file |  | full |  | the keys |
| `locket/ctl` | file | yes | full |  | lock, unlock, sign, verify FILE |
| `strata/` | dir |  | nox |  | the day's journal |
| `strata/today` | file |  | nox |  | today's entries |
| `strata/note` | file | yes | nox |  | today's note; a write replaces it |
| `panels/` | dir |  | nox | read | the shell's panels |
| `panels/index` | file |  | nox | read | key, open or closed, label, hint |
| `panels/*/` | dir |  | nox | read | one panel |
| `panels/*/label` | file |  | nox | read | its name |
| `panels/*/glyph` | file |  | nox | read | its glyph |
| `panels/*/hint` | file |  | nox | read | what it is for |
| `panels/*/state` | file |  | nox | read | open or closed |
| `panels/*/ctl` | file | yes | nox | read, write | open, close, toggle |
| `pins/` | dir | yes | work | read | the pinned applications |
| `pins/index` | file |  | work | read | place, id, name |
| `pins/ctl` | file | yes | work | read | add ID, remove ID, move ID -1|1 |
| `pins/*` | file | yes | work | read | one pin; rm unpins, touch pins |
| `tasks/` | dir | yes | work | read | today's open tasks |
| `tasks/index` | file |  | work | read | file, task or habit, day, time, text |
| `tasks/new` | file | yes | work | read | a line adds a task |
| `tasks/ctl` | file | yes | work | read | done FILE ticks, drop FILE takes it off |
| `tasks/*` | file | yes | work | read | one task; rm ticks it |
| `ns/` | dir |  | minimal |  | the namespace profiles |
| `ns/index` | file |  | minimal |  | name, network, what it shows |
| `ns/*` | file |  | minimal |  | one profile, as JSON |
<!-- /zoria-nodes -->

### STYX ports

STYX routes what is written to `styx/send` or `selection` by the rules in `styx.rules`. A program
can take a kind of message for itself: it opens `styx/port/NAME` and reads. Each read gives
one message. While nobody reads the port, the rule's own action runs as before.
The files' first names (`plumb`, `plumb.rules`, `plumb.log`, the `zoria plumb` command and
`~/.config/zoria/plumbing.rules`) still work.

```sh
ls $ZORIA_FS/styx/port            # edit  image  web, and any port a rule names
cat $ZORIA_FS/styx/index          # port, readers now, messages delivered
cat $ZORIA_FS/styx/port/edit      # waits; then: zoria pipe src/main.cpp:42
```

A message has seven parts, one per line, in the order 9P plumbing uses:

```
src     the sender's program name (or "src" in a JSON write)
dst     the port
wdir    the sender's working folder; a relative file name is looked up there
type    text
attrs   name=value words: kind, verb, action (what would have run), extra,
        addr (a file's LINE[:COL], taken off the name), then the sender's own
ndata   the number of bytes of data
data    the object itself, with no newline after it
```

A rule offers a port with `port=NAME`, or sends to a port only with `-> port:NAME`:

```
kind=file  match=\.pdf$   verb=default  port=docs  -> quicklook:open
kind=text  match=^mail:   verb=default             -> port:mail
```

A `port:` rule has nothing to fall back on. Its message is logged as `(no reader)`, and a
write to `selection` fails with "Broken pipe". Rules files without `port=` still offer
`edit` (for `weles:open`), `web` (`open:url`) and `image` (images opened with
`quicklook:open` or `open:file`). A JSON write may give `src`, `dst` (a port to try first),
`wdir` and `attr` (an object or `name=value` words). Every reader of a port gets its own copy.
A reader that does not read loses the oldest of 256 messages first.

### Reads that wait

`events`, `win/<id>/event` and `styx/port/NAME` wait for something to happen, as a terminal does.
`cat $ZORIA_FS/events` prints the recent changes and then each new one as it comes. Ctrl+C
ends it. `events.log` holds the same recent changes and ends, for scripts that want a snapshot.
A window's `event` gives one line per change: `focus`, `blur`, `title TEXT`, `app NAME`,
`ws N`, `geom X Y W H`, `state WORDS`. It gives `gone` when the window closes, then ends.

```sh
while read -r what rest; do echo "$what"; done < $ZORIA_FS/win/3/event
```

A read opened with `O_NONBLOCK` returns "Resource temporarily unavailable" instead of
waiting. Waiting readers end when the daemon stops, so a session's end does not hang on
them. Up to 96 can wait at once. Other files answer meanwhile.

### Audio, timers and downloads

PipeWire audio (`audio/`), HOURGLASS countdowns (`timers/`) and SIPHON downloads (`downloads/`)
live directly in the mounted tree alongside `win/`, `panels/`, `pins/` and `tasks/`:

```sh
zoria vols                   # output volume, mute state and microphone status
zoria vols 65                # set output volume (or +5 / -5 to step)
zoria vols mute              # mute (hear unmutes, flip toggles, outs lists sinks)
zoria time make 25m Tea      # start a countdown (remaining time is computed on read)
zoria time                   # list countdowns (hold/play/drop ID, laps for stopwatch)
zoria grab --audio --clip 01:00-02:30 https://example.org/talk
zoria grab                   # inspect SIPHON queue (drop ID cancels, redo ID retries)
zoria pipe src/main.cpp:42   # file:line[:col] coordinates open in Weles
```

Countdowns store their target timestamp once and compute remaining time on read without
background polling. Removing `timers/<id>` cancels the countdown; removing `downloads/<id>`
cancels an active job or forgets a finished one.

### Clipboard

Type `;` in the launcher to browse history. With cliphist, image rows show
a thumbnail and the format. Try `;png` or `;webp` to filter by format.
Enter restores the original bytes with the detected image MIME type.
Shift+Delete removes the selected entry. The preview stays in memory and
is released when the launcher closes. Images above 16 MiB or 16 million
pixels keep their text label and can still be restored without a preview.

`zoria clip get` and `zoria clip set` use the live Wayland clipboard when
available, even without FUSE. Pipe input to preserve trailing newlines.
`zoria clip clear` replaces the current selection with empty text and keeps
history. Use `zoria clip history` and `zoria clip copy ID` to restore an entry.

```sh
zoria clip set --type image/png < picture.png
zoria clip get --type image/png > copy.png
```

The `clip/now` snapshot is limited to 1 MiB of UTF-8. Binary data and selections
marked sensitive are omitted. Use the live CLI for larger transfers.

### In rc

rc (the 9base or plan9port build, or Byron Rakitzis's) gets the same
`zoria`, `zaiac` and `styx` commands and `$ZORIA_FS`. The installer copies
`integrations/rc/zoria.rc` to `~/.config/zoria/rc/zoria.rc`. rc has no folder of drop-ins,
so read it from your own profile, which the installer never touches:

```rc
. $HOME/.config/zoria/rc/zoria.rc
```

Put that line in `~/.rcrc` (Byron's rc) or `$home/lib/profile` (the 9base or plan9port rc). The commands
run the checkout's `bin/zoriafs cli`, so fish is not needed. Arch's `9base`
puts rc in `/opt/plan9/bin`, outside `$PATH`: run it as `/opt/plan9/bin/rc`.

### Updating the CLI

The `zoria` command is in the program: `bin/zoriafs cli` (`tools/fs/cli.hpp`). `scripts/zoria.fish`
and `integrations/rc/zoria.rc` only find it and hand it their arguments, so a rebuild with
`sh scripts/build-fs.sh` updates the command for every shell.

If an older fish function hides the installed command, try `command zoria status`.
From the development checkout, preview the repair with `sh scripts/sync-live.sh --fish-only --list`.
Run `sh scripts/sync-live.sh --fish-only` and open a fresh fish shell. This updates the running
checkout and existing stock fish integrations without rebuilding or reloading Quickshell.

To update both the filesystem and FATHOM, run `sh scripts/sync-live.sh --fs-only --sonar`.
Use **Reload Shell** if Quickshell does not pick up the new bridge automatically.

```sh
zoria sonar mute
zoria sonar notifications   # on or off after the shell pushes the updated state
zoria sonar unmute
```

### Desktop filesystem over 9P

Build with `sh scripts/build-fs.sh`. Client and server are in `bin/zoriafs`.
They use Linux openat2 and /proc. The fish command uses the same binary.

```sh
zoria 9p ls
zoria 9p cat preset
zoria 9p cat events          # up to 128 recent changes (served from events.log)
zoria 9p watch panel         # only new panel changes, one JSON object per line
zoria 9p cat panels/index | cut -f1
zoria 9p write workspace 2
zoria 9p write panels/notes/ctl open
zoria 9p write media/ctl pause
zoria drive ls
zoria drive --host user@laptop ls Music
zoria drive --host user@laptop cat "Music/track.flac" | mpv -
```

The `events` file records changes between shell snapshots, including focus IDs, audio mute changes,
timer completions, the number of open tasks and FATHOM's notification setting. Each event carries
`t`, its Unix time in milliseconds. A minimised window never counts as focused. On the mount,
`events` gives the recent log and then waits for more, and `events.log` gives it and ends.
Over 9P, `events` is served from `events.log`. `zoria 9p watch` keeps following all topics or one of
`preset`, `workspace`, `focus`, `panel`, `sonar`, `audio`, `timer`, `tasks`.
It reopens the log twice per second on one 9P connection and reports missed sequence numbers on stderr.
The first snapshot is a baseline. Rapid changes between snapshots may coalesce. Restart the watcher
after remounting. The log lives only in daemon memory.

- `9p` reads a subset of the live mount. This includes window titles, media, panels,
  pins, the peer index, preset, workspace and `wires/status`. Treat the output as private.
  `desktop.md`, `clip`, `alerts`, `sonar`, `strata`, `nox` and `locket` hold notification
  text, the clipboard or network details, so they stay on the local mount.
- Control files check what is written. A malformed write fails with "Invalid argument" and
  changes nothing, including the rest of a multi-line write. Examples are a workspace that is
  not a number, a volume over 100, a timer without a duration and a download without a URL.
  `echo` in a shell reports it too.
- A write waits for the desktop's answer, at most 2 s. When the shell cannot do it (a window
  that has just closed, a preset it does not have, `media/ctl` with no player) the write fails
  with "Invalid argument", and `why` says why: `echo focus > win/7/ctl || cat $ZORIA_FS/why`.
  A shell that does not answer in time gives "Input/output error". `rm` of a pin, a task, a
  timer or a download waits the same way.
- `tasks/ctl` takes `done FILE` (the same as `rm`) or `drop FILE`, which takes a task off the
  list without ticking it. Habits are not dropped this way.
- On Wayfire `win/<id>/pid` and `geom` come from Wayfire's IPC for the windows in front.
  Elsewhere they stay 0 and empty.
- FATHOM reads connections only while its panel is open. `sonar/firewall` says `watching=0`
  otherwise, and writing `refresh` to `sonar/ctl` takes a single reading.
- `drive` serves an independent directory, even without a running desktop or FUSE mount.
  Create `~/Public/ZORIA` on the serving machine and place only files you want to share there.
  To change the directory set an absolute `ZORIA_DRIVE` in the server process environment.
  Symlinks, special files and nested mounts are excluded. Regular files include hidden files.
- `--host` starts `~/.local/bin/zoria drive serve` via SSH on a machine with the updated
  CLI installed. Use an existing SSH login or host alias. Remote file names travel in 9P messages.
  The read-only restriction applies to this file service. A normal SSH login retains its usual permissions.
  This transport works independently of RAVEN discovery and pairing.

**Desktop file shortcuts.** Right-click a file shortcut for Send with RAVEN…
or LOCKET actions. RAVEN opens the recipient chooser. LOCKET offers encryption
and signing for ordinary files, Unlock for `.gpg` or `.pgp`, and signature
verification. File actions are omitted for folder shortcuts, volumes and apps.

**INDEX shared drives.** Choose Network → Shared drive… or press Ctrl+Shift+D.
Leave the host blank to inspect your own shared folder. For another computer,
enter its SSH alias or `user@host` and click Browse. First verify SSH access
from a terminal. INDEX uses a non-interactive connection, so use an existing
key or agent. Double-click a directory to enter it or a file to save a new
local copy. Show in INDEX selects that copy for local actions such as LOCKET.
Existing files are kept. Cancel stops the transfer. No filesystem mount is created.

You can also right-click a RAVEN computer → Browse shared drive… and opt to
remember its SSH alias after a successful listing. Only paired devices get
this option. Uncheck it to forget the alias. Discovery never initiates SSH.
Listings are limited to 4 MiB and 20,000 entries. INDEX skips names that
cannot round-trip through the text listing, including names with `?`.

For other clients, `zoria 9p serve` and `zoria drive serve` speak binary 9P2000 on stdin/stdout.
One connection per process, no listener and no protocol-level authentication. Only use trusted
transports. Supports version, attach, walk, stat, open for reading, read, flush and clunk.
Requests run sequentially, so a read that waits would hold the connection. `win/<id>/event`
is therefore refused, `events` reads as `events.log`, and STYX ports stay on the local mount.
Limits per connection are 64 KiB messages, 128 fids and 8 MiB
of directory snapshots. Both servers default to read-only. Only `9p serve --controls`
opts a trusted client into the same writes as the local `9p write` command.
Use Topen mode 1 and one Twrite at offset zero (up to 64 bytes, optional final
newline) per fid. Rwrite and CLI `accepted` confirm that the desktop did it: the write
waits for the shell's answer, as on the mount.

| Desktop file | Allowed values |
|---|---|
| `workspace` | 1–999, subject to compositor availability |
| `panels/KEY/ctl` | `open`, `close`, `toggle` |
| `media/ctl` | `play`, `pause`, `toggle`, `next`, `prev` |
| `audio/ctl` | `mute`, `unmute`, `toggle`, `volume 0..100`, `volume +N` or `-N`, `mic`, `sink`, `stream` |

9P checks a write as the mount does: the same values are accepted and refused.

### Weles · native code editor

Weles was called MIN until December 2026. Run `weles [FILE ...]` for the GUI or
`weles --tui` for the terminal dashboard; `min` still starts the same program.
The installer and live update link `~/.local/bin/weles` and `~/.local/bin/min`
to the editor without overwriting existing commands there. Keep that directory in
PATH. From a checkout, run `sh scripts/build-apps.sh --only weles`, then
`bin/weles --help`. `zoria weles`, `zoria edit` and `zoria min` all open it.
Settings live in `~/.config/zoria/weles.conf`. On its first start Weles copies
what MIN saved (theme, session, tasks), the assistant key and keyring entries. Use `--` before
a filename starting with a dash.
A new path becomes a file only on save. Weles accepts local UTF-8 files up to
16 MiB. It uses Qt 6 Widgets and the live ZORIA palette. On Arch, install
`syntax-highlighting` before building to enable KF6 syntax definitions.
Install `clangd` on PATH for C/C++ diagnostics, definition lookup and basic
completion. The editor works without the language server or a mounted desktop.
Opening C/C++ starts clangd with background indexing and project configuration
disabled. A project's compilation database can still supply compiler flags.

Press Ctrl+K then Ctrl+T (Settings → Theme) to choose one of 13 built-in themes or follow
ZORIA. Each row previews the editor background, text and accent. Changing the
theme resets the syntax override. Use Settings → Syntax Theme to choose another.
[Preview six Weles themes](docs/min-themes.png).

Ctrl+K then Ctrl+V (Settings → Vi Mode) toggles Weles's own Vi mode. Ctrl+K then Ctrl+A opens the
assistant. Choose Ollama, Claude, Codex CLI, OpenAI or Gemini from the model picker. Check the provider and file
context before submitting code. The welcome page can show recent work and
a commit calendar. A GitHub username for the calendar does not sign you in.
The assistant's transcript, code and input use JetBrainsMono Nerd Font Mono at 15 px
by default. View → Zoom In and Zoom Out also scale the conversation. Without
that font, Weles tries other installed Nerd Fonts, then the system fixed font.

Settings → Preferences (Ctrl+,) gathers all editor and non-code preferences into
six searchable pages: Editor & Formatting, Appearance, ZORIA & Workspace,
Assistant, Accounts & TUI Apps, and Keyboard Shortcuts. Under ZORIA & Workspace
(or Settings → Show ZORIA Panel), switch off **Show ZORIA panel & desktop
actions** to hide the ZORIA workspace button and ZORIA menu for standalone use.
The welcome nickname and the GitHub username for the commit calendar also live
under ZORIA & Workspace (clear the nickname to use Git's name or your system
user). The nickname changes only the greeting and initials. Git author
information and the GitHub handle are independent.

**Accounts** supports GitHub.com and GitLab.com device authorization. Register
a public OAuth app with device authorization enabled and enter its client ID
in the dialog, or set `WELES_GITHUB_CLIENT_ID` or `WELES_GITLAB_CLIENT_ID` before
first use. Open the verification page and enter the displayed code. The app
requests profile access only (`read:user` or `read_user`). Check account verifies
the stored session. Local sign-out clears it. Revoke the grant on the provider
to withdraw access. Git push and pull keep using your existing Git setup.

Install `secret-tool` (libsecret) and unlock Secret Service for OAuth and saved
provider keys. For Codex CLI, install `codex` and run `codex login`. Weles runs
ephemeral read-only queries from a temporary directory. For direct API access,
use Settings → Assistant & Models or set `OPENAI_API_KEY`, `WELES_GEMINI_FREE_KEY` and
`WELES_GEMINI_PAID_KEY` (the older `MIN_*` names still work). Environment values override saved keys. Use separate
Google projects. Billing follows the key's project. The two profiles never
switch automatically. Switching providers clears the previous conversation.

**MI in the GUI** uses the model selected in Assistant. At the end of a
line, press Ctrl+K then Ctrl+J to preview up to 2,048 UTF-16 units before
the cursor. Send requests one suffix using that prefix and the language.
Tab accepts the grey text in one undo step. Esc discards it or stops the
request. Typing, moving the cursor and switching tabs cancel pending edits.
No requests run automatically while typing.

Select code and press Ctrl+K then Ctrl+I to send the selection, language and
your instructions. Compare the original with the proposed code side by side
before replacing it. Both commands are independent of chat history.
For local inference choose Ollama and verify the endpoint in the prompt.
Weles refuses HTTP redirects on Ollama chat requests.

**Terminal mode** requires ncursesw at build time. Run
`weles --tui [--vi] [FILE | DIRECTORY]`. With no file,
the dashboard shows the same greeting, contribution calendar, streaks and
recent projects as Welcome. Press 1–9 for a recent item, N or O to enter a
path, D to browse a directory, P to search the current project, T for the
next theme or V to toggle Vi. Passing a directory starts the dashboard there.
The terminal frontend uses Qt offscreen and one buffer. It shares the GUI's
document, Vi engine, syntax definitions (when KF6 is available) and LSP diagnostics.
F1 opens the dashboard, Esc resumes editing, Ctrl+P finds a file, Ctrl+S writes,
Ctrl+F searches, F2 toggles Vi, F3 cycles palettes, Ctrl+Q exits. Save before
switching files. Repeat Ctrl+Q to discard edits. Vi supports `:w`, `:q`, `:q!`,
`:wq` and line numbers. Saving refuses conflicting changes on disk.

**Debugging** uses GDB. Build your program with debug symbols. Press F5 in
the GUI, select an executable and supply optional arguments. With libvterm
the debugger has its own tab beside the project shell. F5 returns to a
running session. Without libvterm Weles opens Alacritty. From a terminal,
`weles --debug ./program arg` opens the GDB console and
`weles --tui --debug ./program arg` opens its source view. At the GDB prompt
use `break main`, `run`, `next`, `bt` and `quit`. Weles disables GDB init files,
auto-loading and debuginfod for these sessions. The editor does not build
or run the target automatically.

**TUI apps** use separate Alacritty windows with individual app IDs. Choose
Add Weles TUI to Launcher or Add TUI App under Settings → Accounts & TUI Apps. The
custom dialog takes a program with optional arguments (double-quote spaces)
and a theme icon. The equivalent CLI commands are

```sh
zoria tapp weles
zoria tapp add "System monitor" --icon utilities-system-monitor btop
zoria tapp list
zoria tapp remove "System monitor"
```

Entries are installed under `$XDG_DATA_HOME/applications` (normally
`~/.local/share/applications`). Only installed programs can be registered.
Arguments go directly to the program. There is no shell expansion. Removing
an entry leaves the program installed. Register Weles TUI from the checkout
you intend to keep, as the launcher stores its absolute path.

**JSON themes** live in `$XDG_CONFIG_HOME/zoria/weles/themes` (normally
`~/.config/zoria/weles/themes`). Settings → New JSON Theme copies your palette and
opens it for editing. In Weles or `weles --tui`, pause typing for 250 ms to
preview the active JSON file. Save to keep the changes. For example, try

```json
{
  "name": "Moss",
  "extends": "graphite",
  "bg": "#18211e",
  "accent": "#9de2b6",
  "diagnostics": {"error": "#ff807b", "warning": "#ffd589"}
}
```

Only `name` is required. Extend a built-in key, set `dark` (boolean), `syntax`
(installed KF6 theme name, when available), and override any of `bg`, `chrome`, `raised`, `fg`,
`dim`, `faint`, `line`, `rule`, `accent`, `onAccent`, `critical`, `amber` with
six-digit hex colours. The optional `diagnostics` object accepts `error`,
`warning`, `info` and `hint` in the same format. Files can be up to 64 KiB.
Invalid drafts keep the previous preview. If the active file contains invalid
JSON at startup, Weles can restore its last valid saved version from settings.
Unsaved previews never replace that copy. Fix the file to resume live updates.
TUI approximates palette colours using the terminal's available colours.

The project tree sits on the right. Click the path below the tabs to reveal
the file, or click the symbol to jump within the document. The outline uses
local patterns and can miss declarations. F10 opens the main menu.

The ZORIA button shows the workspace number when ZORIAFS is mounted. Its
menu can reveal a file in INDEX, launch a terminal in the project directory
or send a selection (or current line) to Today after confirmation. Tasks
include the source location. Select an absolute `/path/to/file:line` in Weles
and press Ctrl+Enter to jump back through STYX.

Files, TODO and Commits share the right sidebar. In TODO, type a task and
press Enter. Check it off, double-click to edit, or press Delete to remove
the selected row. Weles stores this checklist and the unfinished input in
local settings per project. Loose files without a project share one list.
The section below links to annotations in the current buffer.

Build with libvterm 0.3 or newer for an interactive terminal beneath the code.
The first toggle starts `$SHELL` in the project directory. Hiding the panel
keeps the session alive, including when switching projects. Run `exit` to
end it. Ctrl+Shift+C copies the selection or the visible screen and Ctrl+Shift+V
pastes. Without libvterm the terminal button launches an external app.
The external option is also available in the ZORIA menu.

| Shortcut | Action |
| --- | --- |
| Ctrl+N, Ctrl+O, Ctrl+W | New, open, close tab |
| Ctrl+S, Ctrl+Shift+S | Save, save as |
| Ctrl+F, Enter | Find, next match with wraparound |
| Ctrl+Shift+P, Ctrl+P | Command palette, project file finder |
| Ctrl+B, Ctrl+J | Toggle sidebar, toggle bottom panel |
| Ctrl+Shift+O | Jump to a symbol in this file |
| Ctrl+Alt+C | Copy the absolute file path and line |
| Ctrl+backtick, Ctrl+Alt+T | Toggle the terminal below the code |
| Ctrl+Shift+T | Write a project task or browse TODO, FIXME and HACK comments |
| Ctrl+Shift+G | Browse local changes and the latest 100 commits. Enter opens a diff or a new file. Enter or double-click on a diff line jumps to that line in the working tree |
| Ctrl+Space, F12 | Complete or follow a definition with the active language server |
| Shift+F12 | Find references, including the declaration. Type a path or line number to filter, then press Enter |
| F2 | Rename a symbol and review changes in the affected tabs |
| Ctrl+Shift+Space | Show the call signature and underline the active parameter |
| Ctrl+. | Choose a text-only code action for the cursor or selection |
| Ctrl+Enter on the selection | Route one object through STYX (its default action) |
| Right-click a selection, word or path | The STYX menu: what the rules can do with it |

The graphical editor lists these language commands under Go. Availability
depends on the language server. For edits across files Weles asks first,
opens the affected project files in tabs and leaves them unsaved. Review
and save or undo in each tab. Actions that run commands, create, delete or
move files, or need a separate resolve request are unsupported.

Weles reads STYX's live rules (`styx.rules`) when available and uses the built-in rules
otherwise. Select up to 4096 UTF-16 code units. A trailing newline is fine.
HTTP(S) links go to the browser, text files open in a tab, images open in
a preview (Space closes it), and folders open in the file manager. Relative
paths resolve from the current file's directory. Plain text goes to the
clipboard. These actions work without ZORIAFS. Other actions use the mounted
`selection` file. No pipeline parsing. Clipboard history still applies.

A right click shows the STYX menu above the usual Cut, Copy and Paste. With
nothing selected under the pointer it takes the word, path or link there. The
first entry, in bold, is what Ctrl+Enter does. Below it are only the verbs
whose rule in `styx.rules` does something else: for a file, open it in
Weles, preview it, open it with the default app, lock, unlock, sign or verify
it with LOCKET, ask NOX, send it with RAVEN; for a link, download it with
SIPHON or ask NOX. A verb whose rule names a port that a program reads goes
to that program. Each action appears once. Copying stays in the usual menu,
and Ctrl+click goes to the definition. The ZORIA menu keeps only what is not
STYX: Reveal in INDEX, Add Selection to Today and the terminal.

#### Two builds

`scripts/build-apps.sh --only weles` builds two programs from the same source:

- `bin/zoria-weles` (`weles`) is the desktop's editor, built with
  `WELES_ZORIA`. It has STYX, the ZORIA menu and panel, and windows as files.
  It needs `fuse3`.
- `bin/weles-plain` is the editor alone, for any desktop. It has no STYX, no
  ZORIA menu and no file server. Ctrl+Enter opens a selected file or link and
  sends nothing anywhere. The rest of the editor is the same: language
  servers, Vi mode, the assistant, the terminal and git.

#### Windows as files

Weles has a file-based interface: `zoria-weles` serves its tabs as files under
`$XDG_RUNTIME_DIR/weles/<pid>`. `weles/current` points to the instance used
last. Programs started from Weles find their own instance in `$WELES_FS`, and
`$winid` names the current tab. Turn it off in Settings → ZORIA & Workspace,
or set `WELES_NO_FS=1`.

```sh
W=$XDG_RUNTIME_DIR/weles/current
cat $W/index                       # id, tag length, body length, isdir, dirty, tag
cat $W/1/body                      # the text; > replaces it, >> appends
echo -n '/TODO/' > $W/1/addr       # addresses: #n  n  0  $  .  /re/  ?re?  a1,a2
cat $W/1/xdata                     # the text addr selects (data: from addr to the end)
printf DONE > $W/1/data            # replaces it; `: > $W/1/data` deletes it
echo put > $W/1/ctl                # save; also get clean dirty show del delete undo redo
                                   #   dot=addr addr=dot name PATH
n=$(cat $W/new); echo hi > $W/$n/body; echo "name /tmp/hi.txt" > $W/$n/ctl
echo "open $PWD/main.c:12" > $W/ctl
cat $W/log                         # "ID new|del|focus|put|get NAME", waits for more
cat $W/1/event                     # Weles's events "c1c2q0 q1 flag n text", waits for more
```

`event` takes one reader at a time. While it is open, Ctrl+Enter
and the STYX menu's first entry on that tab go to the reader as an `X` event instead of STYX.
Writing the line back, for example `MX6 11`, does what Weles would have done.
Edits arrive as `I` and `D` events: `K` marks the keyboard and `E` marks
writes through the files. A bad address or command fails the write with
EINVAL and gives the reason on stderr. Some details of Weles's files:

- Positions count Qt characters, which are UTF-16 units. They match runes
  except for characters outside the BMP.
- `addr` keeps its value between opens, so each shell redirect can use its
  own open.
- There is no writable tag.

Requests reach the editor through its GUI thread and wait at most 2 seconds.
If Weles itself reads its mount, the read gets EIO instead of hanging. A
reader killed while it waits ends within 0.2 seconds. If Weles crashes,
`auto_unmount` takes the mount down. The next start removes the empty folder.
SCRIBE and STRATA use normal text selection.
The Kate launcher and plugin have been retired. Existing Kate sessions and
their documents are left intact. No default editor or file association changes.

**Scriptable shortcuts** live in `~/.config/zoria/weles/keys.json`.
Settings → Edit Shortcuts creates the file with examples and opens it. Each
save applies at once, and the status bar names any entry it cannot use.

```json
{ "bindings": [
  { "key": "Ctrl+Alt+T", "command": "Toggle Terminal" },
  { "key": "", "command": "Duplicate Line" },
  { "key": "Ctrl+K, Ctrl+S", "name": "Save and Close", "commands": ["Save", "Close Tab"] },
  { "key": "Ctrl+Alt+S", "name": "Unique Lines", "run": ["sort", "-u"], "input": "selection", "output": "replace" },
  { "key": "Ctrl+Alt+M", "name": "Make", "run": "make -C {root}" }
] }
```

`command` gives a key to any command by its palette name. An empty key
takes the command's own key away. `commands` runs a sequence. `run` starts a
program with its arguments, as a list or one string split like a command line.
There is no shell, so use `["sh", "-c", "…"]` when you need one. Arguments may
contain `{file}`, `{dir}`, `{root}`, `{line}`, `{column}`, `{selection}` and
`{language}`. The same values are in `WELES_FILE`, `WELES_DIR` and the rest.
`input` is `none` (default), `selection` (the whole document when nothing is
selected) or `file`. `output` is `message` (default, the last line in the
status bar), `replace`, `insert`, `new` (a new tab), `commands` (each line a
command, as in the palette) or `none`. A program runs in the project folder
(else the file's folder) unless `cwd` says otherwise. It is stopped after
`timeout` seconds (60). A replacement is one undo step. It is skipped when the
document changed while the program ran. Scripts and sequences appear under
Settings → Scripts and in the palette as `Scripts: NAME`.

### Desktop shortcuts

Run `zoria help` for the four-letter commands or `zoria help clip` for one
command's syntax and aliases. Fish tab completion uses the same command list.
Existing commands and the short aliases `p`, `w`, `c` and `m` still work.

```fish
zoria desk 3
zoria look "CIRRUS"
zoria tune next
zoria wins list
zoria file ~/Downloads
zoria edit README.md
echo hello | zoria clip save
zoria clip read
zoria grab list
```

`zoria grab 'https://example.org/file.zip'` queues a download immediately.
Pasting a link into the launcher and choosing **Open in SIPHON** lets you
review the URL and choose a mode before adding it. In INDEX, copy one HTTP(S)
link and press Ctrl+Shift+V, or right-click empty space in a folder and choose
**Open in SIPHON…**. You can also paste the link in the path bar (Ctrl+L)
and press Enter. These commands prefill the form without starting a download.
Ctrl+V in the file view still pastes files.

For a fragment, choose **CLIP** in AUTO, VIDEO or AUDIO mp3. Enter **FROM**
and **TO**, then press **ADD**. For example, `41:55.7` to `43:18` requests
82.3 seconds. Accepts seconds, `mm:ss` or `hh:mm:ss` with up to three
fractional digits (dot or comma). Leave one field blank for the beginning
or end. SIPHON shows the duration, keeps the range on retry and adds it to
the filename. Clips require yt-dlp and FFmpeg. Precise cuts may re-encode
the media and MP3 durations can include encoder padding.

Preset changes are remembered per preset. **My changes → Reset preset to
default** restores the active preset while keeping global preferences and pins.

### WIRES

[Example rules](examples/wires.json) open SCRIBE on entering workspace 2 and
pause playback when STRATA opens on that workspace. Run from the checkout.
The example stays inactive until you start it, run it or test an action.

```sh
zoria wires check examples/wires.json
zoria wires preview examples/wires.json
zoria wires test examples/wires.json notes-on-two
zoria wires start examples/wires.json
zoria wires pause notes-on-two
zoria wires status
zoria wires resume notes-on-two
zoria wires stop
```

- **check** validates the whole file offline. Use version 1, up to 64 rules and
  64 KiB. IDs use letters, digits, underscores or hyphens.
- **preview** shows matching events in the current journal without sending
  actions. An empty result means no matches. Optional `when.preset` and
  `when.workspace` compare against the current desktop even for older events.
- **test** sends the named action once, bypassing its trigger and conditions.
- **start** installs rules in the running ZORIAFS daemon until you stop them or
  unmount the filesystem. New events use the completed desktop snapshot.
  No polling process is needed. Starting a new file replaces the current rules
  only after validation. Run start again after editing the file.
- **status** shows rule IDs, the number of actions sent and the last rule fired.
  The `details` array in `wires/status` reports each rule's `paused` flag,
  `sent` count, matches skipped during cooldown (`throttled`) and matches
  skipped because the destination panel was unavailable (`missingPanel`).
- **pause ID** and **resume ID** control one session rule through `wires/ctl`.
  They preserve counters and cooldowns. Paused events are ignored. Loading a
  new rules file resets all counters and pauses.
- **stop** removes the session rules. Session controls use local files under `wires/`,
  outside the 9P export. The daemon must be restarted once after upgrading.
- As an alternative, **run** (`zoria wires run examples/wires.json`) listens in
  the foreground until Ctrl+C. Avoid running the same rules in both modes. It skips existing history,
  logs each accepted action as JSON and stops on a failed write. Restart to
  load edits. There is no automatic login task.

Use any watch topic in `on.topic`. Omit `on.value` for any change or use an
exact string (including workspace numbers and focus IDs). Panel triggers need
`on.key` and use `open` or `closed`. FATHOM emits `on` or `off`, audio emits
`muted` or `unmuted`, and timer emits `active`, `done` or `idle`. Actions use the
table above. WIRES rejects cycles between controls and limits each rule to
one action every two seconds to damp indirect focus events.

## Bugs

`Meta+Shift+B` (or `bug what happened` in the launcher) saves the screen, the logs, the versions and the settings to
`~/zoria-bugs/<date-time>/`. Nothing is sent anywhere.

## Remove

`zoria-setup --uninstall` or `install.sh --uninstall`.

## Licence

MPL-2.0 (`LICENSE`). The icon themes in `assets/icon-themes` keep their own licences (`assets/icon-themes/README.md`).
Preset names describe a look; they do not name, and are not affiliated with, any product.
