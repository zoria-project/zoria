# ZORIA

<img src="assets/brand/zoria-project.svg" width="96" alt="ZORIA: a white hare on black">

**The dawn of retromodern computing.**

*Zorya opens the gate. ZORIA is not a theme — it is a time-leak. An anachronic visual computing telos stitching
many paradigms into one. It is not the past returning, but the future attacking and seeping into reality.
Yesterday's vision of tomorrow becomes our present.*

A desktop shell for Hyprland and Wayfire, built on Quickshell. Ten families of presets (modern, gothic,
light, glass, retro, retrofuture, neon, workstation, surreal, and one for a kind of laptop; thirty-one looks with their variants), each a whole desktop: bar, dock, launcher, window
frames, colours, cursor, lock screen and login screen. Switch the whole look, or mix parts of several.

I live in it: hours at a time, on a machine kept under heavy load, and it has stayed relatively light on resources.
Measured benchmarks will follow.

> **Beta** (`v0.1.0-beta.0+kaleidoscope.hare.31`): expect rough edges. Found one? `Meta+Shift+B` collects a bug report;
> [open an issue](https://github.com/zoria-project/zoria/issues) and I will fix it fast.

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

## What it needs

- **Arch Linux** (or a derivative: tested on CachyOS). The package is built for x86_64.
- **A compositor:** Hyprland (tested on 0.57) or Wayfire (tested on 0.11); labwc works, experimentally.
- **Quickshell** 0.3 and **Qt 6** (tested on Qt 6.12). The installer pins and builds its own Quickshell, see below.
- A Wayland session; nothing of X11 is needed.
- **systemd, or OpenRC with elogind.** Without systemd the power buttons and the sleep lock go through elogind, the session starts PipeWire, the SSH agent and (where there is none) the session bus itself, warnings about services come from `rc-status`, and ALMANAC keeps your timers in your crontab. This is tested against OpenRC's own tools, not yet on a machine that starts with it.

## Install (Arch Linux)

From the release: download `zoria-0.1.0beta0-15-x86_64.pkg.tar.zst` from
[Releases](https://github.com/zoria-project/zoria/releases), then

```sh
sudo pacman -U zoria-0.1.0beta0-15-x86_64.pkg.tar.zst
zoria-setup              # as your user: cursors, your first preset, the ZORIA part of your own compositor config
```

Built from the source, as a package:

```sh
packaging/arch/build.sh
sudo pacman -U packaging/arch/zoria-*.pkg.tar.zst
zoria-setup              # as your user: cursors, your first preset, the ZORIA part of your own compositor config
```

From a checkout:

```sh
git clone https://github.com/zoria-project/zoria ~/.config/quickshell/zoria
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
  window frames, the menu entries, and each program (Weles, INDEX, LACQUER, LOCKET, TRAWL, NOX, SIPHON, STRATA, SYSADMIN, SCRIM,
  WPenguins, RAVEN, CART's helper). A part says which packages it would add.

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
The first start opens a welcome drawn like a terminal program: seven pages with the look, the wallpaper, the parts of a preset,
how it all works and why, and what this machine still lacks. `>welcome` in the launcher brings it back. `Meta+/` shows every key.

## SDDM login theme

In Settings → Desktop → Lock and screensaver, preview the current preset or apply the ZORIA theme for all users.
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

## Desktop menu

In Settings → Desktop → Desktop and workspaces, edit **Desktop right-click menu**. Turn actions and panels
on or off, then move them with the arrows. The desktop terminal stays accessible while it is running.
**Reset** restores this list. The middle-click window list has its own switch. Menu choices
survive preset changes. Use `sh scripts/sync-live.sh --desktop-menu` for this update alone.

## Arranging the desktop

Right-click the empty desktop and choose **Edit Desktop…**. You take hold of the things themselves:

- **On the bar, the dock and your own panels** drag any block along, into the middle of the bar,
  or onto another panel. Let go off every panel and it is taken off.
- **A panel** goes to another edge when you drag it by a place without a block. Pull its ends to
  make it shorter, and its inner edge to make it thicker.
- **The bar down a side** is narrow, with pictures and small meters. Pull its inner edge past 120 px
  and it opens out with names, the titles of your windows and the numbers of the meters.
- **Small pictures** stand beside the selected panel: always there, hides until you touch the
  edge, gives way to windows, floats, stands in pieces, a copy across the screen, more in
  Settings, away. A word says what the one under the pointer does.
- **The shelf** at the bottom has everything that can be put somewhere, shown as it is now:
  clock, what plays, processor, notes, the day, sound, a folder, the rabbit, a new panel, whole
  layouts, wallpapers. Drag one to its place, or type to find it and press Enter.
- **Widgets on the desktop** move by dragging and resize by a corner. They snap to a 24 px grid
  and to each other; hold Shift to place them freely.
- **Keys:** Tab goes through panels, blocks and widgets, the arrows move what is selected, Delete
  takes it away, Ctrl+Z undoes, Esc is done.

A left click on the empty desktop does nothing, as in Plasma. Settings → Desktop and workspaces →
**Left-click the desktop** set to `edit` opens the edit mode with it. Each widget is a
window of its own on the desktop layer, so the rest of the desktop still takes your
clicks. The layout is settings (`config.desktopWidgets`, `config.userPanels`,
`config.barOrder`, `config.barMiddle`, `config.dockBlocks`) and survives preset changes.

## Settings

Settings is an application of its own: a window in a process apart from the shell, so a
crash there takes nothing else down and closing it gives its memory back. Open it from
the launcher (**Settings**), the bar, or a terminal, with the path of the checkout the
session runs from:

```sh
qs -p /path/to/zoria ipc call panel bring cfg
```

HOURGLASS, FATHOM and RAVEN, like SCRIBE, TAPEDECK and ALMANAC, are
applications of their own too. The shell keeps their work (countdowns, readings,
RAVEN's engine) and the window shows it, so closing one stops nothing. SIPHON, the
downloader, is a program by itself: it goes on when its window is closed and when the
shell restarts. So is STRATA, the day journal: the shell keeps the record and the
reminders, the program shows the days. And SYSADMIN (`Super+,`), the admin panel: its tasks,
services, disks, network and hardware, with a terminal under them. SCRIM is the wallpapers: the
[ZORIA set](https://github.com/zoria-project/zoria-set) (over a hundred pictures, all drawn by programs), your folders, pictures from open collections (each source off until you switch it on, with the author and the licence
shown), and living scenes, which it draws itself. Left out of an installation, the
simpler panel inside the shell opens instead. WPenguins has no window of its own: Settings, Effects
lets penguins out on your windows, and calls them in.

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
control it, and it keeps playing after you leave CART (Settings → Apps →
CART).

## Desktop controls

The POWER, ACT, NET and BAT lights are read-only indicators.
Choose **Desktop → Bar → Tasks → Task display** in Settings to show icons,
icons with names, or names alone. **Workspaces → Desktop icons**
controls desktop captions independently.

Enable **Desktop rabbit** in Behaviour. It wanders along the bottom of the desktop, and
under the desktop it has a burrow: click the rabbit to look in. Each day digs a room, and
what you did that day leaves something there: a long build a bolt, a download a shell, a
screenshot a strip of film, a quiet day a mushroom. Only the kind of thing is kept, no
names. What you give it, it carries to its nest and sleeps by. It would like one thing at a
time; bring it, play, or leave it. It has no meters, never dies, and while you are away it
digs one room more; after an hour away it comes out to greet you. It asks for a name once,
the first day, and has a **wardrobe**: something for its head, something for its back, a colour
for its wool and cloth, or let it dress itself. Settings and the burrow can change all of it.

Stroke it with the pointer; drag it and it stays about where you put it down; double-click the
bare desktop and it comes there; middle-click gives it something. In the burrow throw its ball,
which it brings back, and press **HIDE** to look for it in the rooms. Reduced motion keeps it still.

## Pixel-art wallpapers

On native desktops, **Settings → Appearance → Wallpaper → Animate pixel art wallpapers**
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
| Stitched hare with bows | SACCHARIN |
| Coffee mug | SLAB WORKSPACE |
| Grinning cat | WONDERLAND |
| Attaché case | ATTACHE |

The facts stand in the preset's own frame:

| Layout | Presets |
|---|---|
| Card: one frame, the name in its upper edge | STANDARD, VESPER, CIRRUS, HALCYON, SLAB WORKSPACE, WONDERLAND, ATTACHE |
| Plates: a frame each for the system, the session and the machine | GHOST, PORCELAIN |
| Spine: no frame, one line down the side | REDLINE |

A variant takes its preset's layout. With the logo it fits a terminal of 80
columns (REDLINE needs 84); a narrower one leaves the logo out, and below 48
columns, in a pipe or on the text console you get the plain list.

The logos, their colours and the frames are in `integrations/fastfetch/logos` (`logos.json`).
The shell writes the current preset's logo to `~/.cache/zoria/fetch-logo.txt`
(`services/FetchLogo.qml`), with the framed config (`fetch-frame.jsonc`), the
frame alone for where the logo has no room (`fetch-bare.jsonc`) and the plain one (`fetch.jsonc`) beside it. While Settings → Colours and themes → **the preset's fetch** is on, `fastfetch`
in fish and the admin panel's OVERVIEW run with that config, even when you have
one of your own. Turned off, all of them go and your own `~/.config/fastfetch` is
used as it is (or the hare, without one). Your own config is never written to,
and a `--config` of yours always wins.

Preview the bundled theme from the repository root with
`env XDG_CONFIG_HOME="$PWD/integrations" fastfetch`. Append `--logo none` for
narrow terminal panes.

## Application presets

On Wayfire and Hyprland, open Settings → Appearance → Colours and themes → Application
presets. Choose a built-in preset separately for Qt/KDE and GTK 3/4.
For example, use VESPER for Dolphin and PORCELAIN for Nemo. Each choice
applies to the whole toolkit and survives desktop preset changes. Choose
**Follow desktop** to restore the shared theme. Apps inherit the interface
font, text sizes and scale from Settings → Appearance → Icons and fonts and the desktop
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

## Replying from a notification

A notification from a program that takes an answer (Telegram, KDE Connect) has **REPLY**: Enter sends, Shift+Enter
starts a new line, Esc closes the field and keeps the text while the notification is there. Restart the program once
after updating: it asks what the desktop can do when it starts.
Discord clients (Vesktop, Discord, Equibop, Legcord) take no answer on Linux. There Enter opens the conversation and
puts the text in, and you send it yourself. The text is in the clipboard as well: if
the window does not come to the front, or on Plasma, paste it with Ctrl+V.

## One menu for the same thing

A file, a link or a piece of text has the same menu wherever you meet it. In a notification, click an underlined link or
path, or **⋯** for the whole text; in the launcher and the clipboard's history, right-click a row or press Shift+F10.
What it can do depends on what it is: open it (a file at its line, in WELES), show it in its folder, download it, send it
to another computer, make it a task, a note or a reminder, search the web for it, copy it, or ask NOX. A day and a time in
the text (`friday 14:30`, `jutro 9:15`) become the task's own. Nothing happens until you choose.

The entries are STYX's rules, so `~/.config/zoria/styx.rules` changes them everywhere at once:
[docs/zoriafs.md](docs/zoriafs.md#the-menu-and-your-rules).

## FATHOM notifications

FATHOM is quiet unless you ask: switch **Notify me about new hosts** on in its panel to hear when a program reaches
a host for the first time. **Mute FATHOM** on such a notification switches it off again.
Settings → Desktop → Notifications has the same setting. It survives preset changes.
The open panel still refreshes. The background check for new hosts stops while muted.
The separate upload alert has its own threshold in Notifications. Set it to zero to disable it.

## Calendar subscriptions

In Settings → System → Date and language → Calendars, paste an HTTPS or webcal link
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
alone. In Settings → Apps → Commands and plugins, click **Refresh**. Previously enabled IDs
can load when refreshed. Enable new plugins there after reviewing them.

## Desktop filesystem

The desktop is also a filesystem: windows, workspaces, panels, notifications, the clipboard, timers and the player
are files under `$XDG_RUNTIME_DIR/zoria`, read and written by any program, and the `zoria` command (fish or rc) wraps
them in short verbs. `zoria status` for the overview, `zoria help` for the commands, `zoria doctor` when something is
off. The whole of it: [docs/zoriafs.md](docs/zoriafs.md).

## Weles

A native code editor with a terminal dashboard (`weles`, `weles --tui`): language servers, git, a debugger, thirteen
themes or the preset's own colours. A project of its own, [zoria-project/weles](https://github.com/zoria-project/weles),
that works on any desktop; ZORIA ships it with STYX and its windows as files. What it does inside ZORIA:
[docs/weles.md](docs/weles.md). The other programs ZORIA carries are moving to repositories of their own too.

## Bugs

`Meta+Shift+B` (or `bug what happened` in the launcher) saves the screen, the logs, the versions and the settings to
`~/zoria-bugs/<date-time>/`. Nothing is sent anywhere: attach what you are happy to share to
[an issue](https://github.com/zoria-project/zoria/issues).

## Support

ZORIA is free and stays free. If it has earned a place on your desktop,
[buy me a coffee](https://buymeacoffee.com/voyd0molnar). The desktop says the same once every six months, in one
notification with the link and "Not again"; Settings → Desktop → Notifications → "a word about support, twice a
year" turns it off too.

## Remove

`zoria-setup --uninstall` or `install.sh --uninstall`.

## Licence

MPL-2.0 (`LICENSE`). The icon themes in `assets/icon-themes` keep their own licences (`assets/icon-themes/README.md`).
Preset names describe a look; they do not name, and are not affiliated with, any product.
