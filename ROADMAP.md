# ReviSH roadmap

> **The name.** The shell is ZAIAC since 2026-12-10 (item 75). Entries written before that say ReviSH; they are left as they were written.
> The editor is Weles since 2026-12-13 (item 165); entries 138–164 call it MIN, as they were written.
> The shell is ZORIA since 2026-12-16 (Open work 5). Entries written before that say ZAIAC; they are left as they were written.
> Since 2026-12-18 the programs, variables and folders are zoria-* too (item 75, stage 3); entries before that name them
> revish-* or zaiac-*, as they were then.
> The other computer's line and this one's were joined on 2026-12-18 (the other's state as the base). Its entries
> 91-98 kept their numbers; this one's night list of 2026-12-10 is 191-198. Four of this line's commits were left out
> as the other line had done them its own way or dropped what they touched: Log Out on Wayfire (`scripts/logout.sh`
> there), the settings' version (`services/settingsFile.js` there), the labwc smoke test (labwc dropped), and the
> ZAIAC stage 3 (done again as ZORIA, item 75).

Written 2026-10-10, when the shell became fully usable day to day on Hyprland 0.56 and Wayfire 0.11 with no major
inconsistencies. Nothing here has a date. The items are ordered by how soon they pay off, not by size.

**2026-12-03, before a first release (not released yet).** Licence MPL-2.0 (`LICENSE`), a short `README.md`, a local
git repository (no commits yet). No third-party product names anywhere the user reads (PRESETS 0.10): FRUTIGER
became SKY GLASS, the option labels, cursor themes, wallpapers, KDE and qt6ct colour schemes and the KWin decoration are
named after the presets; `tests/test_presets.py` guards every list value, label and string in QML. Built and tested
this day: the first-run welcome, the package, `revish-deco` and the greeter (below), and these fixes found on the way:
a real labwc login (no `-C`) never ran the shell, because labwc reads rc.xml and autostart under the XDG_CONFIG_HOME its
`environment` file sets, the session profile, which had no `labwc` in it (now linked; `tests/test_labwc.py`); without
the optional `qmltermwidget` the whole shell failed to load (the admin panel's terminal is now loaded, not declared);
labwc's desktop menus and frame details still looked for the presets' pre-D17b names; files the shell wrote into its
own folder (`state/`) now go to `~/.local/state/revish`, so the checkout may be read-only.
Later the same day: the bundled apps (D22) — SEXTANT became DRAGNET and ZOETROPE became GLOAM; both follow the live
theme (`services/AppTheme.qml` → `scripts/apptheme.py`), have menu entries and cat icons, DRAGNET keeps a history for
its address bar, remembers each site's zoom and lists its downloads in SIPHON; GLOAM reads track numbers from file
names, groups compilations and explains an empty search. GRINDER's panel, which had never been wired, is in PANELS and
writes whole songs (sections, a `song` line, ramps, chords, pads, stems, gapless playback; `tests/test_grinder.py`,
`tests/grinder_panel.py`). OCCULT became the Grimoire and NOIR a desk at night (D23); then both were taken out (D24), leaving eighteen presets. TUNER → COLORS shows every installed KDE colour scheme as a small window in its own colours (`modules/settings/KdeSchemeGallery.qml`, `scripts/palette.py --schemes`); a click makes it the shell's palette. STANDARD speaks the tonal language (PRESETS D25): a floating panel with islands, workspace pills and glyphs that carry the state; CONTROL as tiles, rings and a greeting with your picture (`config.avatar`, else ~/.face or the account's); soft hover, sentence case. The other presets are untouched. Footprint (tests/test_footprint.py): the floating panels, the admin panel, the help sheet and the task list are built when first opened and let go two minutes after they close (components/PanelLoader.qml; the admin panel stays), and only the CONTROL build the preset uses exists: 355 → 207 MB PSS and a start 2.5× faster in a headless STANDARD session. Workspaces, the keyboard layout and the network follow compositor and NetworkManager events instead of starting a process every 1–10 s; the system monitor reads every 2 s only while something shows it (15 s otherwise) and asks the GPU only on request, never waking a sleeping NVIDIA card; the wallpaper is decoded at the screen's size. The eighteen presets form six families (PRESETS D26): STANDARD, PORCELAIN, SKY GLASS, PROGMAN, MAXIMALIST (polished: cyan ink on the black HUD) and SLAB WORKSPACE, the rest their variants; the gallery shows six cards, and a switch takes ~0.4 s instead of 2–2.6 s. MAXIMALIST is now the monochrome deck, with two moods as variants: NET DIVE (teal black, aqua phosphor) and CHROME CITY (signal yellow, hot red frames) (PRESETS D27); twenty presets. The six are what the gallery shows (variants behind one switch), each with its own desktop picture; a session screen on Super+Escape; your events from local calendars in the clock's calendar and CONTROL (PRESETS D28). Surfaces glide in and out in the preset's own motion, and one menu reaches everything from the keyboard (Super+Alt+Space) (PRESETS D29). A window scanner (Super+I) marks every window with its program's load, the costliest one first, and a window menu (right click in it, or Super+Alt+I) closes, kills, pins, raises, moves or floats it: a wheel in MAXIMALIST, a NeXT-style column with a submenu and an Inspector in SLAB WORKSPACE (PRESETS D30). SONAR shows who your programs talk to (a sonar, or a column browser), what on this computer can be reached and the firewall, blocks a host through pkexec and tells when a program reaches a new host (PRESETS D31). No Python process sits in a session any more: `bin/revish-helper` (C++) watches Wayfire, supervises idling and reads the scanner and SONAR, ~1 MB each instead of 10–12; the rest of the Python is being rewritten in C/C++ (PRESETS D32). Fixed on the way: Wayfire drew its
own title bar over the shell's floating panels; a preset switch showed Quickshell's "Config reloaded" box; test
sessions read your notes and could create `~/Music/grinder` (they have folders of their own now).
Design decisions and open questions referred to as D14, Q6 and so on are in `PRESETS.md`.

## The user's decisions, 2026-12-09

- **labwc is experimental.** ReviSH supports Hyprland and Wayfire. labwc stays and the installer offers it, marked
  EXPERIMENTAL; nothing new has to work there and items 6 and 9 below are closed. The user also asked for "a
  separate labwc version": decided the same day, a package of its own, `revish-labwc`, built from this repository.
  Not started (the user: not now). The tests
  keep using a private labwc where it is only the cheapest place to run a shell.
- **One file manager, our own** (item 40). Nemo and Dolphin are no longer polished (42 and 43 closed). It gets the
  ecosystem inside it (RAVEN, LOCKET, NOX, quick look), Ark, and a queue of file operations. Its name is
  **INDEX** (Inventory, Navigation, Deletion, EXtraction), its icon a hare with a folder. RAVEN's drive over the LAN (27) waits for it.
- **zaiacfs stays a thing of its own** (49), beside NOX's desktop.md; its named namespaces are struck. Not
  supported on labwc (no stable window identifiers there).
- **Print is the screenshot key** (38): Print a region to the clipboard, Meta+Print the whole screen, Ctrl+Meta+Print
  text from a region. Bound by default on every compositor already (`assets/keys.json`).
- **STRATA's "what played"** (47) counts every music player, not only the one the panel shows, and never a browser
  or a video player (`Media.musicNow`, `tests/test_strata.py`).
- **STRATA keeps the whole day and forgets easily.** Every play of the day is listed; a cross on a play forgets
  it, CLEAR the day's music, FORGET DAY the whole record (its file to the Trash; the written entry stays). Also
  `qs ipc call strata forget DAY play:N|music|apps|all`. `tests/strata_panel.py`.
- **Picking, not typing** (the user, 2026-12-09). Settings → Default apps lists, for each kind (browser, mail, file
  manager, terminal, text, pictures, video, music, PDF), the applications installed that offer themselves for it, with
  their icons; a click makes one the default the freedesktop.org way (`revish-helper apps`: MimeType= of the desktop
  entries, mimeapps.list through xdg-mime, xdg-terminals.list for the terminal), and the terminal and the file manager
  are the shell's own from then on too. Settings → Icons shows every installed icon theme by its own pictures; a
  click sets it for the desktop and the shell. A colour setting opens a grid of colours when its swatch is clicked.
  Under a monochrome icon theme only that theme's icons are tinted; the rest keep their original look.
  Settings → Dock and launcher shows the pinned applications as icons (reorder, unpin) over a search of every
  installed application with its icon; a click pins or unpins (`modules/settings/PinsPicker.qml`).
  `tests/test_default_apps.py`, `tests/test_icon_default.py`. Seen in private sessions; the clicks themselves were
  not made there (no pointer in a test session).
- **GLOAM and GRINDER are projects of their own** (the user, 2026-12-09; item 56 for these two). Their sources, with a
  build of their own and what is next, are in `~/Projects/gloam` and `~/Projects/grinder` (a git repository each);
  ReviSH no longer builds, installs, lists or tests them: GRINDER's panel, service, helper part, keys and commands
  and GLOAM's entry, settings page, launcher commands and window rules are gone from here. An install takes away
  the menu entries an earlier one wrote for them. GRINDER's engine runs alone (`bin/grinder`); its panel was the
  shell's and does not, so it has no window until it gets one of its own. Items 58 and 60 are those projects' plans.
- **SHELLAC, a music player of ReviSH's own**, takes GLOAM's music: Rhythmbox's range (a library by genre, artist and album,
  playlists and automatic ones, a queue, ratings and play counts, radio and podcasts), a normal application menu,
  the shell's look, and an equaliser with profiles. Its core is in (`tools/apps/music_core.hpp`, `bin/revish-music`,
  `tests/test_music_core.py`: library, ratings, playlists, automatic playlists, ten bands with nine profiles and the
  user's own). The look was agreed the same day and the window is built (`music_ui.hpp`, `music_play.hpp`): a normal
  application menu (Music, Edit, View, Control, Tools, Help), sources at the side (the library, the queue, five
  automatic playlists, your playlists), genre / artist / album panes over the track list, search, ratings by a
  click on the stars, play next and add to the queue, playlists made, imported and filled from a right click;
  libmpv plays; the equaliser is a curve of ten points dragged while it plays, with profiles and "Save as…"; the
  bar shows the album's picture and the real levels (ffmpeg's astats read back); shuffle, repeat, volume; the
  shell's look, live. The desktop reaches it over MPRIS (media keys, CONTROL, TAPEDECK, STRATA's "what played").
  Its icon is the cat with a record under a gramophone needle (the user's pick); a menu entry that takes every
  kind of sound file, so Settings → Default apps can choose it. `tests/test_music_core.py` (15: a moment of real
  playing into no sound card, the window drawn offscreen, MPRIS on a bus of the test's own). Finished the same day (the user: "finish the music
  application"): the next song begins without a gap (it is handed to libmpv before the playing one ends); the queue,
  the place in it and in the song are kept between runs; volume levelling from ReplayGain tags (by the song or the
  album); radio stations by their address and podcasts by their feed (asked for only when you add one or ask for
  new episodes; none is built in); tags edited for one song or several (ffmpeg writes a new file, checked, the old
  one to the Trash); "now playing" over the whole window with what comes next; columns sort; the queue is edited
  (take out, earlier, later); files dropped on the window or handed over by a second start join the one that runs.
  `tests/test_music_core.py` (22). Not done: crossfade (libmpv has none), downloading episodes (they are played
  from where the feed has them), lyrics and scrobbling; and it has never played through a real sound card, nor
  has a real station or feed been asked. Its name is **SHELLAC**
  (Songs, History, Equaliser, Library, Lists, Albums, Cues; the user's pick); the program stays `revish-music`.
- **Monochrome icons, as looked up** (2026-12-09): the desktop the user pointed at converts nothing. It ships
  hand-redrawn icons as colour templates filled with the theme's colours (about 180 an icon set) and recolours only
  symbolic icons through their alpha; every other application keeps its own icon. A converter of arbitrary colour
  icons does not exist there.
- **KDE's applications follow the preset** (the user: "force theming" of Gwenview and the KDE applications). Under a
  dark preset Gwenview's toolbars and status bar stayed light: outside Plasma, KDE's applications paint with a colour
  scheme they pick by name (UiSettings/ColorScheme, else light Breeze), not with the colours in kdeglobals or the Qt
  palette. The shell now writes its colours as one scheme file (`color-schemes/ReviSH-Live.colors`, the one file
  outside the session's profile) and names it in the profile, from both places that write them
  (`tools/helper/adapters/look.cpp`, `scripts/theme-apply.sh`). `tests/kde_apps_theme.py` (a real Gwenview in a
  private session). An application already running keeps its colours until it is started again. Not covered: an
  application started by D-Bus or systemd activation, which never sees the session's profile (the user-wide
  environment deliberately carries no appearance, so that a later KDE login is not repainted).
- **KDE's applications follow the preset while they run** (the user, 2026-12-09: Gwenview and the rest). They were
  right when started and stale after the next preset. A ReviSH session now runs Qt under KDE's own platform theme
  when it is installed (`scripts/qt-theme.sh`; qt6ct otherwise, `REVISH_QT_THEME` overrides): it reads the session
  profile's kdeglobals (the preset's colours, font, icon theme and a plain widget style) and takes them again when
  the shell signals the change. No scheme is named for an application there any more (a named one makes it ignore
  every later change). `tests/kde_apps.py`: one Gwenview, two preset changes, no restart. Without KDE's platform
  theme installed they stay right at start only.
- **A browser is not a media player**: a tab that plays stays out of the bar, CONTROL, TAPEDECK and the media
  keys; Spotify and the players do not (Settings → Control centre → Browsers as media players brings it back).
- **The PROGMAN family is gone, to zero; HALCYON comes in its place** (PRESETS D48, ROADMAP 66). PROGMAN, ARCHIVE,
  DRAFTING and the old DRAWERS, MAINFRAME GREEN and VGA BLUE, with their frames, lock and login looks, cursors,
  prompts, palettes, colour packs, wallpapers and references: all set aside in `.work/removed-progman/`. A saved
  name starts again from STANDARD. The style options they brought stay selectable.
- **SHELLAC is a project of its own that ReviSH ships** (the user, 2026-12-10: standalone, and still in the
  package). Its home is `~/Projects/shellac` (its own git repository, build, user-level install, look and 19
  tests; it runs on any desktop, wears its own look outside ReviSH and the shell's inside it; its program,
  bus name and folders are `shellac`, and what it kept under `revish-music` moves over at its first start).
  ReviSH builds it from that project when it is beside the checkout (`scripts/build-apps.sh`, `SHELLAC_SRC`), else
  from `vendor/shellac`, a copy that is the project's last commit and nothing else (`scripts/vendor-shellac.sh`;
  the package always builds the copy). Nothing of SHELLAC is edited inside ReviSH any more: change the project,
  commit there, run the script. `tests/test_shellac_vendor.py` holds the two together and runs the project's
  tests against ReviSH's build. Item 56 for this one.
- **The mouse against KDE** (23) and what waits for a real session (1 to 6): fine as they are, the user says.
- **The return to SDDM after logging out** (39) and **power use** (36): the user checks these himself.
- **No one else's product names** anywhere, comments and commit messages included.

## Soon: prove what is built

These exist in the code but have not been confirmed on a real session.

1. **Root-side features.** The SDDM login theme (`install.sh --sddm`), the snapshots panel (snapper through pkexec) and
   hibernate have only been run as far as a test allows. Hibernate cannot be tried on this machine at all.
   The greeter (16) went through real greetd and PAM in a VM on 2026-12-03 (`tests/vm/`): boot into it, a wrong password
   refused, the right one starting labwc with the shell.
    The user, 2026-12-10: works on the real machine.
2. **Real-session checks.** Alt+Tab on a real keyboard on Wayfire and the Zed theme. The keyring and portals went
   through private labwc and Wayfire sessions on 2026-12-05 (`tests/portals_session.py`: the real xdg-desktop-portal,
   gtk and wlr, gnome-keyring started as SDDM's PAM does, a PipeWire of the test's own): the session reuses PAM's
   keyring and finds it open; with KDE's `portals.conf` alone KDE's backends would answer (no screen sharing), with the
   session's file gtk, wlr and gnome-keyring do; a screenshot, a frame of a screen cast and a file dialog all came
   through. Both supervisors now share that code (`scripts/session-common.sh`); labwc's used to skip restarting a portal
   left from KDE. Left for a real login: SDDM's PAM opening the keyring, the gcr SSH agent, slurp choosing the screen to
   share, and how the portal's dialogs look (they run user-wide, so probably with KDE's GTK settings, not the preset's).
   GHOST, ABYSSAL and TUNGSTEN lock with the shell's own identity scan (PRESETS D44), checked in a private labwc
   session on 2026-12-05 (`tests/lock_session.py`, a test password, never PAM): a wrong and the right password, a
   reload while locked, a crash of the shell (labwc keeps the screen black, the next shell locks again), hyprlock for
   the other presets. Left for a real login: PAM's `login` stack itself, the relock after a crash on Wayfire and
   Hyprland, more than one screen. If the lock ever hangs: on a TTY (Ctrl+Alt+F3) `pkill -x qs`; the session starts
   the shell again a second later and it locks once more with a fresh field.
   Firefox is no longer themed (PRESETS D33): a session start takes out what the former option left once (`revish-helper
   apply firefox-remove`); its stylesheets are in `.work/removed-firefox`.
    The user, 2026-12-10: works in the real session.
3. **More than one screen.** `tests/multimonitor.py` (private headless Hyprland) puts a second output at a fractional
   scale next to the first, checks the bar and wallpaper are on both and that the bar has the new screen's full logical
   width, and unplugs and plugs the output twice. `tests/wmultimonitor.py` does the same on Wayfire with two outputs
   from the start (Wayfire cannot add one while it runs): wallpaper and dock on both, each as wide as its output.
   labwc with two outputs (the second at 1.5): `tests/lmultimonitor.py` photographs each output on its own (it has no IPC
   to list the shell's surfaces per output); the panel is on both, full width (2026-12-03). Unchecked: real hardware (a
   real panel's scaling, a real cable).
    The user, 2026-12-10: works on real hardware.
4. **Screenshot references.** Done 2026-11-12: references for Hyprland, Wayfire and labwc (`tests/reference`,
   `tests/reference/wayfire`, `tests/reference/labwc`; `python3 tests/run.py --shots`). The test shell sees a fixed set of
   18 applications (`tests/fixtures/xdg`), so the launcher no longer moves with what is installed. BLACKOUT's dashboard
   is back to two buttons (SETTINGS, LOCK), as decided.
5. **Hyprland plugins after an update, without root.** The session start now rebuilds `hyprbars` and
   `borders-plus-plus` in the background when they were built here for another Hyprland
   (`scripts/build-hyprland-plugins.sh --if-stale`); that start goes without them, the next one has them. The pacman
   hook that closes the gap is written (`integrations/pacman/revish-hyprland-plugins.hook`: after a Hyprland update it
   rebuilds them as you, in the background); `install.sh` fills it in and prints the root command that installs it.
   Seen firing on a real `pacman -S hyprland` in a container (2026-12-03, `tests/pacman_hook_container.sh`): plugins
   built for another commit were rebuilt as the user. The package does not need the hook (its sessions rebuild).
   Left: running that root command here.
6. ~~**labwc: what needs a person at the machine.**~~ Closed 2026-12-09 (labwc is experimental). Unlocking the lock screen with a real password (hyprlock and PAM),
   suspend and resume, and a real monitor being plugged in and out, with the confirm-or-revert prompt that follows.
   labwc is proven in a private headless session by `tests/labwc-smoke.py` (workspaces, windows, presets, output
   changes, clipboard, notifications, real key injection); none of these three can be proven without a screen, a
   password and a cable. That test had gone stale after the preset renames and hung for four minutes on any failure; it
   passes again and now stops at the first failed assertion. Note for labwc: the shell cannot read a panel's native
   minimised state there, because labwc hides the panels from the window list on purpose (`skipTaskbar`).
   Found before the live checks (2026-11-19): hyprlock opens its PAM conversation as soon as it starts, and one that
   ends unanswered (a second hyprlock while locked: the idle lock, then the lock before sleep) counts as a failed login;
   three lock the account for ten minutes. `scripts/labwc-lock.sh` now never starts a second one
   (`tests/test_lock_script.py`). Also: the ReviSH sessions take the machine's keyboard layout (`localectl`) when the
   INPUT page sets none, instead of Hyprland's and Wayfire's built-in US (never in the part added to the user's own
   files); a settings file without `config.presetName` has the applied preset recognised from its values.
    The user, 2026-12-10: seems to work after an update ("chyba działa").

## Next: the user's list (2026-12-05)

In the user's order of priority. Items 20 and 21 below wait behind these.

22. **P0, stability and architecture.**
    - [x] The bundled applications out of the shell's process: SCRIBE can crash Quickshell, and the applications drawn by
      Quickshell stay in memory and do not close. Each standalone application becomes a Qt 6 process of its own.
      Started 2026-12-05 with SCRIBE (`app.qml`, `services/Panels.qml` "hosted", `services/HostLook.qml`): the same
      panel, run by a second Quickshell as a process of its own. The shell starts it, asks it to close (it saves
      first), learns from its exit that it is gone, and hands it its look (a file it follows). Killed, it leaves
      the shell up; closed, its memory is gone (`tests/hosted_app.py`).
      Since then TAPEDECK, STRATA (the shell alone records the day; the window reads the file) and ALMANAC are
      hosted too. Memory: Quickshell's allocator (jemalloc) kept freed pages in an arena per CPU; with one arena and
      pages returned at once (`MALLOC_CONF`, set for the shell's own process in `scripts/session-common.sh` and for
      each hosted application) the shell went 630 -> 340 MB and a hosted application 300 -> 140-165 MB in a
      software-rendered test session (a real GPU: not measured yet). Staying in the shell because they work while
      their window is closed: HOURGLASS, GRINDER, NOX, SIPHON, SONAR's watch; SETTINGS, TASKS and COMMANDS because
      they are the shell's own state. LOCKET next (its clipboard clearing has to outlive the window).
    - [x] Applications close properly; the shell looks after their life cycle (hosted: asked to finish, gone with
      their memory; they end with their shell; a tray for the ones worth keeping).
    - [x] A faster start of Quickshell. The launcher was built before the bar and held it back: 5.3 -> 0.8 s in a
      test session. It is built in the background 1.2 s later, or at once when asked for sooner (a Meta press in that
      gap is not lost; `tests/start_time.py`).
    - [ ] Regression tests, and the shell surviving a part of it failing.
      2026-12-12: the zaiacfs bridge retries failed starts with a 1–30 s backoff, reports a missing
      executable and sends the current snapshot after recovery. Intentional stops cancel pending retries.
      `tests/test_zaiac_bridge.py` exercises failure, recovery and stop in offscreen Quickshell.
    - [ ] Bugs found on the way, each with a test.
23. **P1, basic ergonomics.**
    - [x] Mouse settings: sensitivity, acceleration, scrolling. Settings → Keyboard and mouse: pointer speed,
      acceleration (flat unless chosen), scrolling speed, natural scrolling; on Hyprland, Wayfire and labwc.
    - [x] (2026-12-09, the user: it is fine as it is.) The mouse feels different from KDE at the same DPI: compare what KDE sets and match it. Found so far: KDE
      has pointer acceleration on for the Rival 5 (speed 0) and off for the Rival 3; a ReviSH session is flat for
      every mouse. The user does not want acceleration added, so nothing was changed; the scrolling speed is the
      other candidate (KDE: 5 on its own scale).
    - [x] Wayfire: Super+G and Super+W do not open the overview. They were KDE's keys and bound to nothing here: now
      Super+W is the windows side by side and Super+G the desktops as a grid (Wayfire's scale and expo; the shell's
      window list and workspace switcher on labwc and Hyprland). `tests/desk_keys.py` presses them for real.
    - [x] Super+D does not minimise everything (show the desktop). Bound now; a second press brings the windows back.
    - [x] Super alone opens the main menu instead of Super+Space, if the compositor allows it. All three allow it:
      on by default now ("Meta alone opens" in the same page switches it off); Super+Space stays.
    - [x] GHOST: the volume sliders in the top panel do not work (only 0 or 100). Every preset's: the slider rounded a
      fraction to a whole number (volume, microphone, brightness).
    - [x] SLAB WORKSPACE: Clipboard and Panels cannot be reached from the keyboard, Commands takes the step first.
      The arrows pass over those rows now; Enter or Right goes into the search.
    - [x] A right click on Settings opens the settings, not SYSADMIN (the desktop's right-click menu).
    - [x] SYSADMIN gets an entry of its own in that menu (System Administration…).
    - [x] The dock on "autohide" hid whatever the windows did. That mode is "always hidden"; the one meant is
      "dodge", which hid for any focused window in a ReviSH session. It now steps aside only for a window that
      reaches it: Wayfire and Hyprland say where each window is (`tests/dock_dodge.py`, both); labwc does not, so
      there only a maximised or full-screen window counts. The presets' docks default to dodge.
24. **P2, configuration.**
    - [x] Panels in the Apps section of the settings (Settings → Apps → Panels, `modules/settings/PanelsPage.qml`).
    - [x] Panels can be moved: their order in the menus (bar → PANELS, the launcher, the shortcut list).
    - [x] Each panel can be switched off (all but SETTINGS); one that is off cannot be opened.
    - [x] The panels' arrangement is kept between sessions (with the settings; `tests/panels_config.py`).
    - [x] A tray for the hosted ones: closed, the application stays running unseen and opens again at once (TRAY in
      that page; bar → PANELS shows it and CLOSE ALL ends it).
25. **P3, NOX.**
    - [x] A working directory to choose: IN … in the panel's row opens the desktop's folder dialog (or Settings → NOX).
    - [x] Permissions to read, write and run commands: FILES, COMMANDS and OUTSIDE in that row, each ask, allow or
      never (a click cycles them; they reach the engine at once). Never takes the tool away from the model; reading
      inside its folder is always free; a command always runs in the sandbox.
    - [x] Anything outside what is allowed asks first: a path outside its folder waits for a click (once, or always,
      which grants that folder for the conversation: a chip in the row takes it back), read apart from write.
    - [x] A coding agent mode (CODE): its own instructions (find your way, the smallest change, run what proves it,
      never commit or install unasked).
    - [x] A desktop agent mode (DESKTOP): it acts through desktop.md's actions, reads the desktop again after each,
      and has two kinds of its own: a window of the list it was shown (focus, minimise, close) and starting an
      installed application by id. Each still waits for a click.
    - [x] Finding the models available by itself and starting them: MODEL lists the llama-servers that answer here
      and the GGUF files on disk (`revish-nox --models`); START runs llama-server for one at the address in the
      settings, as the shell's child. `tests/test_nox.py`, `tests/nox_agent.py` (a stand-in server, never a real
      model). Not tried with a real model yet.
    - [x] Local models only, by design (PRESETS D45): hosted models (GPT, Claude, …) only after the user overrides
      it through three confirmations, the user's own texts; where each request goes always shown.
      Done 2026-12-05: the engine refuses an address that is not this machine or the user's network and sends it
      nothing (`revish-nox --where`); the three screens in the panel, the user's words whole; the override is no
      setting, survives a reload, and BACK TO LOCAL takes it back; every request names where it goes; the
      provider's key goes from a dialog into the keyring (`scripts/nox-key.sh`) and is read from there.
      `tests/test_nox.py`, `tests/nox_local_only.py`. Not tried against a real provider.
    - [x] Wider integration with the system (the user's picks, 2026-12-05), always within the permissions above, and
      **every AI function can be switched off** on its own (Settings → NOX, one switch each; off, nothing of it shows
      and nothing is sent to a model):
      - **Launcher:** asking a question or handing over a task on purpose, as a call to NOX (a prefix or a key, never
        guessed from what is typed).
      - **SYSADMIN:** diagnosis, log analysis, managing services, packages and the AI infrastructure (COMPUTE's
        models and servers); AI handles added to SYSADMIN's own views so they can be run from there (reading freely,
        acting on a click, journalled).
      - **SONAR and the window scanner:** analysing what processes do and the network connections they make.
      - **STRATA:** an automatic summary of the day and analysis of the journal.
      - **The file manager's right click:** Send to NOX.
      Done 2026-12-05, each with its switch in Settings → NOX (`services/Nox.qml` offered / refused; off, the place
      shows nothing and what it would send is refused, a script's or a key's way in too; `tests/nox_places.py`):
      `?` in the launcher; Send to NOX on the right clicks; SUMMARISE in STRATA (the day's record and your entry);
      ASK NOX in SONAR's detail and the key `nox:window` (what the system says of the program: ps, its sockets);
      ASK NOX in SYSADMIN's header (what the view shows now). Left of the list: managing services, packages and
      the models from SYSADMIN through NOX (ROADMAP 28, COMPUTE), and STRATA's summary made by itself each day.
26. **STRATA does not count the shell itself.** Done 2026-12-05: Quickshell's own windows (panels, settings) are no
    longer written down as an application in front (`services/Journal.qml`).

## Later: parity and polish

7. **Colours from the wallpaper, everywhere.** Done 2026-10-28: when the colours come from a colour pack or the wallpaper,
   the shell sends them along (`Themes.palette`) and GTK, Qt, the window frame, the lock screen, the fish/zsh/bash
   prompts, Zed and the login screen take them (`tokens.use_palette`); applying a whole preset brings its own
   colours back. Left: a look on a real session.
8. **Blur behind shell surfaces on Wayfire** (Q6). Works through the blur plugin's rule per layer namespace; Wayfire
   0.11 weighs the blur by each pixel's alpha, so transparent margins stay sharp (AURORA GLASS looks the same as on
   Hyprland). Popups of the bar, checked 2026-12-03 (`tests/popup_blur.py`): Wayfire makes them unmanaged views without
   an app id, and its blur reaches none of them under any rule, so their glass rim is drawn solid there; their bodies
   were opaque already.
   2026-12-10: the rule had joined its names with "or", which Wayfire reads as the first name only, so only the
   taskbar was ever blurred; now "|", and full-screen windows put a `GlassUnder` under their glass (see 92).
9. ~~**labwc parity.**~~ Closed 2026-12-09 (labwc is experimental). labwc gets the frame, keys, lock screen, the fish, zsh and bash prompts and Zed (the prompts are
   unit-tested), and each new feature still has to be checked there separately.
10. **Other terminals and shells.** alacritty, foot and kitty are coloured (foot is checked with `foot --check-config`;
    kitty is not installed here, so its file is checked as text only). fish, zsh and bash have prompts. bash's comes in
    through `PROMPT_COMMAND`, so a ~/.bashrc that sets `PROMPT_COMMAND` itself beats it; `REVISH_KEEP_PROMPT=1` keeps your own.
    2026-12-05, the user's report ("alacritty's theming does not change with the desktop's"): the six head
    presets kept console palettes of their own, five of them almost the same black, so a switch between them
    changed nothing to the eye. Every preset's console now follows its desktop (`config.terminalPalette: shell`,
    as the eighteen sub-presets had it); the named palettes stay a choice in the settings.
    `tests/terminal_follows.py`: a real alacritty in a private session, its colour on the screen after each switch.
    A look applied before this keeps the palette it saved until the preset is applied again.
11. **A dock per workspace.** Done on Hyprland and Wayfire: with "this desktop only" on, the dock and the task strip
    list only what runs on the workspace in front (a minimised window always stays listed). Hyprland's IPC knows each
    window's workspace; on Wayfire `scripts/wayfire-ipc.py front-watch` works it out from where each window sits in the
    viewport and reports again after every Wayfire event (`tests/dockperworkspace.py hyprland|wayfire`). The window
    list panel (TASKS) still spans workspaces. Left: labwc has no IPC for it (the setting stays marked unavailable
    there), a check on a real session.
    Since 2026-10-28 also on labwc (`services/LabwcWindows.qml` learns each window's workspace from activation, and
    `bin/revish-workspaces watch` reports workspace changes at once), and pinning: PIN / UNPIN in the dock's menu, and
    "Separate pins on each workspace" (`services/Pins.qml`).
12. **The settings window, KDE and COSMIC style.** Done 2026-10-28 (outside the SKY GLASS Control Panel, which keeps its
    own layout):
    - A sidebar with the search on top, the pages under category headings (Appearance, Desktop, Devices, System, Apps),
      each with an icon. A dot marks a page with changes. Pages with nothing to set in this session are left out, and
      the CONTROL page, which was reachable only through search, is now listed (Control centre).
    - Each page has a title, a line saying what it is for, and a "Reset page" button. Its settings sit in section cards
      (`modules/settings/settingsPages.js` says which setting goes where). Each row has a plain title and a note on the
      left and its control on the right: switches, sliders with a typed value and its unit (0..1 values as %), segmented
      buttons, drop-downs, and search inside the font and icon lists.
    - Settings that came with one particular preset are folded into "From other presets", each tagged with its preset.
    - The changed mark now means "differs from the applied preset" (it used to mean "differs from Config.qml", so after
      applying a preset almost every row was marked). The row's reset puts the preset's value back
      (`Settings.differs / restore / restoreGroup`; a page reset can be undone like a preset).
    - Presets are a gallery of cards that sketch each preset's desktop in its own colours. Mix and match lists one row
      per part with a drop-down. My changes also lists the changed settings that no preset sets. "Reset everything"
      moved from next to the close button to My changes.
    - Network, Sound, Bluetooth, Displays, Themes, Wallpaper and Shortcuts use the same cards and rows.
    - Typing goes straight into the search when the window opens; Esc clears it, then closes the window.
    Checked in private sessions in STANDARD, PORCELAIN, MAINFRAME GREEN and SKY GLASS. Keyboard-only use since
    2026-12-03 (`tests/keyboard_settings.py`): Tab goes from the search to the pages, Up and Down move between them,
    Enter or Space opens one, further Tabs reach the page's controls, which show the focus. Left: a look on a real
    screen, and the Displays page in a KDE session (it reads outputs only there).
13. **Housekeeping.**
    - Bug reports from daily use: Meta+Shift+B or the launcher's `bug <what happened>` saves the screen, the shell's and
      the compositor's logs, the versions, the preset and settings and the selfcheck to `~/revish-bugs/<date-time>/`
      (`scripts/bug-report.sh`); `selfcheck.sh` now shows its report as well as writing it.
    - The first-run welcome of `PRESETS.md` C8 (2026-12-03, `modules/help/Welcome.qml`): at the first start of a
      ReviSH session it offers the presets, lists what is missing with the command that installs each
      (`install.sh --deps-json`), sets the terminal, file manager and browser, and shows the keys that matter;
      `>welcome` opens it again (`tests/welcome.py`).
    - Done: the presets are data files, `presets/<name>.json` in the order of `presets/index.json`.
    - One helper decides between Hyprland's Lua and classic dispatchers: `scripts/hypr-dispatch.sh` (used by
      `scripts/kwin.sh`, `services/Compositor.qml` and `services/HyprWindows.qml`).
    - Done: the codename `gits-unix` became `re-v1` (Q14, `scripts/rename-to-re-v1.sh`), and on 2026-12-03 the shell
      was named **ReviSH** (D21): the checkout is `~/.config/quickshell/revish`, with symlinks from both old names; the
      saved state, the session profiles and every file the shell had written under the old name moved with it
      (`rename-to-revish.py`, kept in `.work/removed-kde-migrations` since D35; its `rollback` undoes it). `~/.config/gits-unix-extras` (KDE's lock screen) is still
      read under its old name.

## Someday: the big pieces

14. **`revish-deco`, a Wayfire decoration plugin in C++** (D14, Q16). Done 2026-12-03
    (`integrations/wayfire/revish-deco`): title bars with their own colours per state and a vertical gradient, borders of
    outline, band and inner line (single, double, Windows-3-style) or bevelled, gradient bands, buttons on both sides in
    five styles (box, flat, outline, circle, text), a hard offset shadow and dimmed inactive windows; drag, double click,
    resize from the edges, the buttons. Drawn with cairo into one texture per window at the output's scale, so it works
    on any renderer. The look comes from the preset (`wayfire.py deco_conf`, `tokens.DECO`); built as the user
    (`scripts/build-wayfire-deco.sh`, again by the session start after a Wayfire update) or by the package. Without it
    the stock frames are used. `tests/wdeco.py` checks ten presets and the buttons on PROGMAN.
15. **`revish-scroll`, a scrolling layout on Wayfire** (Q17). Dropped with OCCULT, the only preset that scrolled (D24).
16. **A graphical greeter of our own** (Q7), beyond the SDDM theme. Done 2026-12-03 (`greeter/`): greetd runs it in a
    labwc of its own with no keys or menus; it looks like the SDDM theme of the active preset (`/etc/revish/greeter.conf`,
    rewritten on preset changes once install-greeter.sh hands it to you), lists users and sessions (TryExec respected),
    remembers the last ones, and starts the session through `greeter/session.sh`, which logs its output to
    `~/.local/state/revish/session.log`. `install.sh --greeter` stages it and prints the root steps; switching the login
    manager stays yours. Tested against a stand-in greetd (`tests/greeter.py`), in a fresh container from the package,
    and with real greetd and PAM in a VM (`tests/vm/`).
17. **A package.** Done 2026-12-03 (`packaging/arch/PKGBUILD`, built from the working tree by `packaging/arch/build.sh`):
    the shell in /usr/share/revish, the helpers in /usr/lib/revish (labwc's workspace helper, revish-deco), the login
    entries, the SDDM theme, the greeter, and `revish-setup` / `revish` / `revish-greeter`. Installed on a fresh Arch in a
    container (`tests/package_container.sh`): a new user's `revish-setup --labwc`, the labwc session from its own
    autostart, the welcome listing what is missing, the packaged greeter. Not published.
    `install.sh` asks before it sets anything up (2026-12-05, the user's wish): the compositors (one at least, the
    three at most), the look to start on (the families and their sub-presets; one made for a kind of machine only
    where it is one), optional software by kind (terminals, file managers, browsers, media, virtual machines,
    containers, local AI, the login screen), what ReviSH's features use and is missing, and the author's other
    programs as GitHub lists them that day (github.com/Re-V0: each one's Arch package from its latest release; no
    signature is checked, on the user's word that the signing key had expired, and the plan says so). One plan, then
    yes or no; root commands run with sudo only on a second yes, else printed. `--plan` stops at the plan; a
    script with no one to ask gets the setup alone, as before. `tests/test_install_wizard.py`.
18. **Compositor releases.** Hyprland 0.57 (2026-11) reads only Lua: ported. The ReviSH session starts from
    `hypr/revish-session.lua` (through `start-hyprland`), the Lua file says everything the hyprlang one did (scrolling
    layout, every animation style, shadow offset, blur details), plugins built for another Hyprland can no longer stop the
    configuration (they are configured only once they loaded), and the tests write Lua and use `hyprctl eval`. The
    hyprlang file stays for 0.56. Wayfire 1.0 is expected to break the plugin ABI.
19. **NOX, the local agent** (PRESETS D40; Native Orchestrator of eXecution). Decided and built 2026-12-05. A ReviSH
    program of its own in C++/Qt (like GLOAM), modelled on Hermeticus but changed only here: its client for the local
    llama-server, its tools, the bwrap sandbox and the approvals, carried over to C++ (no Python). A floating panel of its
    own shows the work three ways: a **network** of the tasks (literally: what was asked, what it split into, how they
    depend), a **tree** of the files (what it read, searched and changed), and a **flow** of tokens and work (context
    flowing from its sources, through the model, into edits, answers and actions; prompt reading and writing apart).
    The desktop speaks markdown to it: `desktop.md`, made fresh for each request (windows, workspaces, warnings,
    notifications, and the actions it may ask for as ```revish``` blocks), read freely; every action waits for a click
    and goes into a journal. Things reach it from a right click on a file (desktop icons, launcher results, a file
    manager action: ask, summarise, add to its context, rename by content) and from the selection or the clipboard by a
    key. Mascot: a black cat with a white belly; the logo is the user's own drawing (a black cat peering over a wizard's
    hat) as 48 × 48 pixel art (`revish-assets app-icons`, assets/app-icons/revish-nox.*). The engine is built:
    `bin/revish-nox` (tools/apps/nox.cpp, nox_llm.hpp, nox_tools.hpp, nox_sandbox.hpp; Hermeticus's loop, tools,
    approvals and bwrap sandbox in C++/Qt), one JSON object a line with the panel (the protocol in nox.cpp's header),
    tested against a stand-in llama-server (tests/test_nox.py, tests/nox_mock_server.py). The panel (its three
    views), desktop.md, the right click (desktop icons, launcher, Nemo) and the selection key are built and pass in
    a private labwc session (tests/nox_panel.py). Since then: its mascot in the panel (a black cat with a white belly,
    `revish-assets nox-cat`), a journal of what you let it do (a markdown file in the state folder), and the quick verbs
    on a right click (summarise, rename by content) in the launcher and Nemo.
20. **Playful pixel-art login backgrounds** (the user's wish, 2026-12-05). The SDDM theme of each preset (and the
    ReviSH greeter, which looks like it) gets a background of its own: a playful pixel-art scene in the preset's
    palette, a joke where the desktop wallpaper stays calm. For the gothic family (VESPER and its sub-presets), for
    example, a vampire count at the middle of a long candlelit table with his twelve apostles, a Last Supper of the
    undead. Drawn by `revish-assets` like the wallpapers (no downloaded art, no one else's characters or names: the
    count is a count, and no preset is named after him), at a low resolution and scaled up nearest-neighbour, so it
    stays crisp on any screen; `theme.conf`'s `background` points at it. Installing it stays root-side
    (`install.sh --sddm`, the user runs sudo). Decided by the user the same day: pixel art is every preset's
    default, one scene a family (the base preset and its two sub-presets each in their own colours); the login
    screen shows the full, playful scene, the desktop's default wallpaper the quiet version of the same place (no
    figures: the hall after the supper, chairs pushed back, candles still lit), and the present wallpapers stay to
    choose from. The scene leaves the middle free for the login box (the figures sit below it). The screenshot
    references change with the wallpapers, only with the user's approval. Sketches: `.work/sddm-scenes/` (the
    gothic family drawn: `*-supper.png` for the login, `*-hall.png` for the desktop). The other families' scenes,
    the user's picks: STANDARD, a server room on the night shift (a black cat with a white belly asleep on a warm
    server, a robot vacuum dragging a cable); PORCELAIN, a tea house of cats (one knocking a raku cup off the shelf,
    the cup in mid-air); SKY GLASS, mountains, ridge after ridge in the Appalachians (the light presets by day, the
    dark ones at night); PROGMAN, an archive after hours (a dot-matrix printer feeding out an endless sheet, a cat
    asleep in an open drawer); GHOST, a neon city at night in Japan, cyberpunk in a playful key (no one else's
    characters or names); SLAB WORKSPACE, robots on a coffee break in a workshop (one oiling another's joint, a cat
    in a crate of parts). Each sketched and shown before it is drawn for good. Open: whether the greeter moves a
    little (candles flickering, neon buzzing). **Drawn for good** (2026-12-05, the user: take them as they are):
    `tools/assets/scenes.hpp`, 42 pictures (`<preset>-<scene>.png` and `-quiet.png`, assets/wallpapers/README.md),
    pixel for pixel the sketches; `greeter` in assets/locks.json for the login screen, `config.presetWallpaper` the
    quiet one. Still to see: the real login screen once the user has run the root steps.
    The user, 2026-12-10: works.
21. **LOCKET: files locked from a right click** (the user's wish, 2026-12-05; PRESETS D43 has passwords and read-only
    keys so far). Encrypt and decrypt files as Kleopatra does, from the shell: a right click on a file (desktop icons,
    launcher results, the Nemo action, as NOX's "send to") offers **Lock with LOCKET**, which writes `NAME.gpg` beside
    it (the original stays; nothing is deleted), and on a `.gpg` file **Unlock**, which writes the plain file back
    beside it. gpg does the work (installed, and what Kleopatra uses; no cryptography of LOCKET's own). LOCKET keeps
    the key: a GPG key of its own, made once on the user's say-so (SHARDS stops being read only for this one step) and
    shown in SHARDS with the others; its passphrase asked by gpg-agent's own pinentry, and, if the user wants, kept in
    the Secret Service, so the login keyring opens it (pinentry's "save in password manager"). Optionally a file only
    for a password instead of the key (`gpg --symmetric`). Decided by the user the same day: LOCKET also **signs**
    (a detached `NAME.sig` beside the file, with its key) and **checks a signature** (a right click on a file with a
    `.sig`/`.asc` beside it, or a signed `.gpg`: who signed it, the fingerprint as SHARDS draws it, and whether that key
    is trusted, expired or revoked), and **locks for someone else** with their public key: Lock for… lists the public
    keys gpg knows (SHARDS), several at once, the user's own always among them so they can open it too; importing
    someone's key (a file or the clipboard) is part of it. Kleopatra is then not needed for these. Tests on a GNUPGHOME
    of their own only.
    Done 2026-12-05 (`scripts/locket-files.sh`, the one implementation; `services/Locket.qml`; SHARDS in the panel):
    a right click on a file in the launcher's results and in Nemo (four actions, installed with NOX's) offers Lock
    with LOCKET, Lock for…, Lock with a password, Sign, and on a `.gpg` Unlock, and Check signature; the outcome
    comes as a notification. Nothing is overwritten: a taken name gets " (2)". LOCKET's key is made only by MAKE
    LOCKET'S KEY in SHARDS (locking without one opens that page and locks nothing); Lock for… shows the public
    keys there to pick from, yours always among them; a key is imported from a file or the clipboard.
    A check's answer has a section of its own in SHARDS (SIGNATURE CHECKED): the signer's shard, drawn from the
    fingerprint as every key's is, the name, the trust, and in red what is wrong when something is.
    `tests/test_locket_files.py`, `tests/locket_files_panel.py` (keyrings of the tests' own). Not done: the desktop
    icons (they are folders: gpg locks files), keeping
    the passphrase in the keyring (pinentry's own tick box does it), and a try with the real pinentry.
    **LOCKET a program of its own, 2026-12-22** (the user: "zainstaluj locketa i podepnij go zamiast starego panelu"):
    ~/Projects/locket (C++20, Qt 6; a KeePass-format vault, one-time codes, keys, files, the oracle, and the Secret
    Service when the user switches it on), carried as `vendor/locket` (`scripts/vendor-locket.sh`), built as
    `bin/zoria-locket`. The LOCKET panel, its shortcut and `ipc locket open/page` open it; Lock for… opens its Files page
    with the file, and locking without a key its Keys page. The old panel and SHARDS are out of the tree (copies in
    `.work/removed-locket-panel`). Still the shell's: the launcher's `*`, the files' right click
    (`scripts/locket-files.sh`, which finds the key made in either place) and `/zoria/locket`. `*` finds LOCKET's vault
    only once LOCKET serves the Secret Service. `config.locketLength`, `locketSymbols` and `locketWarnDays` are kept,
    and only the IPC uses them now.


### Added by the user, 2026-12-05 (before the very late ones)

27. **Files over the LAN, and a drive of the user's own.** A light C++ program to send files to another machine on
    the same network (found on the network by itself, a right click on a file sends it, a notice to accept on the
    other side). On top of it, certainly: a cloud drive served over the LAN from the user's own machine (folders
    shared to the user's other computers and phone, nothing on anyone else's servers). Either written for ReviSH or
    a wrapper around an existing tool (a phone link like KDE Connect's protocol), decided when it is built.
    Decided 2026-12-05 (the user): a light program of ReviSH's own, named **RAVEN** (Rapid, Autonomous, Verified
    Exchange over Networks; PRESETS D47). The first half is built: `bin/revish-raven` (tools/apps/raven.cpp, Qt Core
    and Network), `services/Raven.qml`, the RAVEN panel, Settings → RAVEN. Computers that run it find each other on
    their network; a right click on a file (the launcher's results, Nemo) offers Send with RAVEN… and the panel asks
    to which computer; on the other side the offer waits for ACCEPT or REFUSE. Every connection is TLS between
    certificates the computers made themselves; the first time two meet both screens show the same six digits, and
    accepting remembers the device; each file's SHA-256 is checked on arrival. What arrives goes into one folder
    (~/Downloads/RAVEN), under a bare name, never over a file. Off by default: no port is open until it is switched
    on. `tests/test_raven.py`, `tests/raven_session.py` (two of them on the loopback; nothing touched the network).
    Not done: the drive of your own over the LAN (folders shared to your other computers and the phone), an icon
    of its own (the cat with a prop), folders (files only), and a try between two real machines.
    The drive, first half, 2026-12-10 by the INDEX session (d513753): `scripts/raven-sync.sh` around Syncthing (a
    copy of its own in $XDG_STATE_HOME/revish/raven-sync, your network only: no global discovery, relays or NAT;
    deletions kept 30 days), INDEX's Drive places, offers and sharing; `tests/test_raven_sync.py` (two real copies on
    the loopback). Then the shell's side, the same day: Settings → RAVEN "the drive" (`config.ravenDrive`, off by
    default; on, the shell starts it now and at every start, off stops it; `services/RavenDrive.qml`), and in RAVEN's
    panel THE DRIVE: its state (folders, devices, who asks to join), ON/OFF, and ADD A PHONE, this computer's id as a
    QR code on white for the phone's Syncthing app to scan. `tests/raven_drive.py` (a private session; Syncthing on
    the loopback, not announced): on, running, the code made, off, stopped. Then pairing through RAVEN, no ids typed
    (the engine's side by the INDEX session, 8b0c00f): SHARE THE DRIVE beside a computer in the panel; the other side
    is asked like for a file ("NAME wants to share RAVEN's drive", the six digits the first time), and on ACCEPT each
    side's drive knows the other's (`Raven.shareDrive`, the "drive" event → `RavenDrive.pair`). In the same test: a
    second RAVEN offers, the offer accepted, it hears this computer's drive id and this one knows its own (a real
    Syncthing id). RAVEN's notifications carry its icon (the two ravens, 0b5b139). Not yet: a try between two real
    machines and a real phone; the QR code was made but not pictured.
    Folders: done 2026-12-10 by the INDEX session (4b3f2c0): sent whole, kept in their folders, never mixed into one
    that is there. In the shell: a folder that came in is named in the panel and the notification ("Received the
    folder Photos from birch"), and OPEN beside it opens that folder, a file the inbox (`Raven.openReceived`;
    `tests/raven_session.py`, a folder with a folder in it).
28. **SYSADMIN → COMPUTE: AI models and servers, and starting them** (relatively important). COMPUTE already holds
    containers and virtual machines (`services/Admin.qml`, `CatContainers`, `CatVirt`); a third part of it for the
    local models and inference servers: what is installed, start and stop, what each one uses (memory, GPU), which is
    serving where. NOX and anything else then use whichever is running. The same need as NOX's "finding the models
    available by itself and starting them" (item 25): built once in SYSADMIN, used by both.
    Done 2026-12-05 (`services/admin/CatModels.qml`, `services/Models.qml`; starting and finding stay NOX's, one
    implementation): COMPUTE → AI MODELS (the GGUF files here, which is serving, SET UP AND START, START, to the
    trash), AI SERVERS (address, context, process, memory, graphics memory; USE IN NOX, STOP), and, the user's
    addition, **downloading and setting up**: GET MODELS searches huggingface.co for GGUF repositories (asked only
    when SEARCH… is used), FILES lists a repository's quantisations with their sizes, DOWNLOAD fetches one into the
    models folder (curl, resumable, a .part until whole); SET UP picks llama-server's options from the graphics
    card's free memory (all layers, some, or none; the context) and stores them with the model for NOX.
    `tests/compute_models.py` (a stand-in hub and a stand-in llama-server). Not tried: a real download from
    huggingface.co, a real model's start, and the layer guess against a real model.
29. **Quick look.** Space on a selected file (desktop icons, launcher results, the file manager's action) opens an
    instant preview: PDF, image, video or text, closed again with Space or Escape, nothing opened in an application.
    Done 2026-12-05 (`scripts/quicklook.sh --probe` decides what a file is and makes the preview; `services/QuickLook.qml`,
    `modules/quicklook/`): a text's first 200 kB, a picture as it is, a PDF's page rendered by pdftoppm (← → turn
    pages), a film's frame and length (P plays it: nothing starts making sound by itself), a sound's length, a
    folder's contents, anything else its type and size. Space or Escape closes, Enter opens the file in its
    application. Reached from the launcher (Ctrl+Space on a selected file, since Space types there, and Quick look
    in its right-click menu), Nemo's right click (Quick look), and `qs ipc call quicklook open PATH`. Previews live
    in the cache, never beside the file. `tests/test_quicklook.py`, `tests/quicklook_session.py`. Not done: Space
    on the desktop's icons (they take no keys), playing a film was not tried in a session.
30. **Touchpad gestures.** Swipes for switching desktops, the overview and showing the desktop, pinch for the
    overview, on Hyprland, Wayfire and labwc as far as each allows; set in Settings → Keyboard and mouse.
    Done 2026-12-05 for Wayfire and Hyprland (Settings → Keyboard and mouse → Touchpad: on or off, three or four
    fingers): sideways the desktops (Wayfire's vswipe, Hyprland's workspace gesture), up the window overview, down
    the bare desktop, a pinch the grid of desktops. labwc has no gestures of its own (it hands them to the
    applications), so the setting says so there. Both compositors take the configuration without a complaint, in
    both of Hyprland's forms (`tests/gestures_config.py`); **no gesture itself was made**: there is no touchpad in a
    test session, so the directions and the feel wait for a real one.
31. **The last preset: a black business laptop.** The very last preset, after everything else: the aesthetic of the
    classic black business laptops of the nineties and two-thousands (matte black, a red pointing-stick dot as the one
    accent, a blue Enter, square edges, a utilitarian sans). Its name chosen like the others (an oblique word and a
    backronym, offered as choices), never the maker's or the laptop's. **Offered only on those laptops** (the user's
    call): the gallery, the welcome and TUNER show it only when the machine says it is one (DMI:
    `/sys/class/dmi/id/product_version` or `product_family`, read without root); elsewhere it does not exist.
    Done 2026-12-05, a family of its own named **ATTACHE** (A Tough, Terse, All-black Case for Honest Engineering;
    the user's pick), after a sketch the user asked to be "more polished while staying bricky": square slabs with a
    one-pixel bevel and a neutral rule, a taskbar flush with the screen's edge with words on its buttons, the
    launcher button a red dot (`Config.launcherDot`), blue only for the action that Enter would take
    (`presets/attache.json`). Its two sub-presets, the user's names: **BENTO** (titanium grey, the amber charging
    light) and **MEMO** (office putty, the light one, the green power light). Scenes by the fork: an office after
    hours, a train table at dusk, a cubicle by day. `"onlyOn": "dmi:thinkpad"` in the three files;
    `services/Settings.qml` offeredHere() reads the firmware's family and version, REVISH_DMI stands in for it.
    `tests/test_families.py`. Seen only in test sessions with that variable: this machine is not one of them.
37. **Snow on the desktop, our own** (the user's wish, 2026-12-05; in the spirit of the old X11 desktop-snow toys, none of
    their code, pictures or characters). Flakes fall over the wallpaper and behind the windows, in a click-through
    layer of their own; they settle along the tops of windows, the panel and the dock (window geometry from the
    compositor) and slide off when a window moves; a little wind now and then. Each preset draws its own flakes (pixel
    flakes on the pixel presets, soft ones on the glass ones), and the cat may ride by once in a while on something of
    its own. Off by default; on from Settings, by IPC, or by the season (December to February, if asked). Cheap: a
    capped frame rate, paused over a fullscreen window, on battery and while the screen is locked (see 36). Its name
    chosen like the others (an oblique word and a backronym, offered as choices).

    Implemented 2026-12-12. TUNER → BEHAVIOUR → Desktop snow has off (default), on and winter (December through
    February), density and an optional sled cat. IPC accepts `snow mode winter`, `snow toggle` and `snow status`.
    The click-through layer uses at most 160 flakes per output at 20 Hz. Fullscreen pauses the affected output.
    Lock, discharging and reduced motion suspend all outputs. The shell reports its own panel and dock edges.
    Wayfire and Hyprland also supply window edges. On labwc only shell edges are available.
    Tested with `tests/desktop/tst_Snow.qml` and an offscreen Quickshell. Live compositor checks remain open.
    Name candidates are RIME (Retro Interface Meteorological Effects) and VEIL (Variable Environmental Interface Layer).

38. **Improve ReviSH screenshot capture and previews.** Use the existing grim/slurp helper to capture the full
    screen or a selected region on Wayfire, Hyprland and labwc. Let the user save the capture to a file or copy it
    to the clipboard. Cancelling a selection should preserve the clipboard and leave no partial screenshot.
    Today `scripts/screenshot.sh` hands the
    picture to `notify-send -i` and the card shows it as a 48 px square icon (`NotificationCard.qml`, monochrome unless
    colour images are on). Instead: a real thumbnail, wide and in its own proportions, under the text of a screenshot's
    notification, in the popup and in the history; always in colour. A click opens the picture, and the card's actions
    are open, show in folder, copy and edit (the region tool), as far as the file still exists (a cached region shot
    stays while its notification does). Any notification with an image hint of a picture (not an app icon) can get
    the same, so other screenshot tools benefit too. On Wayfire, Hyprland and labwc, verify the flow with the
    existing grim/slurp capture helper, from selecting a region through opening its preview. Show “Saved” only
    after the PNG reaches the chosen destination, and report a failed save with the destination path.

    Done 2026-12-09: the capture half was in already (a cancelled selection leaves no file and the clipboard as it
    was; "saved" only once the PNG is where it should be). The notice now shows the picture itself: wide, in its own
    proportions and always in colour, under the text, in the popup and in the history; a click opens it, and OPEN,
    SHOW IN FOLDER and COPY sit under it while the file is there (`modules/notifications/NotificationCard.qml`,
    `services/Notifs.qml` pictureOf / sideOf). Any notice whose icon or image is a picture's file gets the same. An
    icon name nothing has a picture for shows nothing instead of the toolkit's chequers, and the shell no longer
    logs a failed icon for every screenshot. `tests/notification_picture.py`.

    2026-12-12. EDIT in the popup and history opens the picture in Swappy, Satty, Krita, GIMP or Pinta, in that
    order. The helper checks the file at click time and reports missing pictures or editors. Tested the handoff
    with stand-ins in `tests/test_edit_picture.py` and the thumbnail offscreen. Live capture through editing
    still needs a Wayland session.

39. **Return to SDDM after Log Out.** When SDDM starts a ReviSH session, choosing Log Out should end that
    session and bring back the SDDM greeter on the same seat. Verify on Wayfire, Hyprland and labwc that the user
    can select a session and log in again.
    Done 2026-12-10 by the SHELLAC session (a5b34d0): Log Out on Wayfire did nothing when SDDM started it (the
    shell had no XDG_SESSION_ID: `loginctl terminate-session ""`); now `${XDG_SESSION_ID:-auto}` (logind's auto is the
    user's graphical session; checked read-only: the SDDM one). `tests/test_logout.py` (a stand-in loginctl). labwc and
    Hyprland unchanged (the compositor exits). Not tried for real: it would log you out; try Log Out once.

    2026-12-12. Native logout now goes through `scripts/logout.sh`. Wayfire resolves the calling login
    through logind and checks it against XDG_SESSION_ID when present. Hyprland and labwc ask their own
    compositor to exit. The supervisor follows the original Wayland socket and stops on termination signals.
    A second login using the same display name can start immediately. Children no longer inherit the
    supervisor lock. `tests/test_session_logout.py` exercises dispatch with stubs and supervisor shutdown.
    Still open for all three backends: log out to a real SDDM greeter, select a session and log back in.

40. **INDEX, the native Qt 6 file manager** (Inventory, Navigation, Deletion, EXtraction; the user's name, 2026-12-09; the
    program stays `revish-files`; its icon is a hare with a folder, the user's call). Open folders from desktop icons and launcher results in the same file manager.
    Follow the active ReviSH preset, icon theme and UI scale live (`app-theme.json`). Support Places sidebar, list and icon-grid views,
    keyboard navigation, copy, cut/move, rename and Freedesktop Trash (including restore and empty trash). Integrate archive workflows
    with `Ark` (open in Ark, extract here, compress selection, with `bsdtar`/`unzip`/`tar` fallbacks). `Space` opens the selection in Quick Look.
    Its context menu passes the selected files directly to RAVEN for sharing, LOCKET for encryption/signing and NOX for attachments/summaries.
    Keep the existing file-manager choice in Settings.

41. **Fix application icons and their fallbacks.** Check the same app in the launcher, dock, taskbar and on the
    desktop. In theme mode, resolve its desktop entry’s `Icon=` value as a theme name or an absolute path.
    For a missing theme icon, try inherited themes. If the image is missing or unreadable, show a legible tile
    with the app’s initials. Verify named icons, absolute paths and missing icons before and after a theme switch
    in TUNER, including mono mode, so a failed lookup never leaves an empty slot or the previous app’s icon.

    2026-12-09 (the user: the icon set installed and the fallbacks, at the least). Checked in a private session: a
    missing name, a missing path, a file that is no picture and an entry with no icon all get the tile with the
    application's initials, in the theme style and the mono one. Fixed: under a monochrome icon theme the icons it
    lacks (B.LAIR_QT, HOARD: a full plate with the picture inside) were tinted whole into blocks of ink; they get
    their plate masks now, as in the mono style, also when the entry names its icon by a whole path. With no theme
    chosen, one that is named but not installed is passed over, and without a full colour set the two sets the
    installer brings (assets/icon-themes) are used and known to be monochrome. `tests/test_icon_default.py`.
42. ~~**Polish Nemo typography.**~~ Closed 2026-12-09: only our own file manager is maintained. Review the font family, size and weight in the sidebar, path bar, file list and
    icon captions together. Check long filenames and Polish characters at normal and fractional display scales.
43. ~~**Improve Dolphin's appearance.**~~ Closed 2026-12-09: only our own file manager is maintained. Carry the active ReviSH palette and icons through the toolbar, sidebar and
    file view. Check selected, hovered and inactive items against both light and dark preset backgrounds.
44. **Choose and crop an account picture in INDEX.** Clicking the account photo opens INDEX with image previews.
    Select an image, adjust the square crop and preview the result inside INDEX before applying it. Save the cropped avatar
    separately so the original image stays intact. Cancelling either step keeps the current photo.
    Done 2026-12-10 (the user: the crop when the picture is chosen from the launcher, CONTROL and Settings; raised to
    a priority). Every way of choosing a picture now goes through one crop (`modules/help/AvatarCrop.qml`,
    `services/Avatar.qml`): the picture lies under a square window with the disc drawn on it; drag it, turn the wheel,
    use the slider or the keys (arrows, + and -, 0 to put it back), see it at three sizes beside it, then USE THIS or
    CANCEL (Enter, Esc). The framed square is kept as the shell's own 512 px copy (`scripts/avatar.sh crop`,
    `revish-imaging crop`); the original is never changed; cancelling either step keeps the picture you had. A picture
    that is not square is no longer squeezed into the disc. Also fixed: the file dialog's own warnings were shown as
    a message under your name in CONTROL. `tests/test_avatar.py`, `tests/avatar_crop.py` (a private session, the
    keyboard). The file dialog is still the desktop's (kdialog, zenity), not INDEX; dragging with the pointer was
    not tried in a test.
    Then INDEX became a chooser (the INDEX session, f5a1621: `revish-files START --choose picture|file|folder`), and
    the picture, file and folder pickers ask it first (`scripts/avatar.sh pick`, `pick-file.sh`, `pick-folder.sh`;
    kdialog and zenity only without INDEX). Not yet opened from the shell in a test session.
45. **Fix Previous and Next click feedback in CONTROL and TAPEDECK.** Show the pressed state while the button is
    held, clear it on release or cancellation, and perform one track change per completed click. Check repeated
    clicks and dragging the pointer off the button before releasing.
    Changed 2026-12-10, not yet seen with a pointer (the test sessions have none): every button keeps its pressed
    look for a moment after a click, so a quick click shows; Previous and Next no longer dim under the pointer while
    the player changes the track (it takes back "can go next" for that moment), and a second click then is not lost
    (`Media.changing`). One change per completed click and no change when the pointer leaves before release were
    already so in `components/Btn.qml`. To check by hand: repeated clicks, dragging off.
    The user, 2026-12-10: checked with the pointer, fine.
46. **Keep the song clock in sync on replay.** Resync elapsed time and the seek bar with the player's reported
    position even when the artist, title and track ID stay the same. Check restarting halfway through a song,
    repeat-one at the end and seeking backwards in both CONTROL and TAPEDECK.
    Fixed 2026-12-10. The clock did not follow a song that started over, was rewound or wrapped at its end
    without the player announcing it: the position the shell read is worked out from the last change the player
    announced, so the clock ran on (past the song's length on repeat-one). `services/Media.qml` now asks the
    player itself on the bus every two seconds while it plays and moves the clock when the two differ by more than
    a second; a restart found this way counts as a new play (STRATA). CONTROL and TAPEDECK both show this one
    clock. `tests/media_clock.py` (a stub player with a running clock, one song whose title and id never change):
    restarted halfway without a word, rewound without a word, sought forwards and backwards from the shell,
    repeat-one at the end. Not seen: with a real player and a real pointer on the seek bar.
47. **Show the full “What played” history in STRATA.** For the selected day, show each play in order with artist,
    title and playback times, including consecutive plays of the same track. Verify that shorter plays are kept,
    that the whole list is reachable and that reopening a past day restores it. Respect the music logging setting.
    Looked at 2026-12-10, after the clock fix of item 46 (a silent start-over is now seen at all).
    `tests/strata_plays.py`, a private session with a stub player and one song whose title and id never change:
    started over it is a second play and a third, in order, each with its own times, the short one kept; with
    music logging off the next play is not written; the day's file holds the same list and the day shown again
    brings it back. (How a kept day is listed and forgotten play by play: `tests/strata_panel.py`.) A limit that
    stays: the journal looks every 30 seconds, so two start-overs inside one such stretch are one play.
48. **Fix the COLOR/MONO switch in TAPEDECK.** Switching modes should immediately change the displayed cover
    between its original colours and monochrome. Verify with a colourful cover and again after skipping a track.
    Looked at 2026-12-10 in a private session (`tests/media_cover.py`): the switch does what it says. A strongly
    coloured cover loses its colour the moment MONO is set, the next track's cover comes up without colour too,
    and COLOR brings it back. The switch now lives in `Media.colorArt` (it was the panel's own), and TAPEDECK's
    process answers `app cover color|mono` for the test (TAPEDECK is a hosted panel, a process of its own). Found
    and fixed on the way: the "no cover" note was drawn over a cover the shell had found itself beside the file.
    Not seen: the button under a real pointer (the test sets the switch, it does not click).
49. **Expand zaiacfs and its integration tests.** Extend the desktop filesystem and fish CLI together. Expose the
    launcher’s panel list and pinned applications so scripts can inspect the same state the desktop displays. Start with
    stable window IDs so a saved path keeps addressing the same window as others open or close. Test real FUSE
    reads and writes in a private desktop session, verify the resulting desktop action, and cover focus changes,
    custom mount paths, daemon restarts, ~~namespace views~~ and CLI errors. Report skipped live tests explicitly.
    ~~Named namespaces (`nox`, `minimal`, `airgap`).~~ Struck by the user, 2026-12-09: not to be extended or
    tested further; the code that exists stays as it is.
    The user, 2026-12-10: zaiacfs is to be worked on further anyway.
    2026-12-12: fish follows the installed CLI link even for a checkout outside the default locations.
    CLI and completions honour custom mounts. Added read-only `zaiac doctor`, scoped fish sync and
    regression tests in `tests/test_zaiac_cli.py` and `tests/test_sync_live.py`.

50. **Open Trash in the file manager from the SLAB WORKSPACE dock.** The Trash button currently passes
    `trash:///` to `xdg-open`, which can launch a web browser. Open the configured file manager's Trash view
    directly. Verify with Nemo and Dolphin that a click shows deleted files even when a web browser is the
    default URL handler.
    Done (it already was, in `scripts/open-folder.sh` through `Icons.openFolder`); 2026-12-10 checked by behaviour in
    `tests/test_open_trash.py` (b0f0b5d): stand-in file managers and xdg-open on a PATH of their own; nemo, thunar and
    nautilus get trash:///, dolphin trash:/, a missing one falls back to one that is installed, an unknown one gets
    ~/.local/share/Trash/files, "system" asks gio; xdg-open is never called. Not done: a real Nemo or Dolphin window
    with a browser as the default handler (it would open a window).

51. **Give LOOKING GLASS its own application launcher (`looking-glass`).** Open it with the usual launcher shortcut and menu
    button. Carry the family's surrealist visual style (warped chessboard trim, pocket-watch dial, playing-card suit tabs
    `♠ ♥ ♦ ♣`, tarot/card application tiles and side curio preview card) through search results, categories, actions and
    keyboard selection in LOOKING GLASS, TEA PARTY and RED COURT.
    Done earlier: the `looking-glass` launcher style (`modules/launcher/LookingGlassLauncher.qml`), opened by the usual
    shortcut and button in the LOOKING GLASS family (closed 2026-12-10 on review).
52. **Open the calendar directly below the clock and date.** Anchor the popup to the visible clock/date panel
    on the monitor where it was opened. Keep it aligned after changing preset, panel layout or display scale.
    Verify the position on each monitor with the clock in different places along the bar.

    Looked at 2026-12-10 (`tests/calendar_place.py`, private Wayfire sessions, the clock clicked with a real
    pointer): the calendar hangs from the clock that is shown. Clock at the end of a bottom bar (STANDARD): the
    calendar is above the bar with the clock inside its width; clock in the middle of a top bar (LOOKING GLASS):
    centred under it; the same bar moved to the top: below it. The bar now answers where its clock is
    (`bar anchor calendar`), which is what the test measures against. Not covered: a second monitor and a display
    scale other than 1 (the popup is anchored to the clock's own item on the bar of the screen clicked, so nothing
    in it is per screen, but neither was seen).

53. **Ship a ReviSH profile for interactive fish sessions.** Offer it in the installer alongside the existing
    preset-aware prompt and zaiac completions. Use `eza` for interactive `ls` when available, with `ll` for a
    long listing and `la` to include hidden files. Fall back to the system `ls` when eza is absent. Load the
    profile separately from the user's `config.fish`, respect existing aliases, and leave scripts and other
    non-interactive sessions alone. Verify enabling and removing it with an existing user configuration.

    Done 2026-12-10: `integrations/fish/conf.d/revish-profile.fish`, a file of its own in fish's conf.d beside
    the prompt colours and the zaiac commands; the user's `config.fish` is never opened. Interactive shells only.
    With eza there: `ls` (directories first, icons where the terminal has them), `ll` (long), `la` (long, hidden
    too); without eza nothing is defined and the three stay the system's. A name the user already has (a function
    of their own, an abbreviation, an alias in config.fish) is left to them. Off without removing:
    `set -U revish_fish_profile off`. The installer puts it in with the rest of the fish side and says so;
    `--no-fish-profile` leaves it out and takes an installed one away, `--uninstall` removes it; eza is listed
    among the optional programs. `tests/test_fish_profile.py` (homes of their own, a stand-in eza): all of the
    above, and install / leave out / remove beside an existing configuration. **The user, 2026-12-10: the
    shortcuts people know from other desktops as well.** Added, each only where its program is installed and the
    name is free (not a function, abbreviation or program of the user's): `lt` `lta` `l.` (eza), `...` `....`
    `.....`, `ff` (fzf, with a look inside), `open`, `backup`, `compress` / `decompress` / `tarnow` / `untar`,
    `g` `gcm` `gcam` `gcad`, `psmem` `psmem10`, `jctl`, the pacman ones (`update`, `cleanup`, `big`, `gitpkg`,
    `rip`), and `!!` / `!$` at the prompt. `set -U revish_fish_extras off` keeps ls, ll and la only. Left out on
    purpose: anything that replaces a program's own name (cat, cd, grep). Not there: a question of its own
    in install.sh's pages (it is on unless the option says otherwise). Not installed into the user's own fish by
    this work: the next `./install.sh` does that.

54. **Richer multi-pane launchers (at least two new elaborate launcher styles).** Alongside the surrealist
    `looking-glass` curio-salon launcher (item 51), add at least one more general-purpose power-user launcher
    (`command-center`, plus an optional `atelier` / bento-deck mode) selectable in Settings (`config.launcherStyle`):
    a three-zone workbench with a quick-mode & pinned-apps rail (`Apps`, `Windows`, `Files`, `Commands >`, `Clipboard ;`,
    `LOCKET *`, `NOX ?`), fuzzy ranked results / categorized grid in the centre, and a live right-hand Inspector & Action
    pane (app desktop actions, running windows of that app with focus/close, file metadata + Quick Look / NOX / LOCKET /
    RAVEN actions, live calculator conversions, and quick system vitals).
    The user, 2026-12-10: probably there already, and they look clean; nothing more asked.

55. **Polish and deepen the LOOKING GLASS surrealist preset family.** Elevate `LOOKING GLASS`, `TEA PARTY` and `RED COURT`
    with their dedicated `looking-glass` launcher by default, double-rimmed gilded mirror borders and playing-card suit
    workspace markers (`♠ ♥ ♦ ♣`), refined pocket-watch bar ornament with hands and dial ticks, richer surrealist details
    in the pixel-art garden scenes, and contrast-verified typography across bars, cards, notifications and window frames.
    The user, 2026-12-10: the family is polished; closed.

## Independent applications and desktop companion

56. **Separate the applications from the desktop shell.** Keep session UI, window switching and the launcher in
    the shell. Give each application its own launch entry, settings, data ownership and tests. Start with GRINDER
    and STRATA. GLOAM and DRAGNET already have Qt executables. STRATA runs through `app.qml` and the shell owns
    its journal recorder. Move recording into a single optional service that also works with STRATA on its own.
    Test opening each application from the desktop menu with the shell stopped, restarting the shell while the
    app has unsaved work, and closing or crashing an app while the desktop stays usable. Share theme and file
    actions through optional integration points. Keep existing projects and journal entries readable.
    The user, 2026-12-10: not necessarily now (56 and 57).

57. **Give the applications complete window frames.** Start with GLOAM and DRAGNET, then check GRINDER and
    STRATA as they become independent. Use the preset's frame in the ZAIAC session and a normal decorated window
    elsewhere. Test title, drag, edge and corner resize, minimise, maximise, restore, close and fullscreen return.
    Check Wayfire first, then Hyprland and labwc, including a display with fractional scaling.

58. **Develop GRINDER into a multitrack DAW.** Keep the section language, patterns and stem export. First make an
    arrangement editable on a timeline with tracks, clips, undo and reliable project save/reopen. Then add audio
    and MIDI recording, monitoring, mixer routing, effects and automation. Verify with a song built from a
    recorded take and a programmed part. Reopen it, edit the mix, and export the master and aligned stems.
    Closing the editor or restarting the desktop must give the musician a way to preserve the session.

59. **Develop STRATA into a full local journal with tasks and habits.** Write, edit, date, tag and search entries.
    Show the day's writing alongside the optional activity and playback history from item 47. Give tasks a due
    date, completion and a view of upcoming work. Give habits a recurrence and a dated check-in history. A past
    day's view should show what was recorded on that date. Verify edits, restart, backup and restore with real
    entries, open tasks and several weeks of check-ins.
    The user, 2026-12-10: only tasks and habits with reminders; a small piece of work, not the full journal described above.
    Done 2026-12-10 (`services/Duties.qml`, `components/StrataDuties.qml`): a checklist for the day shown, tasks
    (late ones stay until done) and habits (every day, with the run of days); the bell on a row sets an optional
    reminder typed to the minute, `+5` / `+120` (minutes from now) or `22:40`; the shell announces it once.
    Also the user's, the same day: songs are kept only when asked (SONGS: ON/OFF in the panel, off by default), and
    the applications are columns, one each, with the totals as bars. `tests/strata_duties.py`.

60. **Develop GLOAM into a media manager for local libraries and external sites.** Make browsing large folders,
    searching metadata, arranging collections and resuming playback dependable. Let the user paste a supported
    site's URL, preview the media, save its source in a collection and reopen it later. Identify supported sites
    in the UI and show when a source has gone offline. Test a mixed collection across restart and offline use,
    including access to the local items while a remote source is unavailable.

61. **Polish DRAGNET as an independent browser.** Prioritise everyday navigation, tab and session recovery,
    keyboard focus, downloads and the full window frame from item 57. Verify opening a link from another app,
    restoring a multi-tab session and finding a finished download with the desktop shell stopped.

62. **An optional pixel-art hare Tamagotchi.** Draw original hare sprites for resting, hopping and playing.
    Let the user summon or hide it and interact on their own time. It never sends notifications, steals focus or
    dies. Time away carries no penalty. Pause animation while hidden. Verify that returning after weeks away
    brings back the same healthy hare in the user's chosen visible or hidden state.

66. **HALCYON, an old Unix workstation** (PRESETS D49). First asked for as a late-nineties desktop in PROGMAN's place;
    then the user, 2026-12-10: nothing of PROGMAN in it, "full on old Unix workstation look", and not in SLAB
    WORKSPACE's manner. Its name is the user's pick (Honest, Angular, Late-nineties Chrome, Yet Open and New).
    Built 2026-12-10, from scratch: warm grey bevelled chrome on a slate root window, teal title bars, and its own
    front panel (`modules/bar/DeskPanel.qml`: a box of raised tiles in the middle of the bottom edge with the clock,
    the applications, the workspaces as named keys, the menus, the tray, LOCK and EXIT). Seen in a private Wayfire
    session. To do: two sub-presets, a pixel scene for the login screen (the fork's scenes), a cursor, a Ly look,
    the window frame checked with revish-deco, screenshot references once the user has looked.
    The user, 2026-12-10: no Ly look, SDDM instead (it has one: `assets/locks.json` "halcyon", the lab scene and a
    paper requester); the pixel scene is in (halcyon-lab); the frame was checked with revish-deco; "looks fine as it
    is". The tray is small bevelled keys in two rows (the user: it looked too modern). Left: two sub-presets (names
    to be offered), a cursor, references.
    The style code the PROGMAN family left behind was taken out on 2026-12-10 (D48): the text-mode cell grid with
    its operator and function-key rows and the dot-leader CONTROL, the program-groups, drawer and cell-menu
    launchers, the icon row, tile and function-key docks, the bar's text menus, the requester notification, pixel
    icons and phosphor. An old settings file or custom preset that names one of their values falls back to the
    default (`Settings.retiredValues`). Desktop icons stay: NOX's right click uses them.

## Very late (the user's list, 2026-12-05)

32. **Accessibility.** Text scaling, high contrast, and support for assistive technologies (screen readers through Qt's
    accessibility, keyboard-only use of every panel). Worth having, even if late.
33. **Localisation.** The whole interface translatable; first English, Polish, Russian, Danish, Japanese and Simplified
    Chinese.
34. **Updates.** The settings migrated from one release to the next (a version in the saved settings, each step a
    migration with a test).
    Done 2026-12-10 by the SHELLAC session (ba44928): settings.json carries "_version";
    `services/settingsMigrations.js` runs each step after the file's version, keeps the file as it was beside it
    (settings.v<N>.json) and writes it anew; a newer file is read as it is. Steps 1 (CDE fallbacks) and 2 (retired and
    renamed values) are the old ad-hoc ones. `tests/test_settings_migrations.py` (7). The live shell has migrated your
    file already: 105 keys equal, settings.v0.json kept.
35. **Safe mode** (relatively important among these). When the settings break the shell, the next start falls back to
    a minimal preset and says why, the broken settings kept aside to look at.
    Done 2026-12-05: the session's supervisor counts a shell that dies within 12 s of its start; after two in a row
    the next start is in safe mode (`scripts/session-common.sh`, REVISH_SAFE). The shell then puts settings.json and
    the colour pack aside (`*.broken-<time>.json`, beside where they were), comes up on its built-in defaults and
    shows why (`modules/help/SafeNotice.qml`): PUT THEM BACK AND TRY AGAIN, or GO ON WITH THE DEFAULTS.
    `tests/safe_mode.py`, `tests/test_helper.py`. Not covered: a shell that cannot load at all (a QML error after
    an update) has nothing to show the notice with.
    2026-12-12. Only failed starts count toward safe mode. A clean shell restart resets the counter.
    Each display has its own counter. Restarting for an icon theme change waits for the shell lock to clear.
36. **Power use.** Measure what the shell itself costs a laptop's battery (idle, panels open, animations) and cut it.

## Window switching (high priority)

63. **Improve the TASKS menu.** Make windows easy to distinguish by title, application and workspace, especially
    when several belong to the same app. Keep the keyboard selection stable as windows open or close. Verify that
    selecting a window on another workspace switches to it and focuses the intended window.
    Done 2026-12-09 (`modules/panels/WindowPanel.qml`): a row is the window's icon, its title, its application, the
    workspace it is on (Hyprland's IPC; Wayfire's through `revish-helper wf where-watch`, asked only while the list
    is open) and "minimised"; two windows with one title get a number; letters find a window by title or
    application. The selection is a window, not a row, so it stays put while others open and close. The window you
    are in is left out and the one you came from is first, also on Hyprland and Wayfire, where the list itself
    takes the focus (`Windows.whereYouAre()`). `tests/check_tasks.qml.py` (offscreen), `tests/tasks_switch.py`
    (private Hyprland and Wayfire: a digit on a window of another workspace goes there and focuses that window,
    two windows of one application included). labwc: as before, what the shell has seen.
    Then, the user: smaller and always in the middle. It is a layer of the shell's own now (`WindowPanel.qml`
    around `WindowList.qml`), so every compositor shows it in the centre whatever its placement policy.
64. **Verify overview support on Hyprland.** Check window overview and workspace overview separately on the
    supported Hyprland version. Test a stock session first, then any compatible overview plugin. Record the
    version, dependencies and working invocation for each view. Exercise Meta+W and Meta+G in a real session
    and verify a usable fallback when the corresponding view is unavailable.
    Looked at 2026-12-10 on **Hyprland 0.57.2** (commit 11cbc6c5, the installed build). **Stock:** it has no overview
    of windows and none of workspaces (nothing of the kind among its dispatchers). **Plugins:** the official set
    pinned for this build (hyprland-plugins d2427d4, the one `scripts/build-hyprland-plugins.sh` builds from) holds
    borders-plus-plus, csgo-vulkan-fix, hyprbars and hyprfocus; the workspace-overview plugin its README still
    names is no longer in the tree, so there is nothing compatible to build. No third-party plugin was fetched.
    **So the shell's own views are the overview there**, and they work: Super+W is TASKS (the window list of
    item 63, every workspace, a digit goes there), Super+G the grid of workspaces, Super+D the bare desktop and
    back. `tests/hypr_overview.py` (a private nested Hyprland with ReviSH's bindings loaded): each of the three is
    bound under Super and what it is bound to opens its view and closes it again. Not covered: the keyboard's own
    path (Hyprland runs no binding for a key from a test's virtual keyboard), so the keys themselves are for a real
    session. If a later Hyprland or plugin set brings an overview back, `services/KWin.qml` overview() / grid() is
    the one place to prefer it.
65. **Add a Wayland navigation preset for stacking and tiling.** In stacking mode, let the user cycle through
    overlapping windows and raise the selected one. In tiling mode, let the user focus the neighbouring tile by
    direction and move a window within the layout. Keep workspace switching and sending a window to another
    workspace consistent across both modes. Verify the bindings on Wayfire, Hyprland and labwc for the modes
    each compositor supports, and show the available shortcuts in the shell's key guide.

    Done 2026-12-10, as one table of keys for both ways of working (`assets/keys.json`), each compositor doing
    what it can with it. Already there: Alt+Tab and Alt+Shift+Tab go through the windows and raise the one chosen;
    Super+Arrows move the focus to the neighbour; Super+1..9 go to a workspace and Super+Shift+1..9 send the window
    there. Added: **Super+Ctrl+Left / Right** go to the neighbouring workspace and **with Shift** take the window
    along (Wayfire's vswitch, Hyprland's relative workspaces, labwc's own actions); **Super+Shift+Arrows** on
    Wayfire, where they did nothing, put a stacking window on the left or right half, fill the screen (Up) and give
    it its size back (Down) through the grid plugin. On Hyprland Super+Shift+Arrows move the window within the
    layout as before. The key guide (Super+/) lists them in words. `tests/nav_keys.py`: on Wayfire every key is
    pressed for real; on Hyprland each dispatcher the adapter writes is run by Hyprland (a nested Hyprland runs no
    binding for a test's keys). **The user, 2026-12-10: wrap around, and by direction as on a Plasma desktop.**
    The workspaces are a grid (the shape the grid view shows: four are 1 2 / 3 4) and **Super+Ctrl+Arrows** go to
    the neighbour on that side, **with Shift** the window comes along; at an edge the far side of the same row or
    column comes next. INPUT → "workspaces wrap around" switches that off (`workspaceWrap`, on unless set).
    **Super+Alt+Arrows** move the focus to the window on that side, next to Super+Arrows. Wayfire: vswitch's own
    bindings and its `wraparound`; Hyprland: a small function in the generated Lua file works the target out of
    the active workspace (the older hyprlang file goes by number and cannot wrap); labwc: its desktops are one
    row, so left and right only, with its own wrap. Tested on both: every edge, up and down, wrapping off and on.
    Not there: moving a tiled window by key on Wayfire (simple-tile moves with the
    pointer only), and no check on labwc (experimental; its bindings are written, not pressed).

## Launchers and desktop customisation

71. **The installer in full-screen pages.** Done 2026-12-10 (the user: "a nice TUI installer"): in a terminal `install.sh`
    asks each of its questions as one page (`revish-helper tui`, `tools/helper/tui.cpp`: the steps along the top, a list
    with what is here already marked, the entry under the bar described beside it, the keys at the foot), the software
    kinds as headings of one page, the plan as the last page with its three ways on (with sudo, without root, cancel).
    `--plain`, an answers file, `--yes` or no terminal ask in plain lines as before. `tests/test_install_pages.py`
    drives it through a pseudo-terminal with `--plan`. Not tried: a real installation from the pages (sudo, pacman).
    2026-12-12. Stage indicator, preset palette and typeface on wide screens, monochrome mode and scrollable
    plan review. A window below 60 × 16 must be resized before confirming. The shell reads TSV fields
    directly, preserving empty columns. The companion live sync shows a grouped preview and five stages.
    Use `--list` to inspect the transfer without contacting Quickshell. See `tests/test_sync_live.py`.


72. **SKY GLASS opens its folders in INDEX, if you want.** The user, 2026-12-10 (said in the INDEX session): the
    Documents, Pictures and Music entries of SKY GLASS (the launcher's right column and wherever else it links to
    those folders) open in INDEX, as a setting the user chooses: INDEX or the system's default file manager.
    INDEX's side is ready (`bin/revish-files PATH`, `scripts/open-folder.sh`).
    Done 2026-12-10: those entries (and every other place the shell opens a folder) go through one setting, now
    a choice and not a typed command: Settings → Paths → file manager: INDEX (the default), the system's default
    (what the desktop opens a folder with), or one of the known others. `scripts/open-folder.sh` "system".

73. **A review of all the launchers: redundancy and looks.** The user, 2026-12-10: go through every launcher style,
    find which duplicate each other and how each looks; merge or drop what is redundant, and bring the rest to one
    standard of finish.
    Done 2026-12-10, the four changes the review proposed (PRESETS D50): `compact` folded into `palette`
    (`launcherAnchored`), `command-center` and `atelier` one style `deck` (`launcherDeckTiles`), the unused two-list
    browser removed (the column browser is the style `columns`), and the styles named after other products renamed
    (`menu`, `grid`, `two-pane`, `columns`); old settings are read as the new values. Each style photographed in a
    private session under its new name. Still to do, the user's next wish: navigation simpler and cascading, as in
    the one-column launcher, where it suits (not in every style); show the concept first.

74. **SKY GLASS closer to its model.** The user, 2026-12-10: the glassy late-2000s desktop look it is modelled on,
    closer still, above all the bottom panel and the launcher (translucent glass with a sheen, the round start
    button, the two-column menu, the task buttons with their glow). Show the concept before it goes in.
    Begun 2026-12-10: the notification area (pictures alone, a lit glass box under the pointer, tray icons in
    colour behind a chevron, a two-line clock); the bar's sheen (a lighter upper half ending in a line); the start
    orb carries the shell's own mark; the menu's right pane has your picture in a glass frame over your name, and
    "All Programs" reads as a row with its arrow. Seen in a private session. Then: the picture is a square in its frame, the shut-down button is dark glass with white
    words (raised keys on a bevelled look), the orb's hare sits turned to the right (the user's sketch, mirrored,
    drawn anew), the menu is no taller than its panes. The start button is the user's own glass tile with the
    hare (`assets/app-icons/zaiac-glass.png`), in place of the round orb. The task buttons already frame a running program in glass (looked at with
    two terminals running).
    The user, the same day: a stronger blur under the glass, subtle reflections, window buttons with more depth.
    Done in the code: the glass looks' blur from 8 x 3 to 12 x 4; two faint reflections beside the highlight band on
    every shell glass surface; a new button style `gloss` in the Wayfire frame plugin (a lit body, a bright upper
    half, a light rim inside a dark one, a glow under the pointer) set for SKY GLASS, STARGLASS and LAGOON. The
    plugin compiles; looked at in a private session (`tests/wdeco.py`): three lit glass keys, close in red glass;
    it reaches a running Wayfire only at the next login. On Hyprland the title-bar buttons are the bar plugin's own and stay flat.

75. **ZAIAC: the new name, in stages.** The user, 2026-12-10: the shell is renamed ZAIAC (Zeitgeist of Artistic
    Interfaces and Computing; zając, the hare of its mark). "Zeitgeist is a strong word, but we offer a great deal":
    a workstation desk, a glass desktop, a dock-and-menu-bar desktop, a panel desktop, the user's own cyberpunk.
    Stage 1, done 2026-12-10: what is seen. The session entries, the login screens' title, the welcome, the
    notifications' sender, the installer's words, the README's head, the package's description.
    Stage 2: the helper's and the scripts' messages (done 2026-12-10: the setup's words, its help, the staging
    scripts' and the bug report's), the documents (PRESETS, this file), the process name.
    Stage 3: the names of things: the package, `revish-*` programs, `REVISH_*` variables, the configuration and
    state folders, with a migration of what is already on a computer. Each stage on its own, tested, never mixed.
    Stage 3 done 2026-12-18, under the name ZORIA (the other computer's line had renamed the shell ZORIA on
    2026-12-16 while this one did stage 3 as ZAIAC on 2026-12-10; the user chose the other computer's state as the
    base and the ZAIAC stage 3 was done again for zoria): `zoria-*` programs, `ZORIA_*` variables, `~/.config/zoria`,
    `~/.local/state/zoria`, `~/.local/share/zoria`, `~/.cache/zoria`, the package zoria (it replaces revish and zaiac),
    the cursors, entries, icons, Nemo actions, fish profile, SDDM theme and Wayfire frames under the new name.
    What a computer already has: `scripts/rename-to-zoria.sh` (the session start and zoria-setup run it) moves the
    folders of either earlier name and leaves links, points a revish link that led to zaiac at zoria, re-marks the
    marked parts, puts the old entries, icons, actions, fish files and colour schemes aside, and moves the shell's
    saved state to its new id (below, 189). A session started before reads `REVISH_*` and `ZAIAC_*` (the helper, the
    scripts, the shell, the Wayfire frames, SHELLAC 05600ed); never in a test (`ZORIA_TEST`), and a folder only
    inside `$HOME`, so a test that copies the real session's variables cannot reach the real configuration. Settings
    version 2 turns the old program names in pins and lists into zoria-* (`services/settingsFile.js`). `zoria` is one
    command (zoriafs's, and `zoria ipc|log|kill|list` for Quickshell's); `zaiac` and `revish` are links to it. The
    shell's runtime folder is `$XDG_RUNTIME_DIR/zoria-shell` (`…/zoria` is the desktop's mount). Tests:
    `tests/test_rename_zoria.py`, the settings step in `tests/desktop/tst_Desktop.qml`.

76. **STRATA in the rest of the desktop.** The user, 2026-12-10. Done the same day: the bar's calendar shows the
    chosen day's checklist (a click ticks a task), a ring under every day with a task still open, and OPEN IN
    STRATA takes the panel to that day (`Journal.openDay`). Worth doing next, in this order:
    - ~~the launcher~~ done 2026-12-10: `>todo call the bank 14:30`, `>todo tomorrow renew the passport` (a
      notification says it back); an open task is found by its words in the ordinary search, Enter opens its day;
    - ~~CONTROL~~ done 2026-12-10: today's open tasks and habits under the quick toggles, a click ticks one, STRATA
      opens the day (`modules/sidebar/TodayDuties.qml`; shown only while something is open);
    - ~~the lock screen and the greeting~~ done 2026-12-10: "3 things today" (`Duties.todayLine`) on GHOST's own lock
      under the date, after the date in CONTROL's greeting, and on hyprlock, which reads it from a file the shell keeps
      (`$XDG_STATE_HOME/revish/strata/today`, a `cmd` label, so it needs no shell running). Not seen locked: the
      tests never lock (no PAM);
    - ~~NOX~~ done 2026-12-10 by the SHELLAC session (d13022f): the page NOX reads with every request has today (the
      calendar's events, the tasks, the habits); `task:WORDS` is an action it may ask for only when asked to remember
      something, run after your click; both only while NOX's "in STRATA" is on. `tests/nox_today.py` (10/10);
    - ~~the calendar's own events (the .ics sources) on STRATA's checklist as read-only rows~~ done 2026-12-10: above
      the checklist, with their hours and place (`tests/strata_duties.py`, pictured). And the list written back as a
      calendar of the shell's own, `$XDG_STATE_HOME/revish/strata/tasks.ics`, for a phone or another calendar to read
      (synced by whatever syncs files): a task with a time is an event with an alarm, one without all day, a habit
      with a time repeats daily, done tasks are left out (`Duties.ics`; checked in the same test);
    - ~~HOURGLASS~~ done 2026-12-10: TIMER beside the reminder field starts a countdown named after the task (the
      minutes typed, "+40", else 25); when it runs out its minutes are noted beside the task ("25 min")
      (`Duties.startTimer`, `addSpent`; `tests/strata_duties.py`, through the IPC; the button not clicked);
    - ~~zaiacfs~~ done 2026-12-10 by the INDEX session (69378dd): `tasks/` as files, rm ticks, a line written to
      `tasks/new` adds one; `zaiac task` in fish;
    - INDEX: done 2026-12-10 by the INDEX session (325ab2c): "Remind Me of This…" in a file's menu (under More)
      asks when and puts "Look at NAME" on the checklist; the task keeps the file and a mark on its row opens it
      (`Duties.setFile`, `openFile`). Run for real in a private session by the INDEX session: six of six good
      (`tests/index_remind_session.py`); the mark that opens the file was not clicked. SCRIBE: REMIND beside RENAME puts "Look at NOTE" on today's
      checklist with the note as its file (the time is set in STRATA, with the bell); not clicked in a test.

### The user's list, 2026-12-10 (evening)

77. **zaiacfs, built out.** See 49: stable window ids, the panels and the pins as files, real FUSE tests; and 76's
    `tasks/`.
    Done 2026-12-10 by the INDEX session (69378dd, 50e7115 and a follow-up), all four parts:
    (1) a window has a number for as long as it lives, a closed window's number is not used again, and the numbers
    survive a reload of the shell (a preset switch; kept in a file beside the mount) and a restart of the daemon;
    (2) `panels/` (each with its label, glyph, hint, state and a `ctl` that opens, closes or toggles) and `pins/`
    (a file a pin: `rm` unpins, `touch` pins; `ctl` adds, removes, moves);
    (3) `tasks/` (a file an open task or habit of today: `rm` ticks it; a line into `tasks/new` adds one);
    (4) tests: `tests/test_zaiacfs.py`, 19 on real FUSE mounts (reads, writes, a daemon killed and replaced on the
    same mount, a mount path with spaces, what the daemon and the fish CLI refuse); `tests/zaiac_session.py`, a
    private session with real windows where the effect is looked for on the desktop: Wayfire 37 good, none skipped;
    labwc 36 good, one skipped and said to be (labwc does not act on a focus request); Hyprland all good after
    a fault the test found was fixed: the shell's "bring this window forward" did nothing on Hyprland for a window
    that was not minimised (Hyprland ignores the window list's request by default); it is asked by the window's
    address now (`HyprWindows.focus`), which also mends the dock, the task strip and TASKS there.
    The fish CLI has `zaiac panel`, `pins` and `task` with completions. Found and fixed on the way: asked to quit, the
    daemon stayed until the next look at a file (a shell restart left the old one behind).

78. **Find more icons and colours, as the big desktops do.** A button by the icon themes and one by the colour
    schemes that opens the freedesktop.org catalogue pages for each (see 69; check the pages before shipping).
    Done 2026-12-10: "Find more…" by the icon themes and by the colour schemes opens the community catalogue's page
    of each in your browser (both pages opened and read that day), and a button beside each opens the folder a
    download goes into (icons: unpack and Reload; schemes: save the file).
    Installing from inside the settings, the same day (the user: "daj instalowanie z poziomu ustawień"): "Find
    more…" opens the catalogue in the page itself (`modules/settings/CatalogueBrowser.qml`): cards with a picture,
    the author, the score and the size; search; best, most used, newest; INSTALL downloads the first file, checks
    it and puts the theme or the scheme where the rest live (`scripts/catalogue.sh`: a size cap, the archive listed
    before it is unpacked, paths that leave its folder refused, nothing run, only what is recognised moved in).
    `tests/test_catalogue.py` (no network: archives the test makes). The listing was seen against the real
    catalogue; a real download and install from a click was not tried.
79. **The old colours taken out.** The colour packs and palettes left from looks that no longer exist: list them,
    show the list, remove what nothing uses (kept in `.work`, as always).
    Done 2026-12-10 (the user: the unused ones out, the packs cut down to the most popular, and your own with a live
    preview): seven console palettes no look named are gone (a name with no palette is the desktop's own colours);
    the theme switch's extra packs went from twenty-two to eight (the shell's two plain ones and six community
    palettes); Settings → Colours has "Your own palettes": a small window that wears the live colours, a name to
    keep them under, the kept ones as chips to wear or forget (`modules/settings/OwnPalettes.qml`,
    `Themes.keepOwn`). What was removed is in `.work/removed-colours`. Keeping and wearing a palette of your own
    was not clicked through in a test.
80. **Slightly smaller gaps around the bars by default.** Done 2026-12-10: the default from 8 to 6, and the presets that
    floated their bar at 8 or 6 now do at 6 or 4 (a bar that sits on the edge is as it was). A setting of your own is kept.
81. **Does any combination break or look terrible outside the presets?** Mix and match walked through: every bar
    style with every surface, dock and launcher; what breaks is fixed or the combination is not offered.
    Walked through 2026-12-10 by the keys session (396bd08, `tests/mix_sweep.py`): sixty mixes on STANDARD's
    colours in one private session, every bar style with every surface style at both edges, the dock, launcher and
    control styles turning so each meets each bar; the log read for script errors and three pictures taken of each
    (desktop, launcher, CONTROL). No script errors; the launcher and CONTROL opened in every mix; nothing unreadable,
    overlapping or off the screen at thumbnail size. Fixed: the dock styles "none" and "taskstrip" still drew a dock
    under "panel+dock"; "panel edge" is shown as without effect while the bar is the desk panel. Decided by the user in the main session
    the same day and done (confirmed when asked: they stand): under the desk panel there is no dock and the arrangement is shown as without effect; the glass
    two-pane menu's left pane is dark glass with light ink on a dark palette (seen on STARGLASS). Not covered: light presets' colours, a second
    screen, other scales, the settings window, every launcher with every control style (60 of 6300 mixes).
82. **HALCYON's sub-presets.** Two of them; names offered as choices (66).
    Done 2026-12-10, the user's names: **KILN** (the user: nearer the grey-chrome hobby desktop of the late nineties
    than the workstation's front panel: fired-clay chrome, brick title bars with the buttons at the right, a taskbar
    along the bottom whose start button and open windows are raised keys, the clock in a well, a two-pane menu at
    its corner) and **VERDIGRIS** (HALCYON's own desk in grey-green chrome with brass title bars). Both have their
    frames, toolkit schemes and login look; both use HALCYON's lab scene until they have scenes of their own. Seen in
    a private session. Then, after the user showed the model and said its launcher is "very simple indeed": KILN's
    start key opens the plain menu, a new launcher style `cascade` (`modules/launcher/CascadeMenu.qml`): one box of
    rows (About, the kinds of programs, Looks, Settings, Help, Run…, Exit…), a second box beside it with the programs
    of the kind under the bar; no field, no path line; a letter typed goes to the ordinary search. Driven by the
    keyboard in a private session (the second box, Looks, typing); hovering and clicking were not tried.
    Left: title bars without the model's stripes; no scenes or cursors of their own.
83. **Super+Arrows move windows on Wayfire** (to the half, the neighbouring screen or workspace, as on Hyprland).
    Done 2026-12-10 by the keys session (b388388): where windows stack, Super+Left/Right put the window on that
    half, Up fills the screen, Down gives its size back; focus by direction is Super+Alt+Arrows there. Where
    windows tile, Super+Arrows stay the focus (a tiled window can not be moved by key). To the neighbouring
    workspace is Super+Ctrl+Shift+Arrows. `tests/nav_keys.py wayfire`, real key presses. Not done: to the
    neighbouring screen (no key yet).
84. **The niche settings looked at and made simple.** For example choosing the keyboard layout: picked, not typed.
    Begun 2026-12-10: the keyboard layouts are picked by name (`modules/settings/KeyboardLayouts.qml`: chosen ones as
    chips to reorder, a click for a layout's variants, every layout the system knows found by typing), and the
    layout switch reads "Alt + Shift", not its xkb option. Then, the same day: the file manager is a choice (72); every
    folder setting has "Choose…" (the desktop's folder dialog, `scripts/pick-folder.sh`); the clock and date
    formats and the terminal have their usual answers as one click each (a format shows what it gives now); the
    path of your picture is no longer a row (it is chosen by a click on the picture). The calendars are a list: each a chip to take
    out, more added with "Add a file…" or "Add a folder…". Still typed: the workspace names, NOX's server
    settings, the words on the launcher button (words are typed; that is what they are).
    Closed 2026-12-10: what is left typed is words or addresses (names, a server's address, its options), which
    have no list to pick from.
85. **SHELLAC's Now Playing closer to the big-cover players**: the cover large, the title and artist beside it,
    the queue under it.
    Done 2026-12-10 to the sketch the user said yes to: the cover large on the left; beside it the album and
    year, the title large, the artist, the levels, and the seek bar and the buttons themselves (they move there
    from the playing bar, which is put away while this view is up, and back with it); under them, across the
    window, the queue from the next song on: number, a small cover, title, artist, time, and a head line that
    counts the songs and their time. A double click plays from that row. `shellac --now-check` and its test: the
    view put up, away and up again. Seen offscreen only. Not there: reordering the queue by dragging, a rating
    beside the buttons.
86. **A few radio stations in SHELLAC that send FLAC, good jazz among them.** Checked to play before they ship.
    Done 2026-12-10 (SHELLAC db1399b, vendored). Ten stations come with SHELLAC, all lossless: two jazz (a hi-fi
    maker's jazz stream and the Czech public radio's jazz channel), four mixes of a listener-supported station,
    two more of the hi-fi maker's (its radio and its classical), and the Czech classical and culture channels.
    Each was played through SHELLAC itself on that day (`shellac --stream-check URL`: it plays, sound comes, the
    stream is FLAC at 44.1 or 48 kHz); `SHELLAC_NET=1` runs that check for all of them in SHELLAC's tests. They
    are offered once: written into the user's list at the first start, a removed one stays away, and a later
    version can bring a new one. Nothing is fetched from a station until it is played. Not heard: through a real
    sound card (the check plays into none).
    The same day, by the SHELLAC session (37bd534, carried in with fd159d7): an album added again (the same folder
    through a link, or a folder inside one already read) shows once; Add a folder refuses one already covered, and a
    folder holding listed ones takes their place. The user's list had their Music folder twice, once through a link.
87. **INDEX's compress window a little larger.** Done 2026-12-10 by the INDEX session (818af53): a dialog kind of its own, 620x210 at
    least.
88. **SONAR's look: the points further apart.** Done 2026-12-10: the radar grows with the panel, a program's wedge is as wide as it
    has hosts, and two points that would touch are moved apart along their bearing (`SonarRadar.qml`). Seen on the
    test's seven hosts; not on a busy real network.
89. **An easier look through "What played".**
    Done 2026-12-10 to the sketch the user said yes to. LOOK THROUGH under WHAT PLAYED puts the list up in the
    place of the day's hours, at the pane's whole height (it was four rows): IN ORDER, every play with the hour
    lines between them, when it began, song, artist, how long, "again" on a song played straight after itself,
    and the cross that forgets that one play; BY SONG, each song once with how often and how long, the most
    played first; BY ARTIST, the same by artist with the number of songs; a field to find a song or an artist
    by in any of the three (Esc empties it, then goes back to the day). The head line counts the plays and
    their time, in the small list too. `components/StrataPlays.qml`, the rows from `Journal.playRows`;
    `tests/strata_look.py` (a private session, a day of nine plays in three hours: the three ways, finding, and
    pictures in tests/out). Not seen: with a real pointer.
90. **The shell's own programs still opened another file manager.** Done 2026-12-10: INDEX is the default
    (`Config.fileManager`, `scripts/open-folder.sh`, `services/Icons.qml`); a setting that names another is kept.

### The user's list, 2026-12-10 (night)

Numbered 91-98 when written; the other computer's line had taken those numbers, so they are 191-198 here
(code and commits from 2026-12-10 that say ROADMAP 91-98 mean these).

191. **Window buttons with depth.** Minimise, maximise and close are too flat next to the rest of the interface, in
    every look, not only SKY GLASS (74's `gloss` style is the first step; the frames' other button styles and
    Hyprland's title buttons follow).
    Done 2026-12-10 for the glass looks, where the line came from (SKY GLASS, STARGLASS, LAGOON): the `gloss` buttons,
    seen in a private Wayfire session. The other looks keep their own buttons (bevelled boxes, circles), drawn to
    match their surfaces; Hyprland's title buttons are still flat.
192. **A gentle blur under the start menu** where the look has glass, so its text reads over a busy wallpaper.
    Done 2026-12-10 on Wayfire. Its blur rule joined the names with "or", which Wayfire reads as the first name
    only: nothing but the taskbar was ever blurred. Now "|", and the full-screen windows (the launcher, the admin
    panel, CONTROL's preferences, now "revish-prefs") are out of the rule, since Wayfire blurs a whole surface; the
    glass start menu puts `components/GlassUnder.qml` under itself instead, a surface of its shape carrying the
    glass's tint (Wayfire shows the blur in proportion to the surface's alpha). Seen over a striped wallpaper.
193. **An empty start menu stays small.** With only three pins it takes far more room than it needs: the pinned
    part grows with the pins, the menu with it.
    Done 2026-12-10: the two-pane menu is as tall as its places pane or its pins need (five rows at least, 470 at
    most): 332 with three pins (`Launcher.classicNeed`).
194. **LOOKING GLASS improved** (the launcher; what exactly to be shown as a concept first).
    Dropped 2026-12-10: the user, asked what to improve, found nothing; a line left over from earlier.
195. **Dragging files out of INDEX and the other utilities** (into other programs, onto the desktop, into
    STRATA's attachments), and a sweep for any utility where it was forgotten.
    Done 2026-12-10 for INDEX by the INDEX session (e0b54bd): files drag out of every view (the icon view too, which
    never started a drag; Search and Recent; not the Trash) as file URLs, which browsers, editors, chats and other
    file managers take, with a picture of what goes (a count when several). A drop moves on the same drive and copies
    across drives or from other programs; Shift moves, Ctrl copies; the source is always told "copy", so no program
    deletes its originals itself. Right click selects the row under it. Ctrl+Z on a move to Trash still on its way
    cancels it (waiting) or restores it once done. `test_files_features.Dragging` (7, real pointer and drop events),
    ReviewMode. Not tried: a drop into a real other program on a live desktop. The sweep: DRAGNET, NOX and RAVEN show
    no file lists to drag from; the shell's QML had no drag or drop anywhere. Then STRATA's checklist takes files:
    one dropped on a task becomes what the task is about, one dropped on the rest of the list a new task "Look at
    NAME" on that day (`Duties.droppedPath`, `addFileTask`). Not tried with a real drag yet.
196. **Dialogs in the shell's programs are too small, in every one.** A common minimum size, and each dialog
    sized to what it holds.
    Done 2026-12-10 by the INDEX session (b41e324): one size rule for the dialogs of the shell's own programs,
    `tools/apps/appdialogs.hpp`: a common least size (520x190 at the usual scale), never below what the dialog holds,
    scaled with the interface scale, never past nine tenths of the screen, given to the window manager as the least.
    INDEX's dialog kinds all grew (rename 580x190, confirm 560x210, name taken 640x280, properties 580x440, folder
    icon 620x520, picture 880x600, job details 720x440, menu 580x680, archive 680x240); the extra room goes under the
    field or above Close, not between the lines. DRAGNET holds the dialogs Qt makes for a web page (alert, confirm,
    prompt, file chooser) to the same size. NOX and RAVEN have no dialogs. `test_files_features.Dialogs` (125 % on
    2560x1440, and 1024x600), `tests/test_appdialogs.py`. Not seen on the live desktop.
197. **Avatars at a much higher resolution** wherever they are drawn (launchers, lock screen, greeter, CONTROL).
    Done 2026-12-10: the disc is still drawn six times too big, but now shrunk through a mipmapped layer
    (`components/AvatarDisc.qml`); scaled straight down, the scene took one pixel in six and the picture looked
    grainy. Seen in SKY GLASS's start menu (a private session, a detailed test picture). An Image handed to the
    canvas, scaled as it was read, drew nothing there and was dropped. The lock screen and the greeter draw their
    own pictures and were not looked at.
99. **GHOST's icons need not be one colour.** The user, 2026-12-10: the one-colour icons not forced, colour icons and
    the system's offered beside them. Done: "Icons in one-colour presets" (`config.presetIcons`, the user's own across
    presets): As the preset says, Colour icons, System icons (also the desktop's icon theme); in Settings (Look,
    Style) and in the preset gallery under a preset that draws its icons in one colour. A switch to GHOST or a
    variant honours it; changing it applies at once. `tests/preset_icons.py` (a private session; the dock pictured
    both ways).
198. **NOX unloads the models when it is done.** The user's words: "nox po końcu użycia wywala modele+widzenie modela
    inkling czyli ollama + ollama server". After use the models leave memory, those served through Ollama included,
    and a model server NOX started is stopped. ("inkling" is not a name known in the code; read here as Ollama.)
    Done 2026-12-10 by the SHELLAC session (1f30a43). A setting under NOX, "free the model's memory after this many
    idle minutes (0: keep it)" (`config.noxUnloadAfter`, 5). After the last answer and that idle time a llama-server
    NOX started is stopped (the only way a plain server frees memory) and started again by the next request, which
    waits for it and keeps the conversation; a server NOX did not start is asked to let go where it can:
    router-mode llama-server (each loaded model unloaded, a vision model loaded through it too) and Ollama
    (keep_alive 0), through `revish-nox --unload`; a server elsewhere is refused. `tests/test_nox.py` (4 new),
    `tests/nox_unload.py` (a private session; stage nox-unload). Open: if "inkling" is a vision helper with a server
    of its own, it is not covered.
    Then Ollama, as the user said (1fcb8b6): with NOX set to Ollama's address each request first asks whether it
    runs; your own (a system service) is only used and, when idle, asked to unload every model (vision ones too), never
    stopped. Not running, NOX starts `ollama serve`, the request waits, and after the idle minutes NOX stops it; the
    next request starts it again. The panel's model list has an "Ollama · not running · START" row. Fixed on the way:
    changing NOX's server in Settings did not reach the running engine; commands given while it restarts are queued.
    `tests/nox_unload.py` has the Ollama parts (a stand-in ollama; yours untouched).

67. **Improve the Panels section in every launcher.** Use the same panel names and actions across launcher
    styles. Make the list easy to find, search and navigate with the keyboard. Clicking an entry or pressing
    Enter opens the selected panel and brings it forward if it is already open.
    Done 2026-12-10: every launcher brings a picked panel forward (`Panels.bring`: open, or back from minimised;
    never closes, which they did before), the ordinary search finds panels by name, short name or purpose, and the
    command-centre launcher's panel rows have their names again (they read fields that did not exist).
    `tests/launcher_panels.py` (the keyboard).
68. **Preserve pins across preset changes.** Store the user's pins and their order independently of visual
    presets. Test pinning two apps, switching to a different launcher style, unpinning one there and switching
    back. The remaining pin and its position relative to other pins should survive a shell restart.
    Done 2026-12-10: the pins were not marked as the user's own, so every preset switch reset them (the user lost
    theirs that way). `dockPins` is `noPreset` now. `tests/pins_keep.py`.
69. **Browse icon themes and colour schemes from TUNER.** Add separate discovery actions for icons and colours,
    as in KDE. Check the requested freedesktop.org destination and the community catalogue links before shipping
    so each action opens a page where the user can actually browse the corresponding themes.
    Done by 78 (the catalogue and installing from Settings); closed 2026-12-10 on review.
70. **Add right-click actions to launcher entries and desktop shortcuts.** From an application entry, offer
    Pin/Unpin, Add desktop shortcut and Change icon. On an existing shortcut, offer Change icon and Restore
    default icon. Store overrides per user and keep shortcuts tied to the same application after a preset change.
    Done 2026-12-10 for the launcher's search results, the LOOKING GLASS launcher and the desktop (`Icons.appMenu`,
    `Config.desktopShortcuts`, `Config.iconOverrides`, both the user's own across presets); the picture is chosen in
    the file dialog. `tests/app_actions.py` (through the IPC). Then every style's application tiles and rows got
    the same menu (the menu and grid tiles, the two-pane rows and its All Programs, the plain menu's second box);
    the menu was opened by a real right click on a tile in a private Wayfire session.

## 2026-12-11

91. **Fit the ATTACHE panel to the screen.** The integrated workstation panel limits the media title,
    shares the remaining width among tasks and scales the controls when the tray leaves too little room.
    The minimum tile size keeps icons usable. Scroll or drag the task strip if even the icons cannot fit.
92. **Drop names when crowded.** Task labels elide first, then disappear together when each button has
    less than an icon, padding and three small text ems. Widening the strip restores names only if enabled.
    Qt 6 offscreen resize test in tests/task-viewport. Live interaction still needs a desktop session.
93. **New type for ATTACHE and LOOKING GLASS.** Revised 2026-12-12. ATTACHE, BENTO and MEMO use BlexMono
    Nerd Font, including its Mono face for the terminal. LOOKING GLASS, TEA PARTY and RED COURT use
    Cormorant Garamond with Cormorant SC headings and window titles. The Arch packages are
    `ttf-ibmplex-mono-nerd` and `ttf-cormorant`. Without them the shell uses a local substitute and keeps
    the requested family in settings.json. Existing overrides stay in place unless explicitly updated.
94. **Touchpad bindings (extends 30).** TUNER → INPUT → Touchpad maps swipe up/down and pinch in/out
    separately on Wayfire and Hyprland. The defaults are overview, desktop, grid and launcher respectively.
    Horizontal swipes keep native workspace switching. Three or four fingers, individual actions off or all
    off. Tested generated Wayfire, Hyprland conf and Lua with tests/test_gestures.py. Physical gestures and
    the live reload remain unverified. labwc retains the limitation in item 30.


## 2026-12-12 · follow-up

- **29, 32 · Desktop keyboard and quick look.** Add a file or directory from a launcher's path menu.
  Once an icon has focus, use arrows, Home and End, Enter to open, Space to preview local paths, Menu
  or Shift+F10 for actions and Escape to clear selection. Removing a shortcut leaves the file alone.
  Scrolling keeps long lists accessible. Selection follows the item through volume changes.
- **12, 32, 84 · TUNER.** The font picker shows a sample of each face in a scrolling list. Search,
  move with arrows, Enter to apply. Refresh fonts after installing more. Switches, sliders and drop-downs
  expose their labels and actions to accessibility tools. Full keyboard and screen reader coverage is open.
- **34 · Versioned settings.** Existing flat settings have version zero. The first migration carries over
  the two legacy CDE preferences. The next write stores `_version` 1. This stays outside the settings schema,
  overrides and preset history. The shell blocks writes for invalid JSON or a newer format.
- **36, 41 · Idle work and icon lookup.** A visible clock requests minute precision unless its format
  shows seconds. Hidden clocks stop. Only a desktop showing volumes polls lsblk. Icon lookup skips
  duplicate size aliases, bounds recursion and serialises unique names without repeated linear searches.
  All 23,044 Papirus and 11,905 ExposeAir entries matched the original maps here. Battery impact unmeasured.
- **62 · Optional desktop hare.** TUNER → Behaviour → Desktop hare, off by default. Click to hop and open the care card,
  middle click for a carrot or right click to feed, move or hide. No focus request or notifications.
  It keeps its corner, size and visibility across presets. No timers when disabled, no idle movement
  with reduced motion and no clock or hunger to catch up on after time away.
- **Checks.** Qt 6 offscreen tests in `tests/desktop` and `tests/task-viewport`, Python tests for
  gestures, sync and icon aliases. Still to check on a running Wayland desktop are keyboard focus
  transfer, physical gestures, the two installed Cormorant faces and live reload.

## 2026-12-12 · Login and live checkout

- **1, 20 · SDDM.** TUNER → Desktop → Lock screen has preview, apply and restore. The dedicated
  installer copies the theme files before selecting it and leaves unrelated configuration intact.
  Verified ATTACHE in the Qt 6 test greeter offscreen. Activation and rollback were tested in a
  temporary tree with a stand-in sudo. System activation and a real login remain unverified.
- **71 · Sync.** Without a destination, `scripts/sync-live.py` discovers the ZAIAC checkout on the
  current Wayland display. Multiple matches require an explicit path. `--sddm` activates the login
  theme after the reload check. Tests cover display selection, ambiguity and preview-only runs.
- **71 · Installer.** The login screen section offers the SDDM package and ZAIAC theme separately.
  The plan shows the preset and system scope. `install.sh --sddm-only` changes the theme for an existing
  SDDM installation without running desktop setup. Tested through confirmation and in an isolated tree.

## 2026-12-12 · Plan 9 in userspace

95. **9P2000 for ZAIAC (49, 77).** First read-only implementation in `tools/fs/ninep.hpp`.
    The client and server exchange binary requests over a socket pair locally or standard streams.
    The desktop view selects live ZAIACFS paths. No clipboard, notes, keys or file drops in this view.
    Follow-up: `events` exposes the last 128 observed changes. `zaiac 9p watch [TOPIC]` follows new
    records with an optional filter. Covered by `tests/zaiac_events.cpp` and `tests/test_ninep.py`.
    Scoped controls with write acknowledgements shipped in 128.
    Named namespace profiles remain out of scope.
96. **Read-only drive (27).** Separate tree under `~/Public/ZAIAC`, browsable and streamable over
    an existing SSH connection. No listening port. The local binary and a separate wire client are
    tested in `tests/test_ninep.py`. SSH is simulated. Two physical machines, mounting a remote tree
    in INDEX, pairing through RAVEN and phone access remain open.
97. **Deployment (71).** `scripts/sync-live.py --fs-only` builds the filesystem binary and updates
    the filesystem sources, shell bridge, CLI and installed fish integration independently of the installer.
98. **SONAR notification controls.** Use the panel switch, TUNER notifications section, notification
    action or `zaiac sonar mute|unmute`. A separate file at `sonar/notifications` reports the setting.
    The open panel still updates. The upload threshold stays independent. Offscreen regression test
    in `tests/test_sonar_mute.py`. Include the UI changes with `scripts/sync-live.py --fs-only --sonar`.

## 2026-12-12 · Desktop terminals and visual direction

99. **Desktop terminal.** Optional layer-shell terminals per workspace, with
    free movement, resizing, transparency, click-through and a themed `lavalamp` command. No application window or task entry.
    Keep the PTY alive across workspace switches. Verify input and placement on each compositor.
100. **RELAY · approved direction.** Run an application on a second machine and interact with its
     window locally. Prototype a single application from Victus on ThinkPad. Separate execution,
     display forwarding and the user's decision to expose clipboard or files. Reuse trusted host
     configuration where possible. No unattended remote command execution.
101. **CHRONICLE · approved direction.** A local workspace timeline. Start with layout metadata and
     a preview of rectangles. Restore positions of windows that still exist, identify missing apps,
     and let the user opt into reopening them. Never silently replay commands. Screenshots optional.
102. **AETHER · approved direction.** Between paired devices, opt into clipboard, files and notifications
     independently. Start with explicit send and receive, show the peer and allow revocation. Keep
     secrets and private notifications out. Coordinate with RAVEN (27) and the drive (96).
103. **Ideas held for later.** ORACLE (selection or screen region with context for a local model)
     remains tentative. ACME moved to MIN in 138.
     WIRES was reconsidered and accepted for the roadmap. See 107.
104. **Visual direction, revised by the user.** Preview aesthetic changes in the real running desktop
     before applying them. Use actual QML components and a reversible preview. Wait for the user's
     choice. Generated images and static concept sheets do not count as desktop previews.
     - ATTACHE: show retro startup concepts first, independent of any particular laptop brand.
       Counters and drive LEDs remain undecided.
     - LOOKING GLASS: only a moon phase beside the normal clock. Leave the launcher and ornaments
       alone. Drop the floating cards, book transition and card fan.
     - SKY GLASS: keep the simple Vista / Windows 7 Aero treatment. No cursor reflections or wallpaper
       and album-art tint effects.
     - SLAB WORKSPACE: already has raised dock tiles. Check actual minimised window behaviour before
       proposing new work. Leave the existing dock alone for now.
     - All looks: interactive wallpapers, weather, minimisation animations and seasonal hares are
       welcome as optional previews. Follow reduced motion and avoid background work when disabled.
105. **Composable desktop menu.** The TUNER desktop behaviour page has switches and ordering controls
     for right-click entries, including individual panels. The desktop terminal replaces window pinning, including
     on desktop icons and the hare. Old root menu settings seed the list on load. The list survives
     preset switches. The middle-button window list is independent. Tested offscreen on both settings
     layouts. Live pointer routing on Wayfire, Hyprland and labwc still needs verification.
106. **Session-only preview.** Run `qs -p ./preview.qml` from the checkout on the desktop.
     1 POST, 2 AMBER, 3 BARS, 4 MOON. Space replays, Escape closes. No theme changes on disk.
     Boot frames are demonstrations, not diagnostics. Nothing in this preview runs during login.
107. **WIRES · first CLI in 129.** Compose a desktop event, optional conditions and an action.
     Start with the existing 9P topics, a preview of the matched event and a test action.
     Leave time schedules to cron or systemd. Avoid repeated triggers from the action's own events.

## 2026-12-12 · Desktop companions, terminal wallpaper and CLI

108. **Hare care widget.** Give the White Rabbit round cheeks, bright eyes and a
     compact care card with food, joy, grooming, sleep, age and bond.
109. **ZAIAC command audit.** Exercise each CLI family, aliases, arguments and
     errors with isolated fixtures. Verify the FUSE and Wayland paths separately.
110. **Clipboard.** Separate live contents from history previews. Support direct
     Wayland access without a mount, preserve line endings and image types, and
     test empty, oversized and unavailable selections.
111. **Dux comparison.** Compared the [Dux feature list](https://github.com/duxlabs-dev/dux-shell/blob/master/README.md#features)
     with this checkout. Candidates for later work, in priority order:
     - Image history previews and restoration for cliphist shipped in 123. CopyQ and Klipper still use text previews.
     - Read-only calendar subscriptions shipped in 124. Duties stay local.
     - Independent Qt and GTK presets shipped in 125. Keep Zed integration.
     - Offline plugin registry with pinned package contents shipped in 126.
     - Investigate native niri and Sway workspace adapters if demand warrants it.
     Existing local plugin packages and calendar files remain usable offline.
112. **Lavalamp.** Render a complete table lamp inside the terminal, with a metal
     cap and base, glass vessel and moving wax in the current preset colours.
113. **Terminal wallpaper.** Fill the usable desktop with independent, resizable
     terminal panes. Split, close and reflow without restarting neighbouring PTYs.
     Keep it opt-in per workspace and never replay shell commands on startup.

## 2026-12-12 · Visual updates

114. **Pixel-art lava lamp.** Added a rounded glass vessel, matte metal
     base and two glowing wax lobes in a limited preset palette. Tested
     terminal resizing and Ctrl+C in a PTY.
115. **Desktop hare.** Redrew the pet in three-quarter view with long
     asymmetric ears, whiskers and a shaded coat. Checked idle, hop, snack and nap poses offscreen.
116. **ZAIAC default Fastfetch.** Added a standing hare and grouped system,
     session and hardware details. Kept personal configurations first.
     Tested 80 columns and a 48-column layout with the logo disabled.
117. **Panel task display.** Added icons, icons with names and names alone.
     Preserved existing boolean preferences and tested all three modes on
     a narrow task strip offscreen.
118. **Hare care animations (62, 108, 115).** Added nibbling, ball play,
     brushing, idle sniffing and a reversible roll onto the side for sleep.
     The hare breathes slowly while asleep. Hiding it stops the timers.
     Reduced motion shows the poses without animation.
119. **Rabbit care card.** Left and right clicks share the four live meters,
     care buttons, move and hide controls. TUNER shows Desktop rabbit and
     preserves existing saved preferences.
120. **Lamp controls.** Added ten palettes alongside theme colours, five
     motions, named and numeric sizes, speed, frame rate, colour overrides
     and an optional outer glow. Checked all 55 palette and motion pairs.
121. **Pixel-art session lock.** Withdrawn. Keep the original identity scan.
122. **Ambient wallpaper details.** Animate six flames in VESPER, LANTERN and
     ASHEN, rack lights in STANDARD, WARDEN and CARBON, and three signs in
     GHOST, ABYSSAL and TUNGSTEN. Pause on battery, reduced motion, lock or
     fullscreen on that display. Tested centred cropping and paused timers.
123. **Image history (110, 111).** Added in-memory thumbnails for cliphist
     in the standard launcher, Looking Glass and Deck. Enter restores the
     original bytes and uses the MIME type detected from the payload. Tested
     PNG, JPEG, WebP, GIF, BMP and TIFF in a private history database with
     a simulated Wayland selection. Oversized files keep their labels.
124. **Calendar subscriptions (111).** TUNER accepts HTTPS and webcal feeds
     alongside local calendars. Refresh manually from the clock or TUNER,
     or choose a schedule. Keep the last valid snapshot on download errors.
     Tested subscription, offline recovery and removal with simulated feeds
     and an offscreen Quickshell session.
125. **Application presets (111).** Wayfire and Hyprland have separate Qt/KDE
     and GTK 3/4 selectors in TUNER. Each can follow the desktop again.
     Fixed choices survive desktop palette changes. Zed keeps its own switch.
     Tested all 27 built-in presets in an isolated profile.
126. **Portable plugins (111).** Added CLI export, verification and restore
     with a versioned JSON lock file and SHA-256 per file. The bundle includes
     package sources and assets for offline use. Restore skips identical
     packages and checks for conflicts before publishing. Tested changed
     content, symlinks, conflicts and a round trip without a FUSE mount.
127. **Silent shell.** Removed keyboard, panel, switch, workspace, notification
     and screenshot effects, their settings, IPC endpoint and asset generator.
     Timers, reminders, media playback and device volume controls remain.

## 2026-12-12 · ZAIACFS and WIRES first

128. **ZAIACFS controls (95).** Added 9P2000 writes to workspace, panel and
     player controls. Rwrite acknowledges delivery to the file. The shell
     reports observed state separately. The shared drive stays read-only.
129. **WIRES (107).** Local JSON rules, current workspace and preset filters,
     journal preview, explicit action test and a foreground listener. Reject
     cycles and skip old events on startup. See `examples/wires.json`.
     Still to verify on a live mount with Wayfire.
130. **After ZAIACFS and WIRES.** Profile idle work and event polling first.
     Then preview a softer typeface for LOOKING GLASS, check small labels
     and Polish text, and revisit the optional visuals in 104. Follow with
     ACME, now in the MIN editor (138).
131. **Wayfire dialogs.** Handle late parent and output assignment and repeat
     size requests during opening. Aim for 560 × 220 logical pixels plus
     the frame, respecting client limits and work area. Checked geometry
     with Wayfire headers. A live session still needs verification.
132. **WIRES inside ZAIACFS (129).** Start, inspect and stop session rules.
     Match changes after the entire state update without a polling client.
     Invalid replacements retain the prior rules. No replay or login task.

133. **WIRES per-rule controls (132), 2026-12-13.** Pause and resume a single
     rule through the CLI or `wires/ctl`. Inspect per-rule counts for sent
     actions, cooldown skips and missing target panels in `wires/status`.

134. **ZAIACFS idle work (130), 2026-12-13.** Send a full snapshot on daemon
     startup, then only changed sections together. Skip unchanged writes and
     build clipboard history only on clipboard updates. Foreground 9P watchers
     still poll every 500 ms but skip parsing unchanged journals. The shell
     retains its four-second reconciliation pass for sources without signals.

135. **LOOKING GLASS type preview (104, 130).** Mode 5 of `preview.qml` adds
     Polish type samples beside the moon clock preview. Await live comparison
     before changing the preset, title bars or inherited application fonts.
136. **ACME in SCRIBE and STRATA.** Withdrawn 2026-12-13. Keep mouse selection
     and normal editing. No ACME click handler or keyboard shortcut in either panel.
137. **Kate ACME plugin.** Withdrawn 2026-12-13. Remove the launcher and plugin
     sources without touching saved sessions. Leave Zed unchanged.
138. **MIN, 2026-12-13.** Native Qt editor with tabs, line numbers, UTF-8 file
     handling, find, optional syntax highlighting, C/C++ diagnostics, basic
     completion and definition lookup through clangd. MIN alone handles ACME
     gestures. MIN handles URLs, local previews and clipboard actions directly.
     Custom shell actions still use ZAIACFS. Verify end-to-end
     routing through a mounted desktop on Wayfire.

## Next up · 2026-12-13

139. **INDEX startup fix, 2026-12-13.** With the KDE platform theme outside
     Plasma the installed build timed out in an offscreen launch. INDEX now
     uses basic Qt integration for that combination and restores the original
     environment for child apps. Edits to MIN headers no longer rebuild INDEX.
     `tests/test_index_startup.py` opens a folder URI, captures the window
     and relaunches. Check launcher activation and Back on live Wayfire.
140. **ATTACHE components on any hardware (36).** Settings → Bar → Bar style →
     2000 bottom panel applies the layout independently of the DMI filter.
     Keep wallpaper, colours and module choices. Red dot and LEDs can be toggled
     separately. Choose ATTACHE compact menu under Dock and launcher.
141. **ATTACHE panel sizing (91–92).** Hide the absent battery LED and empty
     tray separators, fold crowded trays and adjust task icons and labels to
     the space left by visible modules. Names-only mode scrolls. Qt viewport
     tests cover shrink and recovery. Verify hotplug and scaling on Wayfire.
142. **Launcher simplification (36, 74).** ATTACHE uses single-column application
     rows and left/right category navigation. SKY GLASS has narrower panes,
     denser program rows and a bottom search field with a focus border.
     QML compiled. Live screenshots, keyboard and fractional scale checks remain
     open because the private compositor could not bind its Wayland socket.

## Editor and desktop backlog · 2026-12-13

### MIN · proposed direction

143. **MIN revisions reconciled.** Preserved both versions and brought the
     project tree, file finder, command palette, search, replacement, Markdown
     preview, Git marks, session restore and multi-language LSP into the project
     checkout. Fixed the Qt font metrics call, KF6 theme check and Ctrl+W.
     Built with and without KF6. Offscreen tests cover ACME, clangd, disk
     updates, protection of unsaved edits and restoring saved tabs. Check the
     installed build on Wayfire. Keep MIN until a new name is chosen and plan
     migration of commands, desktop IDs and saved sessions.
144. **Zed-style desktop editor and feature parity.** Aim for full parity.
     Keep a versioned checklist with a reproducible test and status for each
     feature. Start with compact tabs, a project sidebar, splits, quick file
     navigation, diagnostics, search and a restrained status bar. Audit
     multi-cursor editing, refactoring, terminal, tasks, debugging, extensions,
     remote work, collaboration and AI against the chosen reference release.
145. **Terminal UI and optional Vi editing (partial, see 162).** Build a LazyVim-inspired TUI
     sharing document state, commands, search and LSP with the GUI. Write a
     native modal engine from scratch without importing a Vi implementation.
     Keep ordinary editing available. Test Normal, Insert and Visual modes,
     counts, motions, operators, registers, repeat, undo and key conflicts
     in both front ends. Preserve ACME and the desktop middle-click menu.
146. **Git dashboard and TODO sidebar (see 167).** Ctrl+Shift+G shows
     the latest 100 commits. Activate one to inspect a diff. Ctrl+Shift+T
     shows TODO, FIXME and HACK markers in the current buffer, jumps to a
     line and offers project-wide search. Tested with a temporary Git repo.
     See 167 for working-tree status and diff navigation. See 162 for
     GitHub/GitLab account sign-in and local sign-out.
147. **Language assistance and JSON themes (see 168 and 169).** Verify automatic and manual
     completion, hover, diagnostics, go-to-definition and formatting in the
     merged editor. Add signature help, references, rename and code actions.
     Support JSON themes for UI, syntax and diagnostics with live preview,
     validation and a last-known-good fallback in GUI and TUI.
148. **Local and cloud MI (partial, see 162 and 170).** Offer local model endpoints and optional cloud
     providers for inline suggestions, chat and edits. Show which provider
     receives which files, allow cancellation and review diffs before applying.
     Test local-only operation without cloud requests.

### Desktop · implemented and pending checks

149. **A livelier rabbit.** Short walks along the bottom edge, pauses, play
     and headbanging while MPRIS reports music. No beat detection. Hover,
     care, hunger, low energy, sleep and reduced motion suspend roaming.
     Tested the dance-to-sleep transition. Check screen edges on Wayfire.
150. **SIPHON progress.** Throttle updates instead of postponing them while
     data is arriving. Show unknown totals as moving segments and reserve
     100% for success. Reset stale metrics on retry. Parser tests cover curl,
     yt-dlp and aria2. Verify live transfers and narrow panels.
151. **Launcher → SIPHON.** Pasted HTTP(S) links offer browser opening or
     “Open in SIPHON”. The latter fills the field and waits for confirmation.
     Check opening a new panel and reusing an existing one on Wayfire.
152. **Per-preset memory.** Store changed keys when switching presets. The
     active settings remain in the main settings file. “Reset preset to
     default” clears just that preset's overrides. Tests cover switching,
     serialization, pin exclusion and reset. Verify undo across shell reloads.
153. **Four-letter CLI.** All 28 public commands and their action names
     have four-letter forms. Existing names remain aliases. The dispatcher,
     `zaiac help [COMMAND]` and fish completions share one table. Tests cover
     aliases, argument preservation, 9P translation and clipboard pipelines.
     Continue aligning launcher, WIRES and ZAIACFS actions.
154. **2000 bottom panel.** New visible name, same stored style ID. Compact
     ATTACHE launcher enlarged from 426 × 446 to 444 × 464 logical pixels.
     Check long labels and fractional scaling on a live desktop.

155. **MIN project navigation and desktop actions.** Compact project header,
     file icons, right-hand explorer and a local symbol outline below the tabs.
     The ZAIAC menu connects INDEX, the terminal, ACME and Today. Verify
     terminal focus, INDEX selection and task creation in a live Wayfire session.

156. **MIN tasks and terminal.** Files, project checklists and Git history share
     one sidebar. An interactive PTY below the editor keeps running while hidden.
     Verify Wayfire shortcuts, fish prompts and display scaling in a live session.

157. **SIPHON clips.** Optional FROM and TO timestamps for video and MP3,
     duration preview, validation and distinct filenames. Local media tested.
     Check a live streaming source in the running shell.

158. **SIPHON cancellation and launcher sizing.** Keep one queue entry per
     process, stop the downloader and its children before retry, and ship
     TimeField with panel updates. Clip long URL input to its field. ATTACHE
     now uses 460 × 480 logical pixels where space permits.

159. **Shell and ZAIACFS.** Compile floating panels in an isolated Quickshell
     session. Batch signals for 150 ms from the first update, build only affected
     sections, isolate failed builders and retain four-second reconciliation.
     Keep the clipboard out of the cache. Verify idle CPU and live mounts on Wayfire.
160. **WIRES and 9P.** Cache the rendered journal until the next event. Parse
     the new tail of a rolling journal, falling back to a scan after gaps. Reuse
     condition reads within one event in foreground WIRES. Tested journal rotation,
     gaps, filters, preview and local session controls.
161. **MIN audit and visuals.** Existing GUI includes a welcome screen, commit
     calendar, native Vi editing, Ollama and Claude chat and selection edits.
     Provider calls were not exercised. GitHub username is distinct from OAuth.
     Added Vesper, Sky Glass, Grove, Porcelain, Attaché and Looking Glass with
     swatches. Tested all 13 theme switches and the painted editor background.
     For terminal UI and sign-in see 162–164. Git, LSP, JSON themes and MI
     updates are in 167–170. Editor splits and multi-cursor editing remain.
     LOOKING GLASS uses Noto Serif for body text and retains Cormorant SC headings.

162. **MIN identity, providers and terminal.** Local welcome nickname, separate
     from Git identity. GitHub and GitLab device login with profile access.
     Codex CLI, OpenAI Responses, independent Gemini Free and Paid profiles.
     Provider and OAuth tests use fixtures. Live account verification remains.
     Single-file ncursesw UI with Vi, search, diagnostics and protected saves.
     JSON palettes reload in both frontends. GUI supports a named syntax theme.
     Still open: terminal splits and full command parity. See 167–170 for
     Git staging, syntax colours and inline suggestions.

163. **MIN dashboard and TUI apps.** Welcome nickname moved to Settings.
     Renamed the assistant menu and sidebar to MI. Terminal Welcome shares
     identity, activity grid and recent files and folders with the GUI. F1
     returns to the dashboard. Ctrl+P filters project files. Use KF6 syntax
     colours when available. Register MIN or other TUI programs as individual
     Alacritty launcher entries in Settings or via `zaiac tapp`. Terminal
     splits, concurrent buffers and full command parity remain open.

164. **Standalone MIN and debugging.** Build bin/min and install the user
     command without replacing existing entries. Support min --tui, literal
     paths after --, headless help and GDB via F5 or --debug. Resume project
     indexing when the user switches roots during a scan. Tested GDB symbol
     loading, breakpoints, terminal mode and the embedded debugger alongside
     a persistent shell. Running the target still needs a ptrace-enabled host.
     A graphical variables view and breakpoint gutter remain open.
165. **MIN becomes Weles, with a Preferences window.** The editor's sources,
     program and launcher entry are Weles's now (`tools/apps/weles*.{cpp,hpp}`,
     `bin/revish-weles`, `revish-weles.desktop`, `/usr/bin/weles`), and so is
     everything the user reads. `min` stays a second name (`~/.local/bin/min`,
     `zaiac min`, `zaiac edit`, `build-apps.sh --only min`). On its first start
     Weles copies MIN's settings into `weles.conf` once (a key it already has
     wins), moves the JSON themes folder and the assistant key, and reads
     keyring entries saved under `revish-min`; `WELES_*` variables come first,
     the `MIN_*` ones still work. Live update and the installer move MIN's own
     launcher entry and `min` link over to Weles and leave edited or foreign
     ones alone. Settings → Preferences (Ctrl+,) has five pages: Editor &
     Formatting, Appearance & Themes, ZAIAC & Workspace (welcome name, GitHub
     username), Assistant & Models, Accounts & TUI Apps; the Settings menu
     keeps Theme, Syntax Theme, JSON themes and Vi Mode at hand. The
     assistant's menu is Assistant. Tested offscreen: the editor suite with the
     migration, Vi, the TUI, the TUI launcher, live update and the menu entries.
166. **Weles: scriptable shortcuts, About and Welcome.** `keys.json` gives keys
     to commands, takes them away, runs command sequences and programs (input
     from the selection or the document, output replacing, inserting, opening
     a tab, reporting or running commands), applied on every save; scripts are
     in Settings → Scripts and the palette. Prompt cards size to wrapped text
     (About was cut off) and widen for long messages. Welcome opened over a
     file returns to it with Esc, Back, Welcome again or opening the file.

167. **Weles Git sidebar and diff navigation (146).** Ctrl+Shift+G shows
     the working tree above the latest 100 commits. Staged and unstaged
     changes have separate diffs, even for the same path. New and conflicted
     files open directly. Refresh with ↻ after an external Git command.
     Enter or double-click a patch line to open its new-side line number
     in the current file. Historical lines can drift after further edits.
     Deleted files have no working-tree destination. The sidebar lists
     up to 1,000 changes and includes all changes in the counts.

168. **Weles language tools (147, GUI).** Shift+F12 finds references, F2
     renames symbols, Ctrl+Shift+Space shows the active signature and Ctrl+.
     lists text-only code actions. Validate edits across tabs before changing
     any text, reject stale revisions, and keep edits unsaved and undoable.
     Multi-file changes require confirmation and are limited to 50 files.
169. **Weles JSON themes (147, GUI and TUI).** Preview the active theme
     while typing, including syntax and per-severity diagnostic colours.
     Show validation errors and retain the last valid preview. On restart
     recover the active theme from its last valid saved copy if parsing fails.
     Cover draft undo, switching themes, live reload and restart in offscreen
     Qt and terminal tests.

170. **Weles inline MI and selection review (148, GUI).** Ctrl+K then Ctrl+J
     previews up to 2,048 UTF-16 units before an end-of-line cursor. Send
     explicitly, accept a suffix with Tab or cancel with Esc. Ctrl+K then
     Ctrl+I shows original and proposed text side by side before replacing.
     Both commands use the selected provider without chat history. Test
     request content, aborts, redirects, insertion and undo with local HTTP
     fixtures. Live cloud checks and chat attachment review remain open.

171. **INDEX and RAVEN shared drives (27, 96).** Browse a local or SSH
     ZAIACFS drive from Network → Shared drive… (Ctrl+Shift+D) or a RAVEN
     peer's context menu. Optional SSH aliases are keyed by paired fingerprints.
     Save individual files without replacing existing copies, cancel transfers
     and reveal downloaded files in INDEX. Qt tests use a real 9P server and
     simulated SSH. Still open: physical two-machine verification, a filesystem
     mount, automated pairing and phone access.

172. **Desktop file actions and INDEX → SIPHON (21, 27, 151).** Desktop
     file shortcuts reuse LOCKET's launcher actions and RAVEN's recipient
     chooser. INDEX accepts HTTP(S) links from the path bar, Ctrl+Shift+V
     or the folder menu. The download prepare IPC method fills the SIPHON
     form and leaves submission to the user. INDEX argument tests and isolated
     QML handler tests pass. Verify the full IPC path and GPG agent on Wayfire.
173. **ZAIACFS audio, timers and downloads.** `audio/`, `timers/` and
     `downloads/` sit in the mounted tree beside `win/` and `panels/`.
     `zaiac vols` sets PipeWire volume, mute, microphone and output,
     `zaiac time` makes, holds and drops HOURGLASS countdowns and laps,
     and `zaiac grab` queues, cancels and retries SIPHON downloads with
     `--audio`, `--video`, `--file` and `--clip`. WIRES accepts `audio` and
     `timer` topics, and NOX may write the new control files. Merged
     2026-12-16 with the Weles work done in the other checkout. Tests
     cover the tree, the events, rule cycles and the 31 four-letter commands.
174. **Weles: two builds, and windows as files (Open work 6.1).**
     - **Two builds:** `build-apps.sh` builds `revish-weles`, with
       `WELES_ZAIAC` (STYX, the ZAIAC menu and panel, and the file server),
       and `weles-plain`, the editor alone. In the plain build, Ctrl+Enter
       opens a file or link itself.
     - **Windows as files:** `tools/apps/weles_fs.hpp` serves tabs as
       acme's `/mnt/acme` does: `index`, `ctl`, `new`, `focus` and `log`,
       and in each tab `body`, `tag`, `addr`, `data`, `xdata`, `ctl` and
       `event`.
     - **Waiting reads:** the FUSE loop runs on several threads, so `event`
       and `log` reads wait for something to happen. A reader that gets a
       signal ends within 0.2 seconds; Weles looks for its pending signals
       in `/proc`, because libfuse 3.18's high-level API does not pass the
       interrupt on.
     - **Handing X over:** while a program holds `event`, STYX gives it the
       X, and writing the line back runs the default.
     - **Safety:** every request waits at most 2 seconds for the GUI thread.
       `auto_unmount` covers a crash.
     - **Tests:** `tests/test_weles_fs.py` checks the files, the addresses,
       put and get, new and name, del and delete, events, the log, a
       signalled reader, a killed editor and the plain build.
       `tests/weles.cpp` checks the X handed over and written back.
175. **Desktop edit mode and widgets (Open work 7.1).**
     - **Opening it:** a left click on the empty desktop
       (`config.desktopLeftClick`, `edit` or `none`) or **Edit Desktop…** in
       the desktop menu. One overlay per screen
       (`modules/desktop/DesktopEditor.qml`): a toolbar, a dotted grid, the
       shelf, the inspector, and the bar and dock outlined where they are.
     - **Widgets:** clock, system info, TAPEDECK, CPU/memory graph and note
       (`modules/desktop/DeskWidget.qml`). Each is a bottom-layer window of
       its own (`DeskWidgetWindow.qml`), so only widgets take input. The
       list is `config.desktopWidgets` (`services/DeskWidgets.qml`), kept
       out of presets. A graph or system widget makes SysMon read live.
     - **Editing:** drag to move, any corner to resize (at least 80 px);
       snapping to the 24 px grid and to other widgets' edges and centres,
       with guide lines. A drag moves only the drawn box; the list is
       written once, on release.
     - **Inspector:** a widget (position, size, the note's text, Remove),
       the bar (edge, islands, height, margin, construction, blocks) or the
       dock (construction, mode, icon size). Bar blocks keep the bar's own
       order; reordering waits for panels as data (7.2).
     - **Undo:** every change of one edit, widgets and settings alike.
       Esc or Done keeps; Delete removes the selected widget.
     - **Not yet:** weather (the shell has no weather source), dragging a
       widget from the shelf (a click puts it in a free spot), and the dock
       outline is an estimate of the dock's size.
     - **Tests:** `tests/test_desk_widgets.py` (left click, add, snap, move,
       resize, the bar from the inspector, undo, Done, settings.json, no
       warnings); `tests/clicks.py` checks the left click on RIO and that
       `none` turns it off.
176. **rc beside fish (the user, 2026-12-16).** `integrations/rc/zoria.rc` gives
     rc the `zoria`, `zaiac`, `plumb` and `styx` commands and finds
     `$ZORIA_FS` as fish does (ZAIAC_FS, /zoria, REVISH_FS_MOUNT, the
     runtime folder). Written for every rc: no `return`, `else`, `local`
     or `switch`. The installer copies it to `~/.config/revish/rc/` and
     says which line to add to `~/.rcrc` or `$home/lib/profile`; uninstall
     removes it. `tests/test_rc.py` checks the commands match fish's and
     runs the file in rc when one is installed (9base or plan9port);
     it passes in 9base's rc (`/opt/plan9/bin/rc`), which takes no
     parenthesised group in a condition, so the file groups with braces.
     `$HOME/lib/profile` of the user's reads it (written 2026-12-16).
177. **Panels as data (Open work 7.2).**
     - **The bar's groups:** `config.barOrder` orders launcher, workspaces,
       media, tasks, load, transient, status and tail. Each top-level item of
       `modules/bar/Bar.qml` names its group, and `arrange()` reparents them
       in that order. The default order is the old bar exactly. In another
       order the separators between groups go, as they know only their
       default neighbours.
     - **Panels of your own:** `config.userPanels`, each with an edge (top,
       bottom, left, right), floating or the whole edge, alignment along the
       edge, autohide, reserved space and blocks
       (`modules/bar/UserPanel.qml`). Blocks: launcher, workspaces, pinned
       apps, clock, CPU, memory, volume, network, battery, media, CONTROL,
       session, `panel:<key>`, spacer and separator. Left and right panels
       stand them in a column. One window per panel per screen; it always
       keeps out of the bar's way.
     - **Edit mode:** + Panel, one button per edge on the shelf, a panel
       inspector (edge, float, along, autohide, reserve, blocks: move, take
       out, add, remove the panel), the bar's group order, and LAYOUTS:
       Islands, Taskbar, Top bar + dock, Side rail. Several settings set at
       once are one Undo step. The shelf and the inspector scroll when they
       are taller than the screen, and the shelf stands beside a left panel.
     - **The bar and the dock in the list:** `DeskWidgets.panels` is one list:
       the bar, the dock, then `config.userPanels`. Each entry has an id, a
       kind (bar, dock, panel) and an edge. The bar's and the dock's fields are
       the settings they always had (`barPosition`, `barMargin`, `barIslands`,
       `barHeight`, `barStyle`, `barOrder`, `barStatusOrder`; `dockStyle`,
       `dockVisibility`, `dockIconSize`), read and written through
       `DeskWidgets.setPanel`. A preset sets those keys, so every preset and an
       older `settings.json` look as they did: nothing is rewritten. The bar's
       pixels in the default layout are unchanged (Hyprland and Wayfire shots
       compared pixel by pixel; only the clock and live values differ).
     - **The bar on a side:** `barPosition` takes left and right. The groups
       stand in a column, each block in the middle, the islands as pieces
       down the edge, and windows keep out of its band. It is as wide as its
       widest block (at most 168 px; past that the column is scaled). The task
       strip and the centred clock stay off a side bar; the dock shows the
       windows. Panel Settings → Position moves it to any edge, and a new
       layout, Side bar, puts it on the left. The launcher's corner menu,
       CONTROL and notifications stand beside a side bar.
     - **The status island's chips:** `barStatusOrder` orders net, bt, vol,
       mic, bat, kbd, clip, shot, nite and tray (`Island.qml` arrange()). A
       chip left out keeps its place; the separators go in another order.
       More Options… → Status moves them.
     - **Popups from your panels:** the clock, volume, network and battery
       blocks open the bar's calendar, audio, network and battery popups, hung
       from that panel and opening away from its edge (sideways from a left
       or right one). `Ui.popupFrom` says who opened a popup: "" for the bar,
       or the panel's id.
     - **Tests:** `tests/test_desk_widgets.py` adds the bar's order, a panel
       moved from the left to the whole top edge, the Taskbar layout and one
       Undo for all of it. Since 2026-12-17 also the bar and the dock as
       entries, the bar moved to the left edge (a column, room kept, a panel
       beside it, its calendar beside the clock), a status chip moved, Undo of
       all of it, and the calendar opened by a real click on a panel's clock.
     - **Open:** the task strip has no column form for a side bar.

178. **Settings as an application (Open work 7.3).**
     - **Its own process:** `cfg` is a hosted panel (`services/Panels.qml`).
       `app.qml` builds the same `SettingsPanel` with `REVISH_APP=cfg`. The
       page to open on travels as `REVISH_APP_ARG`, and `panel domain`
       turns a running window to it (`app page`). The window reports the
       page it shows (`panel shown`), so `panel page` still answers.
     - **One writer:** in the window, `Settings.set` and `reset` show the
       change at once and send it to the shell (`settings apply`; a burst
       such as a slider's drag goes as one message). Actions that change
       many settings or the presets (apply a preset, revert, a part, reset a
       page, import, appearance) run in the shell (`settings invoke`). The
       shell alone writes `settings.json` and `presets.json`, and runs the
       helpers and the preset's reload once. JSON travels URI-encoded, as
       `qs ipc` splits an argument at a comma.
     - **Following the file:** both processes watch `settings.json` and take
       only the keys that differ (`Settings.merge`). Their own recent writes
       are not taken as changes, and the window waits while its own changes
       are still on the way, so a drag does not jump back. A change from the
       edit mode or by hand shows in the window, and a hand edit applies in
       the shell.
     - **State paths:** `Quickshell.statePath` differs between the shell and
       `app.qml`, so the shell passes its own as `REVISH_STATE`.
     - **Look:** the window's look comes from `look.json` once, at the
       start; after that it follows `settings.json` itself.
     - **The rest:** **Arrange on desktop** on the Bar, Dock, Workspaces and
       Panels pages opens the edit mode. A **Settings** launcher entry,
       `revish-settings.desktop`, is installed. The categories stay as they
       were (Appearance, Desktop, Devices, System, Apps) rather than the
       canvas's LOOK / SYSTEM / YOU.
     - **Tests:** `tests/test_settings_app.py` (16 checks: process, pages,
       window to shell, a burst, shell to window, close and toggle, no
       warnings).
     - **Freeze fix (the user, 2026-12-16):** two Settings windows opened at
       once. The shell still loaded its own Settings panel beside the
       application, because its loader in `shell.qml` lacked
       `!Panels.hosted("cfg")`. `tests/test_settings_app.py` now counts the
       windows after one open and after the menu entry's `panel bring cfg`.

179. **The installer: a welcome, and parts to pick (the user, 2026-12-16).**
     install.sh opens on a welcome page that invites trying things and says
     why it is safe: presets switch back, desktop edits undo, configs are
     backed up, `--uninstall` exists, the `zoria` command is there to play
     with. A new **Parts** page (step 5 of 7) ticks the parts of ZORIA's own
     setup: the shell for `zoria` (fish, rc or both; rc ticked only where an
     rc is installed), cursors, icons, the desktop filesystem, Weles, Wayfire
     frames, the menu entries. They reach the setup as `--without` and
     `--with` (`revish-helper install --parts` lists them; an unknown name is
     refused). Line prompts switch parts by number. The plan names what is
     left out and no longer promises the icon themes or the fish profile then.
     Tests: test_install_wizard (welcome, parts in the plan, unknown part),
     test_install_pages (both new pages), test_installer (a part left out is
     not installed, rc asked for is).

180. **CART, the couch screen (Open work 7.5).**
     - **The screen:** `modules/cart/CartScreen.qml` is a full-screen
       window over everything that takes the keyboard (`services/Cart.qml`).
       Seven pivots in large thin type: home, games, music, video,
       pictures, apps, settings. The one colour is `Theme.accent`.
     - **Pages:**
       - home: continue the last Steam game, tiles for the other pivots,
         the SIPHON queue, back to the desktop, and what is playing;
       - games: Steam Big Picture and the installed games, last played
         first (`modules/cart/steam.py` reads Steam's own files, read only);
       - music: cover, progress, the buttons, and up next from the player's
         MPRIS track list;
       - video and pictures: the newest files of those folders (with a SEANS
         tile);
       - apps: most used first;
       - settings: GAME, SEANS, do not disturb, volume, the settings, leave.
     - **Keys:** arrows move by where the tiles stand and walk off a page's
       edge to the next pivot. Enter opens. Esc goes home, then to the
       desktop. Q/E, Tab or Page Up/Down change the pivot, X plays or
       pauses, F10 leaves. The hints at the bottom name the keys, or the pad's
       buttons when one is there.
     - **Gamepad:** `modules/cart/pad.py` uses python-evdev and runs only
       while CART is open.
     - **Ways in:** the launcher's `cart` (beside `game` and `cinema`), the
       shortcut action `ui:cart`, and the IPC target `cart` (open, close,
       toggle, state, pivot, key, focus).
     - **Done 2026-12-17 (187):** the guide button from the desktop (opt-in),
       one source of moves with Steam's keys, a real search under Y, the
       keyboard on screen and video thumbnails.
     - **Fixed 2026-12-16 (the user: CART opened another player):** videos
       and pictures play inside CART (`modules/cart/CartViewer.qml`,
       QtMultimedia): play, pause, seek 10 s, volume, previous and next,
       B back to the tiles, Y in your own application. A video pauses the
       music. `tests/test_cart.py` plays a real 3 s video and walks the
       pictures.
     - **Music in CART too (the user, 2026-12-16):** with no other player,
       the music pivot plays your Music folder itself (`files.py music`,
       `REVISH_CART_MUSIC`): an album's tracks in order, one after another,
       with controls, progress and the library at the right. The test plays
       three short tracks.
     - **An MPRIS face (2026-12-17):** while CART's own player has a track it
       is an MPRIS player on the session bus (`modules/cart/mpris.py`,
       PyGObject's Gio): the bar's chip, the media popup, the media keys and
       `playerctl` see its title, album, length and position, and play,
       pause, next, previous, stop and seek it; Raise opens CART. It goes
       away after stop. Leaving CART keeps the music playing
       (`config.cartMusicKeeps`, on; Settings → System → Session); off, or
       without PyGObject, it stops when CART is left. CART never takes its
       own face for another player (`Media.other`, `Media.otherPlaying`).
       A reload of the shell still stops the music.
       - Inter, the thin type, is not among `install.sh`'s dependencies.
     - **Tests:** `tests/test_cart.py` (33 checks, with a made-up Steam
       library, folders and a player with a queue).

181. **Panels that leave the shell (Open work 7.4).**
     - **Moved:** HOURGLASS (`timer`), SIPHON (`dl`), SONAR (`net`) and
       RAVEN are hosted apps now, like Settings, SCRIBE, TAPEDECK, STRATA
       and ALMANAC.
     - **The shell keeps the work:** countdowns and the alarm, the download
       queue and its downloaders, SONAR's readings, notices and pkexec,
       RAVEN's engine. `services/HostedMirror.qml` sits inside each of
       these services. While its app runs, the shell writes the service's
       state to `hosted-<key>.json` in its state folder. The app shows that
       file and sends clicks back (`hosted invoke <key> <fn> <args>` →
       `Panels.fromApp` → the service's `fromApp`, which takes only the
       actions it lists). In an app, every side effect of these services is
       off. An app sends nothing back until it has read the shell's state
       once, so it cannot wipe it at start.
     - **Settings in every app:** `Settings.remote` is true in every hosted
       app, so a toggle in RAVEN or SONAR goes to the shell like one in
       Settings. The shell is the one writer of `settings.json`.
     - **Stayed in the shell, for now:**
       - LOCKET: a password would travel as a `qs ipc` argument, readable
         in /proc. The clipboard clear runs in the process that copied, and
         the launcher's `*` and the file menus set LOCKET's state there.
       - NOX: a live engine and conversation with streamed messages,
         approvals and attachments, fed from many places in the shell.
       - The admin panel and diagnostics: the admin panel is `Ui.admin`, not
         a panel, and its terminal may be running something.
     - **Known:** a hosted app takes a few seconds to show under load, also
       when RAVEN pops up for an offer; the tray setting keeps it running.
       Minimise does not reach hosted apps.
     - **Tests:** `tests/hosted_apps_more.py`: each app is its own process,
       shows the shell's state and acts on it. Nothing runs twice, and
       countdowns go on while the app is closed. A file picked for RAVEN
       survives the app's start, and there are no warnings.
       `tests/hosted_app.py` now waits for an app's IPC.

182. **The edit mode as Plasma's, the bar in floating pieces (the user, 2026-12-16).**
     - **The way in:** a left click on the empty desktop does nothing
       (`config.desktopLeftClick` is `none` by default). The edit mode opens
       from the desktop menu's **Edit Desktop…**.
     - **Laid out as Plasma 6's:**
       - a toolbar with Add Widgets…, Add Panel ▾, Configure Desktop and
         Wallpaper…, Undo and Exit Edit Mode;
       - a Widgets sidebar with search and tiles;
       - Add Panel offers Default, Empty and Side Panel, and the layouts;
       - a handle beside a selected widget (a note's text, remove);
       - Panel Settings beside the clicked bar, dock or panel: Position,
         Width, Alignment, Visibility, Style, Floating and Height, the
         widgets in a panel, Add Widgets…, Add Spacer, Delete Panel and
         More Options….
       `DeskWidgets.addPanel(edge, kind)` takes default, empty or side.
     - **Islands as separate pieces:** with `config.barIslands` the bar draws
       no strip. Each group is a floating panel of its own (`Bar.qml`
       `pieceRects`), with gaps made between groups in `arrange()`, as
       Plasma's floating panels. The rule line goes, and so does the frost
       over the gaps. The glass bar (CIRRUS) keeps its tinted islands on one
       pane. On hard-edged looks (GHOST) the islands, once invisible (a 5.5 %
       tint on a near-black bar), take the preset's line colour and corners.
     - **Tests:** `tests/test_desk_widgets.py` (a left click does nothing;
       Edit Desktop… opens it) and `tests/clicks.py`.

183. **REDLINE, a family of its own (group Neon; PRESETS D52), 2026-12-16.**
     After the feel and palette of the user's own desktop, and nothing else
     from it.
     - **Colours:** a near-black violet night, hot neon crimson with dark
       text on it, teal for what is live, signal yellow, ice cyan, and one
       lit white.
     - **The bar:** a slim 34 px top bar of separate rounded chips, each
       group's island in its own colour (new `config.barIslandTints`).
     - **Type:** Terminus throughout, with the Nerd glyphs from Symbols Nerd
       Font.
     - **Frames:** dashed pixel frames on panels (new `config.borderDash`);
       the bar keeps solid edges.
     - **The rest:** light scanlines, a floating dock, the grid launcher,
       the dashboard CONTROL, and a crimson 2 px window frame with a glow.
     - **Its own login and lock look**, with a new scene, `rooftop`: a robot
       on the parapet holds its umbrella over the cat, not itself.
     - **Open:**
       - the Wayfire and labwc references (the Hyprland references are
         made);
       - `terminus-font` in the installer's font list (`install.cpp`);
       - the fetch's striped separators wait for point 9 of the open work.

184. **labwc dropped; the test run in order before the release (the user, 2026-12-16).**
     "labwc w ogóle wywalmy … można zrobić wersję mini dla labwc, ale focus
     to Wayfire i Hyprland."
     - **labwc:** the installer no longer offers it (the compositor page,
       the plan, the setup's help, the dependency list), and the README
       says Hyprland and Wayfire. The adapter code stays
       (`tools/helper/labwc.cpp`, `scripts/build-labwc-tools.sh`,
       `--labwc` unlisted) for a later small version. The greeter still
       runs in a labwc of its own: that is its cage, not a desktop.
     - **Tests:** `tests/lsession.py` is a Wayfire session now, so the
       forty behaviour tests written against it run unchanged; the labwc
       stages (smoke, multi-monitor, dock per workspace, scanner, portals,
       the screenshot references) are out of `tests/run.py`.
     - **Bugs the run found:**
       - **The clipboard history stored nothing:** the cliphist watcher
         could start before the backend was known, and ran the keeper in
         "live" mode (`services/Clipboard.qml`).
       - **LOCKET** said "copied" before `wl-copy` held the selection, so a
         paste right away gave the last copy (`scripts/locket.sh` waits
         for the password manager's hint).
       - **Weles in a terminal:** Ctrl+P with a file open stayed on
         "Indexing…" for good, as the index thread's result was not always
         delivered there; the palette now makes the list itself.
       - **SONAR as an application showed nothing** when zoriafs was not
         running. The shell's `Sonar` singleton was never created, as no
         panel of the shell named it any more, so nothing ran `sonar watch`.
         `shell.qml` now wakes it at start.
       - **TAPEDECK's cover** (`media-cover`) was a crash of Quickshell
         itself: CachyOS's 0.3.2-1.1 was built against Qt 6.12.0 and the
         system has 6.12.1. It is rebuilt locally as 0.3.2-2.

185. **Weles: the STYX menu on the right click** (2026-12-17) — done. The
     right click on a selection, or on the word or path under the pointer,
     shows STYX's default action in bold (Ctrl+Enter), then each verb of
     `plumb.rules` that does something different for it, each action once.
     A verb whose port a program reads goes to that program (`styx/index`);
     the rest go to `$ZORIA_FS/plumb` as JSON with `src=weles` and `wdir`.
     Copy stays in Qt's own menu. Nothing doubles the old ZAIAC/ZORIA menu:
     its "STYX · Open Selection" is gone (it was Go → STYX: Send Selection a
     second time), and Ctrl+click on a selection no longer sends it — Ctrl+click
     is the definition, as everywhere else.
     - **Tests that had fallen behind:** the adaptive task strip, ALERTS
       in an island, the Settings entry, SIPHON in the file menu, the
       look count with REDLINE, KDE's platform theme, the preset memory,
       the fetch title, and Settings as an application. The unit stage's
       limit is now 25 minutes.
     - **The start-time limit is 5 s under Wayfire** (the user,
       2026-12-17). The 3 s limit was measured under labwc's software
       renderer. On a quiet machine the shell answered in 4.3–4.7 s under
       Wayfire, both at adda412 and after the day's changes, so the changes
       did not slow it down.

186. **ZORIA's architecture in order (Open work 8), 2026-12-17** — done.
     The seven steps, in order, and every path and command that worked
     before still works.
     1. **One table of nodes** (`tools/fs/nodes.hpp`). It has about 110 rows:
        path, kind, write, state section, event topic, the level that sees it
        and the level that writes it, and whether 9P exports it. The FUSE
        resolver and listings, 9P's view and checks, the namespace profiles,
        the completions (`zoriafs nodes`) and the README's table
        (`scripts/zoria-nodes-readme.py`) are all built from it. `zoriafs
        nodes --check` checks the table against the mount. 9P now checks a
        write the way the mount does: `panels/*/ctl toggle` and `audio/ctl
        volume +5` pass there too.
     2. **Writes that answer.** The shell says `hello` with `answers`. A
        write then waits up to 2 s for its `answer`. A refusal gives EINVAL
        and the reason in the new root file `why` ("no preset X", "window 7
        is gone", "no player"). Silence gives EIO. `rm` waits as well. Over
        9P, `Rwrite` carries the same reason. A shell without answers is not
        waited for.
     3. **A lock per part of the state.** There are three locks: desktop,
        STYX and the event journal, always taken in that order. TSan shows
        no races under concurrent states, listings, plumbing and followers.
     4. **Changes, not snapshots.** Each message from the shell is counted
        (`seq`) and the first is whole (`full`). On a gap the daemon asks
        for a whole one again (`resync`). The 4 s poll now covers only what
        has no signal: desktop.md, windows, SONAR, NOX, LOCKET and STRATA.
     5. **The CLI in the program** (`tools/fs/cli.hpp`, `zoriafs cli`). Every
        command, alias, translated action, message and exit code is as it
        was in fish. `scripts/zoria.fish` is now a 14-line wrapper.
        `integrations/rc/zoria.rc` calls the checkout's `bin/zoriafs cli`
        directly, so rc no longer needs fish. A write the desktop refuses
        prints the reason from `why`.
     6. **One policy for what a program may see.** The namespace profiles
        and 9P's desktop view are the views of the table (`nodes::views`).
        A new `remote` profile is what 9P exports: entries read-only, their
        controls read-write, bound folder first.
     7. **Stable window numbers.** After a reload of the shell, a window gets
        its number back by Hyprland's address or by Wayfire's view id
        (`revish-helper wf front` now gives the id as its 10th field). Two
        windows that look the same no longer swap numbers, and a new window
        that looks like a closed one does not take its number. Application
        and title are used only for a window the compositor does not name.
     - **Tests:** `TableOfNodesTests`, `OneViewPolicyTests`, writes that
       answer, counted changes (`test_zoriafs.py`); `test_ninep.py`;
       `test_zoria_cli.py` and `test_rc.py` against the program; window
       numbers over a reload (`test_zoria_bridge.py`). `zoria_session.py`
       passes on Wayfire and Hyprland.

187. **CART as the default interface (Open work 7.7), 2026-12-17** — done.
     - **The installer asks:** `install.sh` step 3 "Interface" (later pages
       renumbered: Software 4 … Plan 8): the desktop, or CART first. A Steam
       Deck or Steam Machine (Valve, Jupiter, Galileo in the DMI; `REVISH_DMI`
       stands in) gets CART as the suggestion; `--yes` stays the desktop;
       `--interface desktop|cart` answers it on the command line. The plan
       names the interface. `revish-helper install --interface` writes
       `config.cartAtStart` and, for CART, `config.cartPadGuide`; a re-run with
       `--preset` keeps both. Inter (`inter-font`) is a recommended dependency.
     - **The session opens in CART** once Settings are loaded; a reload does
       not open it again (a mark in `$XDG_RUNTIME_DIR` named by the shell's
       process id). Leaving CART reaches the desktop. Settings → System →
       Session: "Start in CART" and "Guide button opens CART" (a preset keeps
       them). From the desktop, `pad.py --guide` runs while CART is closed and
       opens it on the guide button.
     - **One source of moves:** a key that comes while the pad is held, or
       within 150 ms of its word, is Steam Input's echo and is dropped; any
       other key waits 70 ms, then counts. With no pad every key counts.
       Steam's virtual pad is read only when no real pad is there.
     - **Search** under Y or `/`: games, applications and files, as tiles.
       **A keyboard on screen** (`CartKeyboard.qml`): the D-pad moves, A types,
       B rubs out, X is a space, LB is shift, Start is done; a click types.
     - **Video thumbnails** (`thumbs.py`): ffmpegthumbnailer, else ffmpeg, in
       the background, into the freedesktop cache.
     - **Gamescope:** a default and a choice per game (Start on a cover): full
       screen, fit/stretch/integer, an FPS limit (`cartGamescope*`). With no
       gamescope, or with Steam already running, the game starts as usual and
       a hint says why.
     - **Quick menu at the side** (`CartSide.qml`, Select or M): volume,
       brightness, performance profile, gamescope, sleep, leave. Its button
       hints are drawn like the bottom bar's (`CartHint.qml`).
     - **Sleep:** in a session that starts in CART a long guide press (0.8 s)
       asks, then suspends. `pad.py` notices a resume and opens the pads
       again.
     - **Waking from the pad:** `integrations/udev/70-zoria-pad-wake.rules`
       gives `power/wakeup=enabled` to the USB device above a joystick on the
       USB bus (not a Bluetooth pad behind an adapter, never a mouse or a
       keyboard), and to its xHCI controller only where that says disabled.
       The installer puts it in with CART first, or with `--pad-wake`, among
       its root steps (after its one sudo question; else it prints them);
       `--uninstall` prints its removal. `pad.py` says `wake
       enabled|disabled|blocked|unknown`; CART's settings show a WAKE tile
       with the way to switch it on when it is off. python-gobject is a
       recommended dependency (CART's music as an MPRIS player).
     - **Tests:** `tests/test_cart.py` (a pretend pad, a dry run, a stub
       gamescope; its media are silent) and `tests/test_cart_start.py` (stage
       `cart-start`), with the installer's tests.

188. **Names that belong to someone else (Open work 3), 2026-12-17** — the clear
     ones done. Only shown text changed: stored values, keys and commands stay.
     - The applications: SHELLAC is LACQUER, DRAGNET is TRAWL, SONAR is FATHOM
       (`zoria panel sonar` still works). STYX stays (the user's choice).
     - CIRRUS no longer copies the Windows 7 Control Panel: Settings Home,
       Looks, Network, Power, Accessibility, Default Apps; the categories
       System, Devices and Sound, Apps, Time and Language with plain links;
       "Change how this computer works"; the side panel is CONTROL. "start
       orb" and "jump lists" are gone; the glass colours are Dawn, Dusk, Tide,
       Moss, Citrus, Ember, Rose, Iris, Flint and Rime.
     - "Plan 9", acme, Spotify, Unix, cyberpunk and RIO are gone from the
       shown text and the README; `plumb` is no longer advertised.
     - **Open:** the player itself named itself SHELLAC until 2026-12-19 (now
       LACQUER through and through, 203); zoriafs's `fuse.plan9` subtype and the CLI aliases (`fathom`,
       `trawl`, `lacquer`) belong to the zoriafs work; `aero-launcher`
       references need refreshing.

## Open work · 2026-12-16

The user reviewed the list on 2026-12-16. Many points of the 2026-12-13
review below are out of date. Only these remain:

1. **ZAIACFS polish.** Finish and tidy the filesystem and its commands
   (95, 128–134, 159–160, 173). Decide what each tree and control file
   still lacks after point 4.
2. **INDEX and RAVEN shared drives (27, 96, 171).** Waiting for a second
   machine. Then verify browsing, streaming and SSH between two real
   computers.
3. **Trademarked names on the desktop.** The clear ones done 2026-12-17 (188). The trademarked preset names were
   already replaced (PRESETS D17b, removed presets). Go through the names
   the desktop still shows and replace any that belong to someone else.
   Check SKY GLASS (a TV brand), LOOKING GLASS and the 2000 bottom panel
   first. The names borrowed from Plan 9 go too: ACME (selection routing in
   Weles), the Plumber and `plumb.rules`, and "Plan 9" in descriptions. 9P
   stays. It is the protocol's name, and ZAIAC speaks it. Keep the old
   command names as aliases. The internal `aero*` file names stay internal.
   **STYX's files renamed 2026-12-18 (the user's pick):** `plumb` is `styx/send`, `plumb.rules` is
   `styx.rules`, `plumb.log` is `styx.log`, `zoria styx` is the command and `~/.config/zoria/styx.rules` the rules
   file. The first names still work (one mapping, nodes::canonical; `plumbing.rules` is read while it is alone);
   the tree lists only the new ones. Event names (`plumb`, `plumb_rules_reloaded`) and plumber.hpp stay internal.
4. **Claude uses ZAIAC over 9P.** Claude drives the desktop through the
   mounted tree and `zaiac 9p` as an ordinary client. It reads windows,
   panels, tasks and media, writes controls, watches events and runs WIRES
   rules. The point is to show what the protocol is good for and where it
   falls short. Each shortcoming found becomes work under point 1.
   **First run, 2026-12-16 (live Wayfire, VESPER).**
   - **What works.** A plain `cat` reads the whole desktop with no client
     library: `desktop.md`, `win/`, panels, pins, audio sinks, the clipboard
     history, namespace profiles and an accurate README. A task written to
     `tasks/new` reached the index in about 0.5 s. A countdown was made, held,
     resumed and cancelled with `rm`. `zaiac nine tail` streamed the `timer`
     events live. `zaiac nine send workspace 1` returned a clear JSON receipt.
   - **Shortcomings.**
     - **`strata/today` shows "NaNm" with array indexes.** ZaiacFs.qml
       treats `Journal.appTotals`, an array of `{app, s}`, as a map.
     - **Bad writes through the mount succeed silently.**
       - `volume 300` to `audio/ctl` set the volume to 100 instead of
         failing, because `applyVolLocked` clamps. The 9P path rejects the
         same value.
       - `abc` to `workspace` and `banana` to `timers/new` also return 0.
     - **Fields left empty or zero on Wayfire.** `win/<id>/pid` is 0,
       `geom` is empty and `cpu` is 0.0.
     - **App ids disagree in case.** `win/index` has
       `com.anthropic.Claude` and `Chatgpt`, while `desktop.md` has
       `com.anthropic.claude` and `chatgpt`. `desktop.md` numbers windows
       1–3, but their ids are 1, 4 and 5.
     - **`events` is a snapshot, not a stream.** Read through the mount it
       ends at once. Only `zaiac nine tail` follows it. Events carry no time.
       Adding or ticking a task sends none. While idle, focus flipped between
       window 1 and the minimised window 5 every few seconds.
     - **The 9P view is narrow.** It lists 13 entries. `desktop.md`, `clip`,
       `sonar`, `strata`, `nox`, `alerts` and `wires` are "outside desktop
       view". Writes are limited to `workspace`, `media/ctl` and
       `audio/ctl` (`tasks/new`: "not a desktop control").
     - **`rm` on a task ticks it as done.** No command removes a task
       without marking it done.
     - **`sonar/listen` is empty** and the firewall reports
       `incoming=unknown`.
   **Fixed the same day.** Every shortcoming above has a fix and a test in
   `tests/test_zaiacfs.py`.
   - **STRATA:** `strata/today` lists apps and minutes.
   - **Control files:** they check each write in `write(2)` and in
     `flush`. A malformed one fails with EINVAL, applies nothing and is
     named on the daemon's stderr. Mixed batches fail whole.
   - **Events:** they carry `t` in ms, and a `tasks` topic counts the open
     tasks. WIRES and `zaiac 9p watch` know the new topic. A minimised
     window no longer takes the focus.
   - **Windows on Wayfire:** `win/<id>/pid` and `geom` come from Wayfire's
     IPC, through `revish-helper wf front` and its pid column.
     `desktop.md` uses the same app ids and adds `win/<id>`.
   - **Tasks:** `tasks/ctl` takes `done FILE` or `drop FILE`. Drop takes a
     task off the list without ticking it.
   - **9P:** it adds `wires/status`, and its refusal names the local mount.
     The private trees stay off 9P because `zaiac nine host` exports to
     other machines. Widening that remains the user's call.
   - **SONAR:** it reads only while its panel is open, by design.
     `sonar/firewall` now says `watching=0|1`, and `sonar/ctl refresh`
     takes one reading (`revish-helper sonar once`).
   - **Still open:** reading `events` through the mount gives the log and
     ends. Only `zaiac 9p watch` follows it, because a blocking FUSE read
     would hold up the single-threaded loop.
   **Done 2026-12-16.**
   - **Presets:** SKY GLASS became CIRRUS and LOOKING GLASS became WONDERLAND.
     `formerPresetNames` carries saved settings over. In `frames.json`,
     `cirrus` aliases `aero` and `wonderland` aliases `looking-glass`, so
     frames, locks and login keep their art.
   - **Cursors:** the cursor theme is now `revish-cirrus`. The old
     `revish-sky-glass` copy in `~/.local/share/icons` is left in place for
     sessions that still name it.
   - **Bottom panel:** the 2000 bottom panel is now the ATTACHE bottom panel.
   - **Plan 9 names:**
     - The Plumber and ACME became STYX (`zaiac styx` and the fish
       function `styx`).
     - "Plan 9 Desktop Filesystem" became "Desktop Filesystem".
     - 9P keeps its name everywhere, as the protocol ZAIAC speaks.
   - **Internal names kept:** the file names `plumb`, `plumb.rules` and
     `plumb.log`, the commands `pipe` and `plumb` as aliases, the
     preset file names, the `looking-glass` style values and the wallpaper
     files `sky-glass*.png` and `looking-glass-garden*.png`.
   - **Tests:** `tests/test_presets.py` now rejects the old names in anything
     shown.
5. **Done 2026-12-16.** **ZAIAC becomes Zoria, last.** The user decided this on 2026-12-16. Rename
   it once points 1–4 are done. The rename covers the command (`zaiac` →
   `zoria`, with `zaiac` kept as an alias), ZAIACFS, the mount path
   `/run/user/$UID/zaiac`, `REVISH_FS_*` and the fish files, the panel and
   menu names and the README. Stored settings and user files move once, the
   way MIN moved to Weles (165).
   **Done 2026-12-16.**
   - **What changed:** ZAIAC → ZORIA, Zaiac → Zoria and zaiac → zoria in
     code, text and file names. This includes `scripts/zoria.fish`, the
     fish `conf.d` and `completions/zoria.fish`, `tools/fs/zoriafs.cpp` and
     `bin/zoriafs`, `services/ZoriaFs.qml`, `/zoria` inside namespaces,
     `ZORIA_FS`, NOX's `zoria` tool, `WELES_ZORIA` and the tests.
   - **What still works under the old name:**
     - the `zaiac` command (a fish function, a completion, and
       `~/.local/bin/zaiac` and `/usr/bin/zaiac` links);
     - `ZAIAC_FS`, read wherever `ZORIA_FS` is;
     - `$XDG_RUNTIME_DIR/zaiac`, which zoriafs makes a link to `zoria` when
       the name is free or an empty folder;
     - Weles's settings `ui/zaiacPanel` and `zaiac/fileServer`, read when
       the new keys are absent;
     - `zaiac-tui-*.desktop` entries, which Weles moves to
       `zoria-tui-*` the first time it lists them.
   - **Installed copies:** the installer and `sync-live.py` replace their
     own installed `zaiac.fish` copies with `zoria.fish`.
     `sync-live.py`'s history tables keep the old paths and look a file up
     under both names.
   - **Not renamed:** `REVISH_FS_*` and the ReviSH folder names. ROADMAP
     and PRESETS keep the name each entry was written under.
   - **Not kept:** the README's earlier expansion of ZAIAC. ZORIA's README
     explains its own name.
6. **What Plan 9 has and ZAIAC lacks (not yet planned), 2026-12-16.** In
   order of use:
   1. **Done 2026-12-16 (174).** **Weles as a file server**, like acme's `/mnt/acme/N/{body,tag,addr,
      data,ctl,event}`. A script could read and change a buffer, move the
      selection and hear clicks and commands. Today Weles exposes nothing
      as files, and `keys.json` (166) is its only scripting.
   2. **STYX ports.** Plan 9's plumber delivers to ports (`edit`, `web`,
      `image`) that programs open and wait on. STYX only runs fixed actions.
      Messages also lack Plan 9's `wdir`, `src`, `dst` and attributes.
   3. **Reads that wait.** `events`, a window's own event file and STYX
      ports should block until something happens, as `/dev/mouse` and acme's
      `event` do. That needs a FUSE loop with more than one thread.
   4. **Windows as files, fully.** rio gives each window `cons`, `mouse`,
      `label`, `wctl` (move, resize, new) and its image. ZAIAC's `win/<id>`
      reads metadata only and has a `ctl`. It lacks the screen
      (`/dev/screen`), text and a way to start a window by writing a file.
   5. **import and cpu.** Mount another machine's `/zaiac` under
      `peers/<name>/`, or run a command there with this desktop's files.
      RAVEN and `nine host` carry files but compose no namespace.
   6. **Authentication.** factotum and p9sk1 keep secrets out of programs
      and authenticate 9P. The network export has no protocol-level
      authentication and relies on SSH. LOCKET could be the agent.
   7. **Namespaces of your own.** Plan 9's `bind` and `mount` with unions
      (`-a`, `-b`) compose per-process views. ZAIAC has five fixed profiles
      (`ns/`) and no bind or union.
   8. **Dump.** Like fossil and venti's `/n/dump/YYYY/MMDD`, keep
      `desktop.md`, tasks and the journal per day as read-only folders.
   9. **`/net` as files.** Plan 9's `clone`, `ctl` and `data`. ZAIAC's
      `sonar/` only reads.
7. **Free layout, native Settings and CART, 2026-12-16.** The user asked
   for a Plasma-like desktop arranged by hand, Settings as an app of its
   own and a console/media face inspired by Metro. Designs are on the
   canvas https://claude.ai/artifact/2v9JZZyZSRiPv9YYa72Ynv. In order:
   1. **Done 2026-12-16 (175).** **Desktop edit mode.** A left click on the empty desktop opens it:
      a toolbar (+ Widget, + Panel, Snap, Undo, Done), a dotted grid, a
      shelf of widgets and bar blocks, and an inspector for the selected
      panel (edge, width, look, hiding, reserved space, block order).
      Esc or Done keeps the layout; Ctrl+Z undoes. Widgets on the desktop
      (clock, system info, TAPEDECK, CPU/memory graph, weather) move,
      resize and snap to guides.
   2. **Done 2026-12-16 and 2026-12-17 (177).** **Panels as data.** Replace the fixed `barModules` list and the
      single bar with a list of panels. Each panel has an edge (top,
      bottom, left, right or floating), islands, blocks, look and hiding.
      The dock and a side rail become panels of the same kind. Presets
      give a starting layout (Islands, Taskbar, Top bar + dock, Side
      rail); a hand-made layout is stored like any other setting.
   3. **Done 2026-12-16 (178).** **Settings as a native app.** `revish-settings` in a window of its
      own, with search and the LOOK / SYSTEM / YOU sections. It writes
      `settings.json`; the shell watches that file and applies changes
      at once. "Arrange on desktop" opens edit mode.
   4. **Done 2026-12-16 (181), in part.** **Panels that leave the shell.** These become apps (own process,
      as `app.qml` does for the four hosted ones): Settings, TAPEDECK,
      SCRIBE, STRATA, ALMANAC, SIPHON, SONAR, LOCKET, RAVEN, NOX,
      HOURGLASS, the admin panel and diagnostics. These stay in the shell,
      as they need a layer, a screen edge or global keys: the bar and
      panels, dock, launcher, notifications, OSD, lock, CONTROL, session
      screen, window switcher (TASKS), scanner, QuickLook, drop console
      and COMMANDS. Bar chips (SIPHON, timers, media) keep talking to the
      apps through the services.
   5. **Done 2026-12-16 (180).** **CART.** A full-screen mode for the couch and a gamepad, next to
      GAME and SEANS: Metro-style pivots (home, games, music, video,
      pictures, apps, settings) in thin large type, tiles (continue the
      last game, Steam library, SIPHON queue, back to the desktop), a
      now-playing screen with the queue, and button hints. It uses the
      Media and Steam services and one accent colour. No Xbox colours,
      logo or blade layout.
   6. **Freeze and test.** After 1–5: a feature freeze, the full test run
      in dev and live, and fixes only.
      **Frozen since 2026-12-18** (the user: "rób freeze i pełny przebieg testów"): from here only fixes go in,
      nothing new, until the run is green. The run: `tests/run.py --all` in the checkout (private sessions), RAVEN's
      stages last, with the ThinkPad on for the two-computer drive (27, 96, 171); the live half is the installed
      package, when the user logs in.
   7. **Done 2026-12-17 (187).** **CART as the default interface, 2026-12-16.** The user: "daj w
      instalacji CART jako defaultowy interfejs", for people coming from a
      Steam Deck or a Steam Machine. In the swarm after the sync:
      - **The installer asks** (`install.sh` / `tools/helper/install.cpp`,
        a page of its own): desktop, or CART first. CART first sets
        `config.cartAtStart`. The session then opens in CART, and leaving
        it reaches the ordinary desktop. Settings → SYSTEM can change it
        later.
      - **The guide button opens CART** from the desktop, behind an opt-in
        setting (`config.cartPadGuide`; on when CART is the default).
      - **No double moves:** when Steam also maps the pad to keys, CART
        takes one source and ignores the other.
      - **Search** under Y: a real search across games, apps and files.
      - **An on-screen keyboard** for the search and text fields, worked
        with the pad.
      - **Video thumbnails** made when none exist (ffmpegthumbnailer or
        ffmpeg, into the freedesktop cache).
      - **Inter** among the installer's dependencies.
      - **Closer to a handheld's game mode** (the user: not for the Steam
        Deck itself, but its experience on a PC):
        - games started from CART can run in gamescope (an option per game
          and a default): full screen, scaling and an FPS limit;
        - a quick menu at the side under a pad button: volume,
          brightness, performance profile, leave;
        - in a session that starts in CART, sleep and wake from the pad.
      - Tests: `tests/test_cart.py` grows a check for each; one for a
        session that starts in CART.
8. **ZORIA's architecture, put in order before the release, 2026-12-16.**
   Done 2026-12-17: see 186.
   The user decided this after a review of the design on 2026-12-16. The
   design holds: the shell is the one source of truth, and `zoriafs` only
   shows its state as files and hands writes back. The work below is what
   that review found. Every new file in the tree costs more each time, and
   the copies already disagree. This point comes before the release, and the
   freeze in 7.6 lets it in. In order:
   1. **One table of nodes.** Today the tree is described five times: the C++
      structs and `resolveNodeLocked` in `tools/fs/zoriafs.cpp`, the
      snapshots `services/ZoriaFs.qml` builds, the 9P view's own list, the
      fish CLI and its completions, and the README. App ids in two cases
      and two numberings of windows came from that. Describe each node once:
      path, kind, who reads it, the check on a write, and its event topic.
      FUSE, 9P, the namespace profiles, the completions and the README's
      table are built from that one table.
   2. **Writes that answer.** `zoriafs` checks only a write's form. Whether
      the shell did it shows in a later snapshot, so `echo focus > win/7/ctl`
      returns 0 for a window that has just closed. A write waits for the
      shell's answer, at most 2 s, as Weles's file server waits for its GUI
      thread. A refusal is EINVAL with the reason on stderr, and silence is
      EIO.
   3. **More than one thread, and reads that wait.** One `fuse_loop` and
      one global mutex: a slow read holds the whole mount, and `events` can
      not follow. Move to the multithreaded loop with a lock per part of the
      state and queues of waiting readers (Weles's `weles_fs.hpp` does this
      already). `cat events` then follows like `zoria 9p watch`. This is 6.3.
      The STYX ports work, 6.2 and 6.3, started 2026-12-16 in `tools/fs/`,
      goes on this ground.
   4. **Changes, not snapshots.** The shell sends the whole state every 4 s
      and the changed sections after 150 ms. Send only what changed, each
      change counted, and a whole snapshot at the start or when a count is
      missed. Serialising in QML then no longer grows with the windows, the
      tasks and the clipboard.
   5. **The CLI in the program.** `zoria` is 924 lines of fish, so rc needs
      fish too (176). Its work moves into `zoriafs` subcommands, as
      `zoriafs plumb` already is. `scripts/zoria.fish` and
      `integrations/rc/zoria.rc` become thin wrappers with completions.
   6. **One policy for what a program may see.** The 9P view and the
      namespace profiles (`ns/`) decide separately what is shown. Both read
      the table from step 1 and a profile's list of subtrees. This prepares
      `bind` and unions (6.7) and the Weles tree under one namespace.
   7. **Stable window numbers.** After a reload of the shell a window gets
      its number back by its application and title. Two terminals with the
      same title can swap numbers. Use the compositor's own ids
      (Hyprland's address, Wayfire's view id, the foreign-toplevel handle),
      and fall back to application and title only without them.
   Each step keeps every path and command that works today and gets its
   tests in `tests/test_zoriafs.py`, `test_ninep.py` and `test_zoria_cli.py`.
   The full test run (7.6) is repeated after step 7.

9. **A fancier fastfetch, 2026-12-16.** The user asked for a fetch with
   more flourish ("bardziej bajerancki"). Today it is one bundled config
   (`integrations/fastfetch/config.jsonc`: the hare logo, keys in one
   colour, a title line). The rest is the preset's console palette
   (`config.fastfetchProfile`, `services/TerminalTheme.qml`). The new
   fetch:
   - **A box per preset.** It is drawn in the preset's own construction:
     the HUD's cut corners for GHOST, dotted pixel frames for REDLINE, a
     bevel for SLAB, hairlines for VESPER.
   - **Sections.** It is split into system, desktop and hardware, with
     striped separators in the preset's colours.
   - **Glyphs.** Every key has a Nerd glyph.
   - **The rest:** bars for memory, swap and disk; a row of colour
     swatches; and the logo in the preset's colours, an original mark per
     family (no vendor's or distribution's logo).
   - **Its own facts:** the desktop's own, read from Zoria. These are the
     preset, the compositor, the windows open, the workspace and the
     uptime of the shell.
   - **Fit:** it must fit an 80-column terminal, and fall back to plain
     text where the terminal has no colours.
   - **Tests:** a test renders it for every head and checks the width and
     that no line wraps.
   - **Your own fetch.** The preset's fetch can be turned off
     (`config.presetFetch`, under TUNER → THEMES). With it off, your own
     `~/.config/fastfetch/config.jsonc` is used as it is, and nothing
     writes over it.
   - **Order:** first a proposal for every preset, shown to the user, then
     the work (the user, 2026-12-16).
   - **Done (2026-12-16): a logo for each preset.** The user chose them:
     their own braille art for STANDARD, GHOST, CIRRUS, SLAB WORKSPACE and
     WONDERLAND. Drawn here:
     - a pentagram for VESPER, and the death rune for LANTERN and ASHEN;
     - a tea bowl for PORCELAIN (in place of a fruit with a vendor's
       likeness);
     - a cow for HALCYON;
     - a horned, winged demon in a corset for REDLINE (the user's
       direction, not a copy);
     - an attaché case for ATTACHE (no maker's mark).
     - a coffee mug for SLAB WORKSPACE (in place of a swirl too close to a
       distribution's mark; the counterpart of PORCELAIN's tea bowl);
     `services/FetchLogo.qml` writes the logo in the preset's colours to
     `~/.cache/revish/fetch-logo.txt`. `config.jsonc` prints it with
     `command-raw` and falls back to the hare. `config.presetFetch` turns it
     off. Test: `tests/test_fetch_logo.py` (stage `fetch-logo`). Still open
     from this point: Zoria's own facts and a glyph for each key.
   - **Done (2026-12-23): the frames.** The user chose from drawings: plates for
     GHOST and PORCELAIN, a spine for REDLINE, a card for STANDARD, VESPER
     and CIRRUS; the other presets have a card with an edge of their own,
     variants follow their preset. Memory and disk have bars, and the
     terminal's colours stand in the lower edge. `services/fetchFrame.js`
     builds the config (`fetch-frame.jsonc`); fish picks it where it fits.

10. **Split what can stand apart from the shell, before the release,
    2026-12-16.** The user: "przed release jeszcze trzeba by porozdzielac
    komponenty jakie da sie oddzielic od samego shella". First an
    inventory, shown to the user, then the work. Where they go (the user, 2026-12-18): every part stays in
    ZORIA's one repository, as decided below ("the repository stays one"); a GitHub organisation of the project may
    hold it (the user creates it; the name to check first), the user's other applications stay on their own
    account. Candidates:
    - the programs in `bin/` that run without the shell: Weles and MIN,
      the file manager (`revish-files`), music, imaging, RAVEN, NOX,
      DRAGNET and GLOAM;
    - `zoriafs` with its CLI and rc wrappers, which also works over 9P;
    - the fastfetch theme, the terminal palettes and the GTK, Qt and KDE
      themes made from presets;
    - the login (Ly) and lock looks.
    
    For each: whether it runs and is useful without the shell, what it
    takes from it (Theme, the helper, IPC), and a seam in its place (a
    theme file it reads, a documented IPC or 9P path).

    **Installing, the user's shape (2026-12-16).** The AUR is blocked for
    now, so everything comes from GitHub: the installer pulls the parts
    it needs (the release's archives or a pinned commit) and builds them
    locally. One choice at install time:
    - **ZORIA minimal:** the shell, the helper, the presets and the themes
      made from them, and nothing that runs as an application of its own.
    - **Pick and choose:** minimal plus the applications ticked one by one
      (Weles, MIN, files, music, imaging, RAVEN, NOX, DRAGNET, GLOAM,
      zoriafs and its CLI, CART). Each lists what it adds to the
      dependencies. This grows from the installer's Parts page.
    - **ZORIA full:** everything.

    **Quickshell pinned (the user, 2026-12-16):** the installer builds
    Quickshell from a pinned commit on GitHub (against the system's Qt),
    so a system update no longer swaps the framework underneath. The pin
    moves on purpose, after the full test run. Today's warning ("built
    against Qt 6.12.0 but the system has 6.12.1") goes with it: a Qt
    update triggers a rebuild.

    `--yes` takes full, as today. Adding or removing a part later goes
    through the same installer (`install.sh --parts`). The repository
    stays one; each part builds and tests on its own. `packaging/arch`
    follows the same split once the AUR is open again. Not before the
    freeze of 7.6. Point 8 (ZORIA) goes first for `zoriafs`.

    **Done (2026-12-19), the inventory's first step, the seams** (.work/split-inventory.md; order approved by the
    user: seams, then minimal/pick/full, then the pinned Quickshell, then packaging/arch):
    - `zoria grab` / `zoria dl` without a shell says "no shell" in words, and for a link how to fetch it anyway
      (`curl -LO`), not Quickshell's "No running instances" (tests/test_zoria_cli.py);
    - TRAWL asks SIPHON once a download: when no shell answers, the rest of that download's reports are not sent and
      its status line says so; the file still lands in the download folder (tests/test_trawl_alone.py, offscreen);
    - INDEX: a link SIPHON cannot take (no shell, or no Quickshell at all) is offered for download here; yes, and it
      comes down in INDEX's own queue (`download`, curl into a hidden folder, moved in under a free name, never over a
      file; tests/test_files_queue.py).

    **Done (2026-12-19), the second step, how much of ZORIA:** full, minimal or pick and choose (install.sh page 6, a
    choice before the Parts page; `--yes` takes full). The programs are parts now (weles, index, lacquer, trawl, nox,
    raven, cart beside fs, fish, rc, menu, cursors, icons, frames); each names the packages it needs and the plan asks
    for those not installed. What was left out is kept in ~/.config/zoria/parts-out: the next run starts from it,
    `scripts/build-apps.sh --chosen` (the session's build) skips it, `scripts/app.sh` says "left out: ./install.sh
    --parts adds it", and its menu entries, links and fish files go. `./install.sh --parts` asks only that and sets up
    only the parts (`zoria-helper install --parts-only`). Tests: test_install_wizard, test_install_pages,
    test_installer (the parts alone, taken away and back), test_parts_chosen.

    **Done (2026-12-19), the third step, Quickshell pinned:** packaging/quickshell.pin (the GitHub mirror,
    341378af3c7a = 0.3.2, the build every run so far passed on; what building needs). scripts/build-quickshell.sh
    builds it against the system's Qt into ~/.local/share/zoria/quickshell (as you; a new build replaces the old one
    whole), `--check` says pinned/built/which Qt, `--fetch` is the only way it downloads, `--if-stale` rebuilds after a
    Qt update from the source kept in ~/.cache/zoria/quickshell-src. start-session.sh puts a fresh build first on PATH
    (the shell and every `qs ipc` the same build); stale, the system's quickshell this time and a rebuild in the
    background. The installer builds it only with `--quickshell-pin` (the plan lists the download and the makedepends);
    otherwise the plan says how. tests/test_quickshell_pin.py (a made-up upstream, no network).
    **The default since 2026-12-19 (the user: "domyślny"):** the setup builds the pin unless `--system-quickshell`;
    the plan names the download, and one already built for this Qt is not fetched again.
    **Built for real, 2026-12-19** (the user allowed it; tests/quickshell_pin_container.sh, podman, the Arch image
    already here): fetched from the GitHub mirror and built against Qt 6.12.1, `qs --version` says "distributed by
    ZORIA (pinned, 0.3.2)". Two findings: the revision every run so far passed on (341378af, CachyOS's 0.3.2-1.9) is
    not upstream's, so the pin is the v0.3.2 tag (4f508be5); and building needs vulkan-headers too. **Open:** a full
    run on the pinned build itself (the sessions on upstream 0.3.2, not CachyOS's).

11. **Showcase GIFs before the release, 2026-12-16.** The user: "nagraj
    kilka wow gifow przed releasem". Short loops (5–10 s, at most ~5 MB)
    for the README and the release page, recorded in private sessions at
    1280×720 with `wf-recorder` and turned into GIFs with ffmpeg
    (palettegen and paletteuse). The scripts stay in the repo
    (`tests/showcase.py`), so they can be recorded again after any change.
    The scenes:
    - a preset switch across the families (~0.4 s each);
    - the desktop edit mode: a widget and a panel moved, Done;
    - the launcher and CONTROL in two or three presets;
    - CART: the pivots, a game tile, the music queue;
    - ZORIA in a terminal: `cat events` following while windows open,
      `ls` of the tree;
    - the window scanner (Super+I) and the wheel menu;
    - fastfetch with the preset's logo, the preset switched beside it.
    
    After the freeze and the full test run (7.6), on the release build,
    shown to the user before they go in.
    **Started 2026-12-19** (after a full run: 143 of 144 stages, the one failure test_rc's, fixed):
    `tests/showcase.py` records three of the scenes into .work/showcase (presets 0.7 MB, launcher and CONTROL in
    STANDARD, PORCELAIN and DAWNWATCH 5.4 MB, the scanner 0.5 MB); the clips and stills are kept beside each GIF. The
    scanner's terminals run made-up work, never top or ps (the first take showed the machine's own processes). Left:
    the desktop edit mode, CART, ZORIA in a terminal, fastfetch; then the user's look.

## Open work review · 2026-12-13 (superseded by the list above)

The original 137 numbered entries include historical changes, reversals and
overlapping requests. The 28 checkboxes under 22–25 cover only that section
(26 checked, 2 ongoing). Counting related work together, this review identifies
at least 26 outstanding areas in the original list. These are not equal in size.
Entries 138–173 are tracked separately from this historical count.

| Area | Work to finish or decide | Count |
| --- | --- | ---: |
| Desktop | LOCKET desktop verification (21, 172), fault isolation and regression coverage (22), accessibility (32), localisation (33), INDEX avatar picker (44), move to adjacent output (83) | 6 |
| Applications and devices | RAVEN drive and remote INDEX integration (27, 96, 171), standalone DRAGNET polish (56, 57, 61), RELAY (100), CHRONICLE (101), AETHER (102) | 5 |
| Design decisions | Cascading launcher preview (73), visual and type choices including LOOKING GLASS (104, 135) | 2 |
| Hardware and session checks | Touch gestures (30, 94), battery use (36), capture through editing (38), SDDM logout/login (39), player seek and mono controls (46, 48), Wayfire frames (74), small dialogs (131) | 7 |
| Integration checks | Catalogue installation (78), preset combinations and scaling (81), desktop terminals (99, 113), pointer routing (105), CLI and clipboard audit (109, 110), WIRES on Wayfire with real FUSE (129, 132) | 6 |

Deferred ideas such as ORACLE (103) and separate projects such as GRINDER and
GLOAM (58, 60) are outside this count.

189. **INDEX's icon is gone after the rename to ZAIAC.** Found and fixed 2026-12-18; the note as written follows.
    Two causes. The dock's pin said `revish-files`, an entry the rename had put aside, so the pin had nothing to show.
    And Quickshell keeps the shell's settings under an id that was the md5 of the path to shell.qml: when the shell
    started from another path after the rename it came up with a fresh settings.json (78 keys instead of 106, no
    pins). Now shell.qml names its id (`//@ pragma ShellId zoria`, so a moved or renamed checkout keeps its
    settings), `scripts/rename-to-zoria.sh` moves the newest state of a path the shell ran from to that id (a zoria
    folder the shell made first goes aside, once), and settings version 2 turns `revish-files`, `zaiac-files` and the
    rest into `zoria-*`. The earlier note:
    **INDEX's icon is gone after the rename to ZAIAC (to check).** The user, 2026-12-10, after the rename went live:
    INDEX's icon fell out. Suspects: its icon is zaiac-files now and the old revish-files.svg went into the backup
    (scripts/rename-to-zaiac.sh); something may still ask for the old name (a pinned app or the dock keyed by
    revish-files, an INDEX still running under the old app id, the one-colour icon cache in ~/.cache/zaiac/mono-icons
    with revish-files.png, an icon override saved in the settings). Look where it shows broken, then fix the cause,
    not only this computer.

199. **Python outside the tests, from the other computer's line: rewrite in C++ or sh.** Joining the lines
    (2026-12-18) the user accepted four Python files for now, to be rewritten: `modules/cart/mpris.py` (CART's MPRIS
    player on the session bus; it needs python-gobject, which the package does not depend on: into zoria-helper or a
    small Qt D-Bus program), `modules/cart/thumbs.py` (video thumbnails: ffmpegthumbnailer, else ffmpeg, so sh or
    zoria-imaging), `scripts/sync-live.py` (the dev checkout to the live one, with its history tables: zoria-helper
    or sh) and `scripts/zoria-nodes-readme.py` (zoriafs's nodes README: generated by zoriafs itself). The tests that
    drive them (test_sync_live, the CART ones) then call the new tool; parity first, as with the earlier ports.
    Found in the freeze's test run (2026-12-18): CART has four more, `modules/cart/files.py`, `pad.py` (the pad's
    words through python-evdev), `queue.py` and `steam.py`; they go the same way, eight files in all.
    **Done 2026-12-18 for seven of the eight.** CART's six are `bin/zoria-cart` (tools/apps/cart.cpp, Qt Core and
    D-Bus, no window): `steam`, `files`, `thumbs`, `queue`, `pad` (read straight from /dev/input through
    linux/input.h, no python-evdev) and `mpris` (a QtDBus object like SHELLAC's, no python-gobject), each printing
    what its script printed: compared against the Python on test_cart.py's fixtures and a richer Steam folder (a
    second library, localconfig, the flat cache), on a private session bus for the queue and MPRIS (properties,
    methods, introspection, the name going with stdin) and, for the pad, through `zoria-cart pad-test` (Pad and Words
    on a clock of their own, as the tests drove pad.py). Found on the way: the package deletes every .py from
    /usr/share/zoria, so an installed CART had no Steam library, files, thumbnails, pad or MPRIS at all.
    `scripts/zoria-nodes-readme.sh` replaces the .py (awk, the same result on a stale table). The scripts went to
    .work/removed-python/. `scripts/sync-live.py` (the user's call: rewrite) is `zoria-helper sync-live`
    (tools/helper/synclive.cpp) run by scripts/sync-live.sh, with the same options. Its files are no longer
    hand-kept lists but each scope's folders and files that differ (bin/, .work/ and tests/ never), in an order
    Quickshell can load; the old release digests went (the ThinkPad installs afresh): what it may overwrite in the
    destination is what it put there itself (.git/zoria-synced). tests/test_sync_live.py drives it between two
    made-up checkouts. **No Python is left outside tests/ (and vendor/shellac's own test).**

200. **Ctrl+C, Ctrl+V of text from a browser sometimes goes wrong** (the user, 2026-12-18, during the freeze: a
    fix, so it goes in). What comes out is not what was copied, now and then. Suspects: the clipboard keeper
    (`scripts/clip-keeper.sh`, cliphist) taking the selection over and offering it back with fewer types than the
    browser did (text/html and text/plain, sometimes an image), or with the wrong one first; a race between the
    browser's own offer and the keeper's; text with a trailing newline or rich text. Find the case, then a test that
    copies rich text from a stand-in offer and pastes it back.
    **The likely cause, fixed 2026-12-18:** with cliphist the keeper gives the last copy back whenever the clipboard
    turns empty (its owner closed). A browser clears the selection and then offers the new copy, and the keeper's
    `wl-copy` of the last one could land after it: Ctrl+V then pasted the copy before. The keeper now waits a moment
    and gives it back only when the clipboard is still empty (`scripts/clip-keeper.sh`, `tests/test_clip_keeper.py`).
    The user confirmed the symptom the same day: what was pasted was the copy before, as plain text only, which is
    exactly the keeper's `wl-copy` of cliphist's last entry (cliphist keeps the text, not the browser's rich types).
201. **REDLINE has no sub-presets** (the user, 2026-12-18). Every other family has up to two (PRESETS D39: new ones
    in the spirit of D34, loosely after the family, never the folded old variants). New, so after the freeze: two
    concepts shown first, names offered as choices.
    **Done, 2026-12-19 (PRESETS D53):** DAWNWATCH (the night over, a light look, the signs off at sunrise) and MIASMA
    (the roof in a fog, magenta neon). Found on the way: `theme.liveColor` had no knob, so a preset's live colour
    never reached the shell and REDLINE's live state showed the default gaslamp green, not its teal; now a COLORS knob.
    References (the user's yes, 2026-12-19): the two new ones' bar, launcher and control, and REDLINE's control in its
    teal. The same day the glass start menu's six launcher references were renewed (shorter with few pins, Settings
    for Control Panel) after the user asked for it a bit taller, between the old 470 and the new: 400 at least.
202. **A word about support, twice a year** (the user, 2026-12-19, for the release: "dać do kodu raz na pół roku").
    One notification every six months with the buymeacoffee link (the README's Support section says so too); never
    in the first weeks, once per half year at most, one switch in Settings to turn it off.
    **Done, 2026-12-19:** `services/Support.qml`: the first start written down (`support.json` in the shell's state),
    nothing in the first 30 days, then one FATHOM notification at most every 182 days (OPEN THE PAGE, NOT AGAIN), off
    with `config.supportNote` (Settings → Desktop → Behaviour → Notifications). `tests/support_note.py`.
203. **Weles and the other programs in repositories of their own** (the user, 2026-12-19: "sam weles i reszta mają
    dostać oddzielne repo"). The README already points to `docs/weles.md` and `docs/zoriafs.md`; next the code: what
    each program shares with the shell (the presets' colours, the hosted-app mirror, `tools/helper`) decides where
    the cut goes.
    **Weles done, 2026-12-19:** `~/Projects/weles` (github.com/zoria-project/weles once pushed), the source of truth;
    ZORIA keeps `vendor/weles` (`scripts/vendor-weles.sh`, as SHELLAC) and builds from the project when it is beside
    the checkout. On its own Weles keeps `~/.config/weles` and "weles"; ZORIA's two builds keep `~/.config/zoria`
    (`WELES_ZORIA`, `WELES_HOME_ZORIA`, `src/weles_home.hpp`). The project's tests cover both builds; ZORIA's
    `tests/test_weles.sh` and `test_weles_vi.sh` compile the project's.
    **TRAWL done, 2026-12-19:** `~/Projects/trawl` (`src/trawl.cpp`, keeps `~/.config/trawl`, app id trawl);
    `vendor/trawl` (`scripts/vendor-trawl.sh`); ZORIA still builds it as `bin/zoria-dragnet` with `TRAWL_ZORIA` (the
    dragnet folders, app id and SIPHON reports).
    **INDEX done, 2026-12-19:** `~/Projects/index` (`src/index.cpp`, program `index`, package `index-fm`, keeps
    `~/.config/index`; the queue, safety and fuzz tests go with it); `vendor/index` (`scripts/vendor-index.sh`); here
    still `bin/zoria-files` with `INDEX_ZORIA`. ZORIA's actions (RAVEN, LOCKET, NOX, Quick look, the wallpaper) show
    wherever its scripts are, the shared drive wherever `bin/zoriafs` is; ZORIA keeps every `test_files_*`.
    **LACQUER done, 2026-12-19** (the user: the repository is lacquer): SHELLAC renamed whole in `~/Projects/lacquer` (history kept; program, folders, MPRIS and
    window all lacquer, the old folders move over once); `vendor/lacquer`, `lacquer.desktop`, dock pins moved by
    settings version 3, the installer takes the old `shellac.desktop` away; still `bin/zoria-music` here. NOX, RAVEN
    and CART's helper stay in ZORIA (the user, 2026-12-19): engines whose window is the shell's. **Public
    2026-12-19:** github.com/zoria-project/weles, trawl, index and lacquer, each at a signed v0.1.0, READMEs of a few
    lines ("… for project ZORIA", the user's wish).

204. **Portals: INDEX and the others answer the system's dialogs** (the user, 2026-12-20: "dodanie portali dla indexa
    itd"). Today a session's `portals.conf` (`scripts/session-common.sh`) hands everything to gtk, screenshots and
    screen sharing to wlr, secrets to gnome-keyring, so every "Open file…" in Firefox, Chromium, Flatpaks or GTK apps
    is GTK's dialog, in KDE's or GTK's own look, not the preset's (item 2 above). The plan: a backend of ZORIA's own,
    `xdg-desktop-portal-zoria` (`org.freedesktop.impl.portal.desktop.zoria`, a `zoria.portal` file and
    `zoria-portals.conf` naming it first, gtk and wlr kept as the fallback for anything it does not implement):
    - **FileChooser → INDEX.** OpenFile, SaveFile, SaveFiles answered by INDEX in a chooser mode (`--choose open|save
      [--multiple] [--directory] [--filter …] [--name …] [--folder …]`): its places, devices, search and thumbnails,
      in the preset's look, its pins shared with the file manager; it prints the chosen URIs and ends, Esc cancels.
      Nothing is written by the chooser itself (the app saves); "replace?" is asked as INDEX asks it. The standalone
      `index` project gets the same mode, usable by any desktop's portal backend that calls a program.
    - **Settings → the preset.** `org.freedesktop.appearance` color-scheme (dark or light from the preset),
      accent-color (the preset's accent) and contrast, with SettingChanged on every preset change, so GTK 4,
      libadwaita, Qt 6.5+, Firefox and Chromium follow the preset without a theme of theirs being rewritten.
    - **AppChooser and OpenURI → the shell's own chooser** ("Open With", the same list as INDEX's, remembered per
      type through `xdg-mime`); a link goes to the default browser (TRAWL when chosen).
    - **Screenshot and ScreenCast:** the shell's own picker (which screen, which window, an area) in front of wlr's
      capture, instead of slurp's bare crosshair; the shot itself still comes from wlr / grim.
    - **Notification, Inhibit, Account, Access:** notifications into the shell's own list, inhibit into the idle
      service (a film keeps the screen on), Account from the shell's name and avatar, Access as the shell's own
      question dialog.
    - **Elsewhere:** Weles's and LACQUER's open/save dialogs go through the portal (Qt's `xdgdesktopportal`
      platform theme) so they get INDEX as well.
    Order: Settings first (small, everything benefits), then FileChooser with INDEX, then AppChooser/OpenURI, then the
    rest. The program is C++ next to `tools/helper` (D-Bus with Qt), no Python. Checks: `tests/portals_session.py`
    grows a ZORIA-backend pass in a private session (its own D-Bus, the real xdg-desktop-portal): a GTK and a Qt app
    asking for a file get INDEX's chooser, a preset change reaches SettingChanged, gtk still answers what ZORIA does
    not; never the user's own portals.
    **Done 2026-12-20, first part** ("albo w sumie zrób teraz portale"): `bin/zoria-portal` (`tools/apps/portal.cpp`,
    Qt Core and D-Bus, built by `scripts/build-apps.sh`) answers **Settings** (color-scheme, accent-color, contrast
    from the profile's `app-theme.json`, SettingChanged on each new look) and **FileChooser OpenFile** through INDEX's
    existing chooser (`--choose file|picture|folder`: a picture filter opens the picture chooser, `directory` the
    folder one). SaveFile and SaveFiles are handed on whole to GTK's portal for now. Packaged as
    `/usr/lib/zoria/zoria-portal` with `zoria.portal`, a D-Bus service and `xdg-desktop-portal-zoria.service`;
    `zoria_portals` names it (`Settings=zoria;gtk`, `FileChooser=zoria;gtk`) in the desktop's portals file at each
    login while that file is still ZORIA's (a first-line mark; earlier ZORIAs' files, with the stopgap
    `FileChooser=index` line or without, are taken over), and the session publishes `ZORIA_PROFILE_STATE` /
    `ZORIA_PROFILE_CONFIG` so the portal reads the profile's look. It replaces a stopgap from the same night (a Python
    script in `~/.local/bin` behind an `index.portal`), which was never in the repo. Checked by `tests/test_portal.py`
    on a private bus with the real xdg-desktop-portal.
    **Second part, 2026-12-21** ("robisz portale", the look shown first): INDEX saves and takes several files
    (`--choose save --name`, an existing name asks "Replace?", `--multiple`, the app's types as `--filter` with a
    Type list that swaps a name's extension; INDEX d47e09b), so SaveFile and SaveFiles are INDEX's too and nothing
    goes to GTK any more.
    **Third part, 2026-12-22** (three looks shown, the user picked the quiet list): **AppChooser**. INDEX asks which
    program (`--choose program`, `files_openwith.hpp`): the ones that fit, the usual one first, every other under "All
    programs" and in the search. "Always" is kept in mimeapps.list, the profile's and `~/.config`'s (the portal reads
    that one), and in the portal's own memory (`desktop-used-apps`), because xdg-desktop-portal asks again even when a
    program is the default. Web links never ask while there is a default browser: xdg-desktop-portal opens it itself.
    Works from the next package on, after a login (`AppChooser=zoria;gtk`).
    **Fourth part, 2026-12-22** (three looks shown; the user picked the quiet list for sharing and the desktop itself for
    pictures): **ScreenCast** and **Screenshot**. Sharing stays xdg-desktop-portal-wlr's, `zoria-portal` hands every call
    on to it and knows who asks; wlr runs `zoria-portal screen` (its settings are written at login by
    `zoria_screen_question`, never over your own), and INDEX asks (`--choose screen`, `files_askscreen.hpp`: the screens
    with a picture, the app's name; no Enter in the first 0.6 s). Whole screens only: wlr cannot share one window on
    Wayfire. A picture is pointed at on the desktop (`services/ShotPick.qml`, `modules/shot`: screen, window, area), for
    an app and for your own region keys, instead of slurp (still used when the shell does not answer). An app that wants
    pictures without pointing is asked about once by the system first (Screenshot version 2). Hyprland's own portal
    keeps its own question. Tests: `tests/shot_picker.py`, `tests/portal_screens.py` (the real portal, wlr, PipeWire).
    **Fifth part, 2026-12-22** (three looks shown; the user picked the window that explains, with a list in Settings):
    **Access**. INDEX asks (`--choose consent`, `files_askconsent.hpp`): what the app gets, that it is for good, where to
    take it back. Measured: the system keeps every answer, and a window closed without one as a "no" that is never asked
    again, so Settings → System → **Permissions** (`services/Consents.qml`, `ConsentsPage.qml`, `zoria-helper consents`)
    lists the refusals too; Remove makes it ask again. Tests: `tests/permissions_page.py`, `test_portal.py`,
    `portal_screens.py`.
    **Sixth part, 2026-12-22**: **Inhibit**. Nobody answered it, so an app copying for an hour was put to sleep. Now
    zoria-portal holds logind's "idle" lock in the app's name (admin POWER lists it) until the app lets go or is gone. The
    suspend that comes by itself waits for that and comes afterwards (`zoria-helper idle due`), except under 10 % of
    battery; your own Suspend never waits. An app that wants the screen lit holds off the lock and the dark screen too
    (`SleepLock.lit`). Tests: `tests/keep_awake.py`, `test_portal.py`, `test_helper.py`.
    **Seventh part, 2026-12-22**: `org.freedesktop.ScreenSaver`, the older way players and games ask the same thing. Nobody
    answered it; zoria-portal does now, with the same lock and the same list, and only the program that asked can let go.
    KDE and GNOME keep their own. The session starts the portal at login for it. Works from the next package, after a login.
    **Eighth part, 2026-12-22**: **Account**, an app asking who you are. The same window as the other permissions
    (`--about identity`) shows your name, your login and the picture the shell uses, and the app's own reason as its
    words; only Allow gives them, and nothing is kept. `test_portal.py`, INDEX's `test_ask_consent.py`. From the next package.
    Notification stays with GTK's backend, which hands them to the shell's own list already. Nothing else is open here.

205. **Done (INDEX 6150d22, d775695). INDEX: bigger on Ctrl++, and a key name that says what it is** (the user, 2026-12-20: "trzeba dodać jeszcze
    większe skalowanie na +", after asking what Ctrl++ means). Both in `~/Projects/index`, then `vendor-index.sh`.
    - **Bigger.** Today the zoom runs from −2 to +6 steps of 20 % (`m_zoom`, `sizeViews`, `thumbEdge`): at most 2.2×,
      icons of about 140 px, thumbnails capped at 256 px (the freedesktop "large" size). Steps above +6 become
      multiplicative (×1.25 each) up to about 5×: icons of 320 px and more, enough to look through photos as a contact
      sheet. Thumbnails then come from the standard's x-large (512 px) and xx-large (1024 px) caches
      (`thumbnails/x-large`, `xx-large`), made at that size only when shown that big. The grid's cell grows with the
      icon and the name wraps under it in two lines at most; the list and compact views stop at a sensible size
      (rows of about 64 px) instead of following the icons. Ctrl+wheel steps the same way; the saved `zoom` value
      of today keeps meaning what it meant.
    - **The name of the key.** "Ctrl++" in the View menu reads as a typo. The menu says "Bigger  Ctrl+Plus" and
      "Smaller  Ctrl+Minus" (Ctrl+= and the keypad's + keep working), and the status line shows the size for a
      moment after each step ("Icons 180 %", "Usual size" after Ctrl+0).
    Checks: the zoom tests (`test_files_features.py`) grow the new top steps: the grid's cell and the thumbnail edge
    at each, x-large asked only past 256 px, nothing beyond the screen's own pixels.

206. **NOX: the matrices being multiplied, drawn** (the user, 2026-12-22: "możesz do noxa dorzucić wizualizacje liczenia
    matryc"). A fourth way to look at the work, beside the network of tasks, the tree of files and the flow of tokens:
    what the machine multiplies for each token. A picture first (SVG, the user picks), then code.
    - **What can be true.** A GGUF file's own header says the real shapes: layers, width, heads, the feed-forward's
      width, the quantisation. `request` events already say how many tokens were read, taken from the cache and written,
      and in how long. From these: which matrices (Q, K, V, their product, the feed-forward), how big, how many of them
      a second, and the growing K/V cache against the context's end.
    - **What cannot.** llama-server and Ollama send no tensors. Numbers inside a cell would be invented, so none are
      shown; the walk through the layers is drawn from the measured time of a token and says that it is a drawing. Real
      values would need a llama.cpp of our own with its evaluation callback: a separate question, not part of this.
    - **Picked (the user, 2026-12-22, of six): one layer to scale.** On the left x and Q, K, V, O; beside them gate, up and
      down, every rectangle in its true proportion; a white line walks through the one being multiplied. At the edge a
      strip of the layers, wide enough to read at a glance (22 px, the user: "a slightly bigger side strip"), and below
      the context's fill. The figures: tokens a second from the server, multiplications a token from the shapes. It
      says that the walk is a drawing, and how much slower than the machine.
    - Quiet, like the other three views; still when nothing is computed, and when animations are off. It must not take
      time from the model: a few frames a second, nothing on the graphics card while the model is there.
    - **Done with 207**, in NOX's window (`vendor/nox/src/views.hpp`, `gguf.hpp`): the sizes are read from the header of the
      model's file, eight pictures a second and only while it computes, nothing drawn when a server does not say what it serves.
    Checks: the shapes read from a small GGUF made by the test, a server that is not local (no file: only the pace is
    shown), a request that is stopped, and the processor time of the view.

207. **NOX and STRATA as Qt programs of their own, not Quickshell panels** (the user, 2026-12-22: "przepisać noxa na QT
    zamiast quickshella tak samo strata"). The way INDEX, WELES, LACQUER, PATCHBAY and LOCKET went: a C++ and Qt window,
    working without ZORIA, in a repository of its own and vendored here (as in 203).
    - **NOX.** The engine is C++ already (`tools/apps/nox*`, `zoria-nox`, one JSON object a line) and stays as it is.
      To write again: the window (`modules/panels/NoxPanel.qml`, `components/Nox*.qml`) and what `services/Nox.qml` does
      for it (the engine's life, unloading an idle model, the conversation, permissions). Actions on the desktop, the
      `zoria` tool and desktop.md stay with the shell and are asked for over its IPC; without ZORIA that mode is not
      offered. The view of 206 is drawn once, in the new window, so this comes before its code.
    - **STRATA.** `modules/panels/StrataPanel.qml` and `components/Strata*.qml`: the day, week and month, duties and what
      was played. Which program was in use is known only to the shell, so counting stays there and the program reads
      the same files; without ZORIA it has the duties and what was already recorded. Its look of 2026-12-22, picked
      by the user, is kept.
    - **NOX is done (2026-12-22):** plain widgets, `~/Projects/nox`, vendored in `vendor/nox`, built here as `bin/zoria-nox`.
      The user's pick of three: the conversation in the middle with its work as four small views at the side; a click makes
      one large, with the others under it. The cat stays. The panel, its drawings and the engine's sources are gone from
      here; the shell hands things over (`zoria-nox --take`, on its standard input) and answers `qs ipc call nox about`,
      `desktop`, `label` and `act`. The desktop can set NOX's mode and folder and start or stop a model, never what NOX may
      do nor where its model is. The old settings are asked for once, at its first start.
    - **STRATA is done (2026-12-22):** plain widgets, like the others, under its own name: `~/Projects/strata`, vendored in
      `vendor/strata`, built here as `bin/zoria-strata`, in the look picked on 2026-12-21. The shell counts, reminds and
      forgets; the window reads the same files, watches them, and asks `qs ipc call strata about DAY` what is kept, where
      the words go and what the calendars hold. Without a desktop it has the checklist, the habits and the words. The
      panel and its drawings are gone from here. `tests/strata_desktop.py`, `tests/test_strata_vendor.py`.
    - **Kept through the change:** settings, conversations, STRATA's records, the shortcuts and the launcher entries. The
      panels go only when the programs do everything the panels did, one at a time, STRATA first (it is smaller).
    Checks: the existing `tests/nox_*` and `tests/strata_*` against the new windows, each program alone in an empty home,
    and the shell with the program missing.

208. **SIPHON: parts of a recording, and a program of its own** (the user, 2026-12-22: "siphon nie pozwala na timestampy",
    then "wydzielenie siphona i noxa z shella"; NOX is 207).
    - **Done (78dc760). Times.** FROM and TO stand under the link, not behind a CLIP button; the time a link carries
      (`?t=90`, `t=1m30s`, `start=` and `end=`, `#t=10,20`) is offered beside them, never taken unasked; `1m30s`, `90s`
      and `1:30-2:45` are understood (now `src/rules.hpp` of the program). Tested on a local
      recording; a streaming site is still to be tried.
    - **Done (2026-12-22). A program.** SIPHON is a C++ and Qt program of its own (`~/Projects/siphon`, carried here as
      `vendor/siphon`, built as `bin/zoria-siphon`). The user picked "A + B" of four sketches: a quiet list, a line for each
      download, and, when the link's site says it is a recording and how long it is, the recording drawn with two ends to
      pull (or the arrow keys, or the times typed). The queue and its downloaders are the program's: they go on with the
      window closed and when the shell restarts. It keeps the queue in `$XDG_RUNTIME_DIR/siphon.json` while it runs; the
      bar's chip, CART, PATCHBAY and ZORIAFS read that (`services/Downloads.qml`), and links, clicks and TRAWL's reports go
      to it through `siphon --do`, in the order they were said. The old panel is gone.
    - The download folder and how many run at once are at the foot of its window; it took over what the shell's settings said.
    - Without ZORIA: all of it works; yt-dlp, ffmpeg, aria2 and curl are used when they are there.
    Checks: the project's own `test_core.py` and `test_window.py`, `tests/test_siphon_shell.py` (orders in their order, a
    download that outlives the shell's restart, the program missing) and `tests/test_siphon_vendor.py`. **Open:** a real
    streaming site, by hand; the project is local only, no public repository yet.

209. **Done 2026-12-22. The rabbit gets a name, and a new tamagotchi** (the user, 2026-12-22: "do roadmapy nazywanie królika … i nowe
    tamagotchi"). Follows the desktop hare of 62, 108, 115, 118, 119 and 149, which stays off by default.
    - **A name.** You name it: asked once, when it first comes out, on its card, never as a window that waits; it can be
      changed or left empty there later. The card, the menu and what NOX or a notice says of it use the name. It is kept
      with its save and stays when it is hidden, when the preset changes and after an update.
    - **A new tamagotchi.** The pet drawn and thought out again rather than more buttons on the card of today: how it lives
      through a day, what it asks for and how you look after it. Mockups first, picked by the user, then code. What must
      stay from 62: it never dies or punishes being away, never makes a sound or a notice unasked, and hiding it stops its
      timers.
    - The save of today's rabbit is carried over.
    - **Built** (three mockups shown, A "the burrow" picked): a click on the rabbit opens its burrow under the desktop
      (`modules/desktop/Burrow.qml`; the life itself in `burrow.js`, the drawing in `hareShape.js`). Each day digs a room and
      leaves one thing in it, a tune played that day and what you give it lie there too; a whole absence is one room. One wish
      at a time, no meters. It sleeps in the early afternoon and digs at night. The name is a setting (`hareName`), so
      Settings and the burrow both change it. `qs ipc call rabbit toggle` for a key of your own.
    - **More of a life, 2026-12-22** (mockups shown, all three taken: "koduj wszystkie trzy"; `.work/rabbit/burrow2-*.png`).
      *Finds of the day* (`HareDay.qml` hears, `burrow.js` keeps): a job or a build over three minutes leaves a bolt, a
      download a shell, screenshots a strip of film, fifteen notices a stamp, work after midnight a candle end, a processor
      at 80 °C for five minutes an ember, music a tune, a day with none of it a mushroom. Only the kind of thing is kept.
      A long command typed in a terminal is seen only when it is a build tool `zoria-helper jobs` knows. *Life*: the rabbit walks
      between the rooms, comes to the one you click, carries what you gave it to its nest (the room of the last two days with
      the most gifts; kept until it is four days back) and sleeps there; what a day left is never moved. After an hour away
      it comes out of the ground and stands up. *Clothes*: a hat, nightcap, headphones or glasses; a scarf, jumper, cloak or
      bell, drawn on the same grid for all poses; under a hat or nightcap the ears hang. `hareHead`, `hareBody`,
      `hareDresses`, in Settings and in the burrow's wardrobe.
    - **More clothes, and more to do with it, 2026-12-22** ("koduj ubrania z kolorami i interakcje bez paczki"; mockups
      `.work/rabbit/more-*.png`). *Clothes*: a pointed hat, beret, helmet with a lamp, hood, wreath and crown; a raincoat,
      satchel, ruff and a moth's wings; one colour (`hareDye`) for the scarf, jumper, beret, cloak and hood. It takes the
      lamp by itself when it digs. *A hand on it* (`HareTouch.qml`): the pointer drawn slowly over it strokes it, which is
      the company it asks for. *Picked up*: dragged, it hangs from your hand over the whole desktop, falls to the floor
      where you let go and stays about there (`home` in its save). *Called* by a double click on the bare desktop, where a
      single click does nothing (`Menus.called`). *The ball* (`HareBall.qml`): thrown in the burrow it rolls down to a room
      and the rabbit brings it back. *Hide and seek*: it hides behind a heap of earth in one of the rooms you see. Left out
      by choice: a file dropped on it as a parcel.
    Checks: a name with Polish letters, an emoji and an empty one; an old save read by the new pet; the processor time while
    it sleeps and while it is hidden.

210. **NOX: bringing it together and testing it** (the user, 2026-12-22: "scalenie testy"). The program of 207 becomes the
    one NOX in ZORIA and its old panel goes; its tests run with ZORIA's: in a private session, with every place it is
    offered in, then with a real model on the user's machine.

211. **Terminal programs as applications** (the user, 2026-12-22: "daj jasne ładne fajne Tui as apps"; two looks shown,
    the plain application window picked, with a page in Settings).
    - **Done.** Settings → Apps → **Terminal apps** lists the installed terminal programs, each with a switch, and adds one
      by name and command. Switched on it opens in a window with its own name, icon and place in the dock, in the
      preset's colours, which an open window follows (`tools/helper/tapps.cpp`, `services/TerminalApps.qml`). The
      program's own entry is not touched; one of yours is kept aside and put back.
    - **Found on the way.** An entry with `Terminal=true` (btop, vim) clicked in the launcher, the dock or anywhere else
      in the shell started with no terminal and was never seen. Everything starts through `services/AppStart.qml` now.
    - **Open:** a strip of the program's keys under the window (the other look shown), if it is ever missed.
    Tests: `tests/test_terminal_apps.py`, `tests/terminal_apps.py`.

212. **Done 2026-12-22. Settings opens faster** (the user: "należałoby zrobić szybszy startup ustawień"). 2.2 s to its window
    before, 0.8 s after, on the same machine: the window built every page at once, seen or not; now a page is built when it
    is first turned to and kept (`modules/settings/LaterPage.qml`). A panel opened again while it is still closing starts
    again instead of being lost (`services/Panels.qml`). The Icons page lists the themes in a second instead of ten (it looks
    only in the folders a theme names). `tests/settings_start.py` measures it and `--pages` walks them all.

213. **Done 2026-12-22. Answering from a notification** (the user: "daj opcje że jeśli komunikat jest z vesktopa telegrama
    etc mogę na niego odpowiedzieć z powiadomienia"; mockup shown, "dajesz wg makiety").
    - A program that takes an answer with its notice (Telegram; the `inline-reply` action) has REPLY on the card, on screen
      and in the history. Enter sends, Shift+Enter starts a line, Esc closes the field and keeps the text. While it is
      written the card does not run out or move; if the program takes the notice back, the text stays and can be copied.
    - Discord's clients (Vesktop and others) take no answer on Linux: OPEN brings the conversation up and puts the text in
      with one Ctrl+V (`zoria-helper paste`, the compositor's virtual keyboard), once their window has been in front for
      0.6 s. Enter is never pressed; if the window does not come, the text is in the clipboard and the card says so.
      Nothing uses a Discord account or token.
    - **Found on the way.** `wtype -M ctrl -k v` opened Wayfire's task list: its first key has Esc's code, so it was
      Ctrl+Esc. `Windows.focusApp` matched every window when a notice gave no desktop entry.
    - **Not tried:** the real Telegram, Vesktop and KDE Connect; Plasma (it has no such keyboard: the text is copied).
    Test: `tests/notif_reply.py` (Wayfire, Hyprland, the history).
214. **Done 2026-12-22. One menu for the same thing** (the user: "szersza integracja komponentów shella"; mockup shown, "dajesz
    jedno menu i brakujące cele wg makiety").
    - A file, a link or a text has the same entries in a notification (its links and paths are underlined; ⋯ for the whole
      text), in the launcher and in the clipboard's history (right click, Shift+F10, the Menu key). They come from STYX's
      rules (`zoria-helper styx`, `services/Things.qml`), each with the name of the program that does it; NOX is last, and
      gone when it is switched off for right clicks.
    - New targets: a task in STRATA on the day and time the text names, a note in SCRIBE, a reminder in HOURGLASS (a second
      menu asks when), the file in its folder. A rules file written before them has ZORIA's own rules for them.
    - **Found on the way.** `main.cpp:42` opened in WELES without going to line 42: the line was cut off, and WELES took none.
      It takes FILE:LINE[:COLUMN] now. "Send to NOX" from the clipboard sent the row's shortened text, not the entry.
    - **Open:** the same menu in INDEX, TRAWL and WELES; what is selected offered by the launcher on a key.
    Tests: `tests/test_things.py`, `tests/things.py` (Wayfire).

215. **Done 2026-12-22. Your identity in GHOST** (the user: "daj do panelu ghost opcjonalną tożsamość i do launchera"; the
     scan picked from three sketches, then the launcher's with one scanner in the window). Your picture in grey with
     faint scan lines (points at first: "awatar w launcherze i control panelu ma za mocny efekt"; the photograph
     picked from four strengths) between corner marks with one pass of the beam, and what the system knows of you: name, login, machine, uptime.
    - CONTROL: a strip under the title (`config.controlScan`, off unless asked for; the tonal CONTROL greets instead).
    - The palette launcher: the card became a part of the window, top to bottom behind one line. Its picture is a choice
      (`config.launcherScanShows`): the program's icon, your portrait, or your portrait until you type or pick a row.
    - A click on the portrait chooses another picture; without one it is the initial.
    Tests: `tests/control_scan.py`, `tests/launcher_scan.py`.

216. **TRAWL as a whole browser** (the user, 2026-12-22: "zrób z trawla pełnoprawną przeglądarke"; three windows shown,
    chosen: the tabs at the side as a tree, with one field under Ctrl+L). TRAWL 0.2.
    1. **Done 2026-12-22. The ground:** tabs as a tree with groups, pins and sleep (above the page instead, by a
       setting); the field (addresses, open tabs, history, bookmarks, commands after `>`); closed tabs brought back with
       their past; the session whole; private windows; permissions asked in a bar and kept by site; certificates asked
       about; history, bookmarks, downloads and settings in a drawer; find with a count; print, PDF, developer tools.
    2. **Done 2026-12-22. Ads and trackers:** its own blocker on EasyList and EasyPrivacy (fetched by TRAWL, not
       shipped): 87 000 rules read in 26 ms, 3 µs an address, 8 ms of hiding a page; by site, with a count. Not done:
       rules that run scripts (what YouTube's ads need).
    3. **Comforts.** Done 2026-12-22: two pages side by side (Ctrl+Shift+E), reading mode (Ctrl+Alt+R),
       bookmarks and history
       brought from Firefox, Chromium and their kin, bookmarks from and to a bookmarks.html (settings; tried on made-up profiles only). Passwords asked of the desktop's
       keyring (LOCKET, when it is the one that answers), filled only when picked, never kept by TRAWL.
    3a. **Retromodern** (the user, 2026-12-22: "zrób z tego full fleshed retromodern przeglądarke"; four pictures shown,
       "ta budujesz"). Done 2026-12-22: the start page of the sea with the moon as it stands and the bookmarks as buttons of
       88 by 31, by day in a light theme; the trawler that hauls while a page loads; the line at the foot; the dial of years
       (Ctrl+Alt+Y; web.archive.org is told the address only when it is opened); reading mode in the desktop's look, on
       paper, in amber; gemini:// and gopher:// with the servers known by their keys; sites followed by their feeds, with
       what came since yesterday on the start page; the question whether to keep a password after a sign-in.
    4. **With the shell and the system** (the user, 2026-12-22: "daj też integracje z shellem i systemem jako punkt"):
       - done 2026-12-22: the launcher finds TRAWL's open tabs and bookmarks (never a private window's, and no history: the
         user, 2026-12-22, "historii nie dawaj z launchera"); Enter goes to the tab (services/Trawl.qml, tests/launcher_trawl.py);
       - the bar's music card for what plays in a tab (the engine can announce it by MPRIS): called TRAWL, a press
         brings its tab; the microphone and camera in use shown in the bar;
       - "download the video here" hands the page to SIPHON; a selection or a page handed to NOX; the day's pages in
         STRATA, only if switched on;
       - INDEX as the window for opening and saving files, the portal for showing the screen, no sleep while a film
         runs (the engine asks the system for it: to be checked in a real session), TRAWL as the default browser from
         ZORIA's settings too;
       - TRAWL's tabs with the saved desktop sessions.

217. **Settings: a light redo** (the user, 2026-12-22: "na pewno do roadmapy redo settingsów lekki"). Before the
     freeze (the user, same day: "przed"), so it goes into release 14. The window stays what it is (a program of its own, a page built when it is first turned to,
     212); what changes is how it looks and how quickly a thing is found in it. First an inventory of the pages as they are:
     what is there twice, what sits on the wrong page, which names say nothing. Then mockups in two or three presets, the
     user picks, then code. No setting is removed and no key renamed without the user's word for each.
     **Done 2026-12-22** (the user picked A of three, "porządek w tym samym oknie"): the same window, put in order.
     - The sidebar: Presets, Mix and match, My changes, then five headings, one unfolded at a time, so it needs no scrolling.
     - "Behaviour" is gone: its settings went to Windows, Notifications, Lock and screensaver, Rabbit, Desktop and workspaces
       and so on. Themes joined Colours, Fonts joined Icons, Language and the calendars joined Date, Plugins joined Commands.
     - A page gathers settings from several groups (`settingsPages.js`: `homes`, `moved`, `pageOf`); keys, values and the saved
       file are as they were, and the old names of pages still open the right one. CIRRUS's Control Panel is unchanged.
     - The galleries of colour schemes and icon themes show six until asked for all; the note about config files is gone.
     Tests: `tests/test_settings_pages.py`, `tests/settings_start.py --pages`, `tests/keyboard_settings.py`.
218. **Done 2026-12-22. VESPER with tarot cards** (the user: "Vesper potrzebuje więcej charakteru"; mockups, then "dajesz 3"
     for the aces as sliders). Card frames, favourites and the way out as cards, a sword for the sound and a wand for the
     light, in VESPER, LANTERN and ASHEN (`config.arcana`; PRESETS D59). Test: `tests/arcana.py`.
219. **Done 2026-12-22. The window ring takes the right window, and its button can be moved** (the user: "czasami ring dostaje złe
     opcje"; on moving it to Super by default: "NIEEEE ale daj opcje aby go przenieść w ustawieniach"). Of two windows under the
     pointer the ring took the smaller one, also when it lay hidden behind; now the one on top (`front`, tools/helper/scan.cpp).
     Settings → Windows → Window ring: middle button (as before), Super + middle button, or off (`config.ringButton`).
     Found on the way: blocks written under the shell's earlier names (ReviSH, ZAIAC) stayed in `~/.config/zoria/wayfire.ini` and
     kept working; they go at the next write, with a copy in `wayfire.ini.before-cleanup`.
     Tests: `tests/wheel_pointer.py`, `tests/test_adapters.py`, `tests/test_helper.py`, `tests/test_installer.py`.
220. **Done 2026-12-22. The rabbit no longer flashes in the screen's top left corner when you pick it up** (the user: "królik potrafi
     podczas przeciągania pojawić się w lewym górnym"). Its small surface grew to the whole screen and showed its old picture in the
     corner meanwhile; now it stays small and a surface of its own carries the rabbit (`HareFlight.qml`). Test: `tests/burrow.py`.
221. **Done 2026-12-22. GHOST's lock screen is sharp and knows who you are** (the user: "do poprawki rozdziałka lock screenu w ghoście i
     tożsamość użytkownika na lockscreenie"). It was drawn at 640 x 360 and enlarged, so on a full HD screen every letter came out in
     steps; now each measure is worked out in the screen's own pixels. The frame shows your picture under the beam, with your name,
     login and machine beside it; without a picture the head of points stays (`components/GhostScan.qml`; also ABYSSAL and
     TUNGSTEN). Tests: `tests/lock_look.py`, `tests/lock_session.py`, `tests/test_qml_rules.py`.
222. **Done 2026-12-22. Every lock screen says whose it is** (the user: "ta, koduj obrazek z nazwą", from a mockup of two). In the 25
     presets that hyprlock locks and that said nothing, the account's picture and name stand over the password field, square or
     round as the preset's corners are; without a picture the name alone. The shell keeps the middle square of the picture beside
     hyprlock's file (`scripts/avatar.sh lockface`), a preset change writes the file twice, and `scripts/labwc-lock.sh` takes
     `hyprlock-face.conf` while there is a picture. The 13 presets with a frame keep the login they had in it.
     Tests: `tests/test_adapters.py`, `tests/test_lock_script.py`, `tests/test_avatar.py`, `tests/lock_look.py`.
223. **Done 2026-12-22. The launcher finds files by their names** (the user: "koduj szukanie plików", from a mockup; the order is
     theirs: applications, files, the web). From two letters on, three files at most with their folder at the row's far edge, then
     "N more in INDEX". Names that begin with the words come first, then what was used lately. `zoria-helper find` reads the names of
     the home folder once when the typing starts and ends with the launcher: no index, no service, no file's content; hidden files,
     links, `node_modules`, `build` and other drives are left out. Enter opens a file in its program and shows a program or a script in
     its folder, never starts it. What is found late no longer moves the selection, and a mouse lying still no longer takes it
     (`modules/launcher/keep.js`). Words like "node.js" get two rows, the page and the search. Tests: `tests/launcher_files.py`,
     `tests/test_find.py`, `tests/test_launcher_keep.py`, `tests/launcher_trawl.py`.
224. **Bars on the left and right, and an edit mode that does what Plasma's does and more** (the user, 2026-12-22: "do roadmapy
     poprawki edit settings wyglądy barów po lewej i prawej stonie użytkownik ma móc robić to co w kde plasma i więcej"). After the
     freeze. It goes on from 175 (the edit mode, the bar on a side) and 182 (laid out as Plasma's); nothing is started anew.
     First an inventory: every preset's bar on the left and on the right, side by side, and Plasma 6's panel settings one by one
     against ours. Then mockups, the user picks, then code.
     - **The look of a side bar.** Today it is the top bar's groups stood in a column, as wide as the widest block (up to 168 px)
       and scaled down past that. The task strip, the centred clock, the ribs and the ornaments are left out. Wanted: a form of its
       own in each bar style: narrow (icons only) and wide (icons with names), a clock in two lines, workspaces and tasks in a
       column, the tray in a grid, corners and lines on the side that faces the screen; left and right as mirror images.
     - **What Plasma's panels do, all of it by hand in the edit mode:** drag the panel to another edge or screen, drag its
       thickness and both ends of its length, put widgets in by dragging and take them from one panel to another, spacers that
       stretch, alignment, floating or not, opacity, always shown, hidden, giving way to windows, several panels on one edge,
       a copy of a panel. Whatever of this is there already is only checked.
     - **And more:** the change shows at once with one Undo for all of it (there today); a side bar that is narrow and opens wide
       under the pointer; a layout of one's own saved by name, beside Islands, Taskbar, Top bar + dock, Side rail and Side bar; a
       different bar for each screen; every one of these also by keyboard.
     - A preset still sets its bar, and an older settings.json looks as it did.
225. **Done 2026-12-22. The package updates under a running shell without an error** (the user pasted "Failed to load configuration
     … Composite Singleton Type Scan is not creatable" after installing release 15). Quickshell loads at the first changed file, when
     half of them are still the old ones; it failed, kept the old version and showed its box. The installed shell now waits until its
     files have been still for five seconds and loads once (`shell.qml`; a checkout still shows every edit at once), and the
     package touches the shell's file at the end for the shells of release 15 and older, which do not wait. The picture's light is
     a file of its own, and no inline part may have the name of a file. Tests: `tests/update_live.py`, `tests/test_qml_rules.py`.
226. **Done 2026-12-23. The rabbit's kettle and fishing rod** (user, 2026-12-22: "po freezie koduj królikowi czajnik i wędkę", then
     "koduj czajnik i wędkę lokalnie"). As drawn (`modules/desktop/HareChore.qml`); the wardrobe (antlers, plague mask, sou'wester,
     cloak of stars) was not picked. A job has its kettle after a minute, a larger fire after five, one of the shell's own or a build
     in a terminal; a download its rod after three seconds. What is ready waits two minutes for the click. Found on the way: the jobs
     view went on calling a job that had ended "running". Test: `tests/hare_work.py`.
     - **Kettle.** While a long job runs, the rabbit sits by a kettle on a small fire; the longer it takes, the bigger the fire. Done:
       the kettle steams, the rabbit gets up, the job's name and time stand beside it, and a click opens that job.
     - **Rod.** While something downloads, the rabbit fishes in a hole in the ground: the line is deep at the start and the catch rises
       with the progress. At the end it is a shell, which goes to the burrow as finds do today, and a click opens the folder.
     - Both work by themselves while the rabbit is on, are not seen in full screen, and save nothing but the kind of the find. The
       rabbit keeps the clothes it has on; the sou'wester in the drawing belongs to 3.
227. **Done 2026-12-22. One rare crash of the shell less** (a private session's shell fell at 19:34:55; found in the round after). The
     crash dump names the place: `QQmlDelegateModel::event` of Qt 6.12.1 freed an entry of its list twice, for the Repeater in
     `components/ShadowRings.qml` under a box of the bar. It did not come back in 40 starts on crowded cores nor outside the shell,
     so it is a race in Qt that is not proven gone, only this place of it. The rings are now made by hand, without a Repeater,
     and only once the shadow is seen: before, every box of every preset carried fourteen hidden rings for a glow that two kinds of
     surface show. The picture is the same to the pixel. Test: `tests/test_qml_rules.py`.
228. **Done 2026-12-22. The launcher looks inside one folder** (the user: "ta, wariant z folderem jako etykietą", from a mockup of two).
     Tab on a folder's row goes into it, and the folder stands as a label in the field; "~/Do" offers the folders it may become, and
     "~/Documents plan" is the label and a word. There: only its files and folders and those below, eight at most and "N more in
     INDEX", without words its newest files; Tab goes deeper, Backspace in the empty field leaves. Nothing found: one row that looks
     for the same words in the whole home folder. A folder's name with a space in it is never cut while a longer one may be meant
     (`tools/helper/find.cpp`). In every look with a field, also the two-pane menu, which now begins empty each time and keeps the
     selected row when something is found late. Tests: `tests/launcher_files.py`, `tests/test_find.py`.
229. **Done 2026-12-23. A file goes from the launcher straight into a window** (the user: "ta, wariant ze znikającym launcherem", from a
     mockup of two). A file's or folder's row, held and moved, hangs by the pointer; the launcher is gone from sight, and the window
     it would go to has a frame and its name. The program gets the file's address and decides (a chat attaches it, WELES opens it);
     the file stays where it is, and a script is never run. Beside the windows, or Esc: the launcher is back with the same words.
     In every look with rows (`modules/launcher/Carry.qml`). The shell cannot see the pointer meanwhile, so `zoria-helper carry` asks
     Hyprland or Wayfire; on labwc and KDE the name by the pointer is all there is. Wayfire keeps Esc from everyone during a drag, so
     the key is bound for that long. Hyprland does not say whether a window took the file: over a window the launcher closes, also
     when the program refused it. Tests: `tests/launcher_drag.py` (Wayfire), `tests/test_helper.py`; Hyprland was checked by hand.
230. **Three things Wayfire already does and ZORIA did not ask for** (the user picked, 2026-12-23).
     **Done:** a sandboxed program (Flatpak, anything behind the security context) no longer reaches the protocols that read the
     clipboard, take pictures of the screen, type or move windows; the portals stay its way to them.
     **Open:** a switch, off by default, with which a window that opens while you type waits. Wayfire's own `focus-steal-prevent` did
     not hold the keyboard for a newly opened window in the test of 2026-12-23, so it needs another way.
     **Open, help wanted:** `preserve-output` puts windows back on a monitor that was unplugged and comes back. It needs somebody
     with a second monitor to try it. Tests: `tests/wayfire_guard.py`, `tests/test_adapters.py`.
231. **CIRRUS: glass that bends light** (user, 2026-12-23: "zrobić true glass dla cirrusa z załamaniem bardziej przestrzenny"). The panes
     of CIRRUS refract what is behind them at their edges and have a thickness, instead of only blurring it. Mockup first. To be found
     out: Wayfire blurs a whole surface by a namespace rule and has no refraction, so this is a plugin of our own (as zoria-deco is),
     with a plain fallback elsewhere; what it costs on the integrated graphics is measured before it is a default.
232. **A smoother launcher in the glass presets** (user, 2026-12-23: "płynniejszy launcher w glass"). Measure first: the time to the
     first frame, frames dropped while it opens, while you type and while the list scrolls, in CIRRUS, LAGOON and STARGLASS against
     STANDARD; then the slowest of it.
233. **Done 2026-12-23. Wallpapers as their own program: SCRIM** (*Scenes, Curated Records & Images in Motion*; `~/Projects/scrim`,
     shipped from `vendor/scrim`; tests: its own, `tests/test_scrim_vendor.py`, `tests/scenes_desktop.py`). As built: sources are
     Wallhaven (safe pictures only), Wikimedia Commons, NASA, the Met and the Wellcome Collection, all without a key and off until
     switched on. Left out after reading their terms: Unsplash and Pexels (no wallpaper programs), Pixabay (a key, and small
     pictures only), Openverse (ten searches a day), the Art Institute (its picture host refuses programs). Not yet: a signed set
     of ZORIA's own, a picture per screen, the Rijksmuseum, the Smithsonian and Polona. What was asked (user, 2026-12-23: "oddzielna apka do tapet plus pullowanie tapet curated tapety"). Like INDEX
     and the others: a repository of its own, vendored here. Your folders, and a curated set that is fetched only when you ask, with
     the author and the licence of each picture shown; only pictures whose licence lets us hand them on. Name, icon and look are shown
     before any code; where the curated set lives and who picks it is the user's to say.
     **It draws the wallpaper itself** (user, 2026-12-23: "dodaj też tapety animowane i program do tapet specjalnie aby nie trzeba było
     reloadować shella za każdą tapetą"). Today the shell draws it: another picture is only swapped, but a scene that moves is code of
     the shell, so a new one means loading the shell again. The program has a part of its own on the background layer, and a living
     wallpaper (235) is a folder with a description, pictures and a shader: put there, it can be chosen at once, and one that fails
     takes neither the shell nor the picture before it along. The shell keeps the clicks on the desktop, the widgets and the rabbit,
     tells the program the preset, the screens and when to rest, and draws the still picture itself when the program is not there.
     Plasma keeps its own wallpaper, as now.
     **Where the pictures come from** (user, same day: "źródła do tapet curated tapety"). Sources that can be switched one by one, all
     off until you ask, with a search and "keep this one": your folders; ZORIA's own set, a signed list with author, licence and
     checksum; and open collections to look into first: NASA, Wikimedia Commons, the Met, the Art Institute of Chicago, the
     Rijksmuseum, the Smithsonian, the Wellcome Collection (old medicine and alchemy, for VESPER) and Polona. To be read before any
     is built in: each one's terms, whether it wants a key, and what it learns about you. Sites whose pictures carry no licence are
     never in the curated set; an address you paste yourself is yours. Shaders from the web come in only with a licence that allows it.
234. **Done 2026-12-23. SYSADMIN is a program of its own** (user, 2026-12-22: "admin panel jako oddzielna aplikacja w Cpp również", and
     2026-12-23 on the key: "ta, Meta+, ma otwierać nowego SYSADMINA"). C++ and Qt Widgets, a project of its own
     (`~/Projects/sysadmin`), shipped from `vendor/sysadmin` like STRATA and NOX: tasks as people see them, services, disks,
     containers, the network, packages, DIAGNOSTICS, and two terminals under them. `Meta+comma`, the bar, the dock, the menus and the
     launcher all go through `services/Sysadmin.qml`; the panel inside the shell stays for a shell without the program
     (`ZORIA_ADMIN_PANEL=1` keeps it for its tests). Whether NOX may be asked from there is still Settings' to say. Tests:
     `tests/test_sysadmin_vendor.py`, `tests/sysadmin_desktop.py`, and the project's own.
235. **Done 2026-12-23 for GHOST, REDLINE and SACCHARIN. Living wallpapers, pixel art and shaders** (the other presets keep their still
     pictures until a scene of theirs is drawn and picked. Measured on the integrated graphics at 1920x1080: 0.5 to 1% of one core,
     2 to 6% of the card, nothing at rest) (user, 2026-12-23: "animowane pixel/shader tapety np do ghosta miasto z latającymi
     samochodami do redline wizualizacja liczenia macierzy etc"). A scene per preset that moves by itself: for GHOST the city with
     flying cars between the towers, for REDLINE matrices being multiplied, seen as they are counted; other presets get a scene of
     their own. Today only details of the bundled pictures move (candles, server lights, neon signs: Settings → Appearance →
     Wallpaper); this is the whole picture. Drawings of every scene first, then the user picks. They rest where those details do: on
     battery, during a lock, with reduced motion, behind a fullscreen window, and each has a still frame for the lock screen and the
     login. Measured before one is a default: the time of a frame and the power it takes on the integrated graphics, at a low frame
     rate, since pixel art does not need more. Belongs with the wallpaper program (233), which would show and choose them.
236. **Done 2026-12-23. Speaking instead of typing** (the user: "ta, koduj pasek na dole, zacznij od noxa", from a mockup of two). A key
     held, or the microphone in the launcher's field: a strip at the bottom listens and says which window the words go to; let go,
     they stand there. Pressed for a moment, it listens until Enter; Esc throws it away. Nothing is sent by itself: no Enter is
     typed, and the launcher waits for yours. NOX's program listens (`zoria-nox --listen`, whisper.cpp with a model of your own),
     on this computer, and the sound is never on the disk. The words are typed only into the window that was spoken to; with another
     one in front they go to the clipboard. The lock, password prompts and managers, the settings and LOCKET are not spoken to; a
     password field inside another program the shell cannot know. `zoria-helper type` types them with keys of its own, any letter
     (`tools/helper/paste.cpp`); Plasma has no virtual keyboard, there they go to the clipboard. The key is Super+M
     (the user: "ta, ustaw Super+M jako skrót do mówienia") on Wayfire, Hyprland and labwc; on Plasma Super+M stays the media panel,
     and "speak" can be given a key in TUNER, SHORTCUTS. Tests: `tests/voice.py` (Wayfire, a stand-in microphone), `tests/test_adapters.py`;
     Hyprland was checked by hand, labwc and Plasma not.
237. **Taking back what was said** (the user, 2026-12-23: "pewka", for the roadmap, not to be coded yet). For a few seconds after the
     words are typed the strip stays, and Esc takes exactly those words out of the window again. To be found out: the shell does not
     see what you type in the meantime, and it must never delete a letter that is not its own, so with any doubt (another window in
     front, a key pressed since) it does nothing; and Esc belongs to the program, so it is taken from it only while the strip says so.
238. **Reading aloud** (the user, 2026-12-23: "ta ale to musi iść lepiej niż espeak", for the roadmap, not to be coded yet). Text
     selected in any window, a key held, and the computer reads it, on this computer, without the network. The condition is the
     voice: clearly better than espeak, in Polish and in English. So first a comparison by ear of voices that run locally (Piper and
     what else there is by then), the same sentences from each, with how long they take to begin and what they weigh; the user picks,
     or nothing is built. A voice is downloaded only when you say so, with its licence shown.
239. **Closed 2026-12-23. The login screen (SDDM)** (the user, after a restart with package 18: "sddm nadal nie działa poprawnie do
     zapisania"; an hour later, asked what was wrong: "już działa"). Nothing was changed for it in between. Seen that morning: the theme
     `zoria`, no fault in its log, the picture and the colours the user's own files in GHOST's look. If it comes back, look first at
     what the files hold before the login, since every login writes them again.
240. **Fractal tiling out of squares, on Wayfire** (the user, 2026-12-23: "o do dodania fraktalny tiling na wayfire z kwadratów", for
     the roadmap, during the complete freeze: not to be coded before it is lifted). **The spiral, picked
     by the user the same day** ("bierzemy spiralę"): the largest square that fits goes to one window, the largest in what is left to
     the next, and so on inwards (on 1920x1080: 1080, 840, then 240s). Not taken: a square divided into four, and each of those again.
     The drawing comes first all the same. To be settled in the drawing: which window gets the big square (the newest or the one in front), what fills the
     strip that is no square, the smallest square a program can still live in (SYSADMIN wants 1000x600) and where the rest go then,
     and how it moves when a window closes. Wayfire's own `simple-tile` only splits in halves, so this is a layout of our own: first
     look whether the helper can place the windows over IPC, before a plugin of our own is thought of (a new plugin never goes into
     the running session). Belongs with 65.
241. **Done 2026-12-23. The welcome, drawn like a terminal program** (the user: "welcome panel, który cię greetuje możliwościami wyboru
     tapety customizacją etc typu TUI", then "ta, koduj panel powitalny, teksty wymyślmy na żywo"). `modules/help/Welcome.qml` and a
     file for each page; the words alone in `modules/help/welcomeText.js`, still to be gone through with the user. Unlike the
     pictures: no switch for sounds (the shell has none) and none for another wallpaper every day (that is SCRIM's own); instead
     "wallpapers that move". Tests: `tests/welcome.py`, `tests/test_welcome_text.py`.
242. **Done 2026-12-23. The shell mends itself when the message bus is started afresh** (the user: "wave się zawiesił … pokazuje stary
     track", then "dodaj samonaprawę do paczki 24"). The kernel, out of memory, had ended the session's services; the bus came back,
     and the shell stayed on the dead one: an old track, a still wave, no notifications and no tray, and a reload does not help.
     Now `zoria-helper bus-watch` (`tools/helper/bus.cpp`) sleeps on a connection of its own; once a new bus answers, the shell
     quits and the session starts it again, but not while the screen is locked or a recording runs. Test: `tests/bus_return.py`.
243. **Done 2026-12-24. No watcher of the windows stays behind when the shell loads anew** (the user: "popraw też te stare procesy
     śledzące okna"). The session has SIGPIPE ignored, so `zoria-helper wf state-watch` and its like went on writing to nobody; about
     thirty had gathered in one evening. They wait in `waitInput` (`tools/helper/common.cpp`) now, which ends them once nobody reads
     them. Test: `tests/test_helper.py`, class Watchers.
244. **Edit Desktop as Plasma's: act on the thing itself** (the user, 2026-12-23: "bardzo skomplikowane menu tekstowe przebrane za GUI";
     the mockup in `~/Projects/pomysly/edit-desktop` accepted). Step 1, done 2026-12-24: the blocks of the bar, of your panels and of the
     dock are dragged where they stand (`modules/desktop/EditGrab.qml`), also into the middle of the bar and between panels; let go
     off a panel they are taken off; a panel is dragged to another edge; grips at its ends and on its inner edge. What a drag would do
     shows at once on the real bar (`DeskWidgets.tryOut`), Esc puts it back, letting go is one step of Undo. A block taken out of its
     group stands in `barOrder` as "@clock" (`modules/bar/barLayout.js`), so a bar nobody touched is described, and looks, as before.
     New settings: `barMiddle`, `barSpan`, `dockBlocks`; `len` and `size` of a panel. Tests: `tests/test_bar_layout.py`,
     `tests/edit_grab.py`. Step 2, done 2026-12-24: small pictures beside the selected panel instead of the settings sheet
     (`EditStrip.qml`, `EditPicto.qml`), a shelf with live previews (`EditShelf.qml`), a copy of a panel, and the keyboard; the
     toolbar, the menus and the sidebar are gone. The bar hides as the dock does (`barVisibility`: always, autohide, dodge) and can be
     put away (`barOff`); new widgets: the day, sound, a folder. The dock counts the bar's room at the bottom once, not twice, and
     stands above a panel of yours there. Test: `tests/edit_shelf.py`. Step 3, done
     2026-12-24: the bar down a side, narrow (pictures, meters over a small bar, the clock in two lines) or wide (names, titles of the
     windows, meters with their numbers); its inner edge pulls it from one to the other (`barSideWidth`), and blocks that stand side by
     side are read as words are (`barLayout.js`, `read`). A window list of its own (`RailTasks.qml`). Tests: `tests/side_bar.py`.
     A crash was found on the way: Qt 6.12 takes the shell down when an item is destroyed while its picture is being drawn, so a drag
     changes nothing before its picture is there (`EditGrab.qml`, `hold`/`go`; `tests/edit_grab_storm.py`).
245. **Something like XPenguins** (the user, 2026-12-24: "dodaj coś w stylu x penguins", for the roadmap, not to be coded yet).
     Little figures that fall from the top of the screen, land on the title bars of windows, walk along them, climb the sides and
     tumble off when a window moves or closes. The old program itself is no use here: it draws on the X11 root window, which XWayland
     does not show, and it cannot see the windows of Wayland programs. So it would be ours: a layer that lets clicks through, and
     the places of the windows from the compositor (Wayfire's IPC gives them; other compositors to be checked). It should be off unless
     asked for, and stand still under a full screen window, on battery and with reduced motion. Who they are (rabbits, cats,
     something per preset) is open: a drawing first.
     Done 2026-12-24 as WPenguins, a program of its own (`~/Projects/wpenguins`, github.com/zoria-project/wpenguins, shipped here in
     `vendor/wpenguins`): penguins, after Tux. Here it is a switch (Settings, Effects; the desktop's menu can have it too;
     `qs ipc call penguins toggle`), off until asked for, in the preset's colours (`services/Penguins.qml`). It knows the windows on
     Wayfire; Hyprland and sway are open. Test: `tests/penguins_desktop.py`.
246. Done 2026-12-24: **the ZORIA set**, 39 more wallpapers (the user's words: abstract ones, a knot in the spirit of Escher, waves, a
     penguin in pixel art; "far out" ones after the CCRU; ten for the presets; mountains after `wireframe-horizon`, with no reticle), drawn by programs. A project of its own
     (`~/Projects/zoria-set`, github.com/zoria-project/zoria-set) with the presets' own pictures beside them; the 39 are shipped here in
     `vendor/zoria-set` (19 MB) and SCRIM shows them under ZORIA set. Test: `tests/test_zoria_set_vendor.py`.
