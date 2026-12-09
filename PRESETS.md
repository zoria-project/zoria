# ReviSH — Preset Guidelines

*Companion to `ReviSH SPEC.md` · written 2026-10-01 · status: working draft (rev 2: Wayfire + Hyprland, one desktop environment, all options in Settings)*

This file holds the full design guidelines for every ReviSH preset. It replaces the preset notes in the spec (§6.2, §9.2–§9.5) once Re-V0 has reviewed it.

---

## 0. Read this first

### 0.1 How to use this file

- **Part 0** (this part) holds rules shared by all presets, the two target compositors, the desktop contract, the Settings model and the preset template.
- **Parts 1–3** hold one section per preset. Every preset section has the same 14 subsections in the same order.
- **Appendix A** lists the changes this file implies for `ReviSH SPEC.md`.
- **Appendix B** lists open questions.

Status of the values in this file:

- All colours, sizes and timings are **proposals**. They come from the spec plus the historical look of each reference. I did not read the code.
- Where the code and this file disagree, check the code first, then decide which one is right.
- `[verify]` marks a claim I could not confirm from a primary source in this session. Check it before building on it.
- `[new]` marks an axis value, component or Settings knob that does not exist in the spec yet.

### 0.2 Decisions recorded for this file

| # | Decision | Source |
|---|---|---|
| D1 | The preset count drops from 17 to **16**. CDE is removed. (D12 later adds NOIR.) | Re-V0, 2026-10-01 |
| D2 | **MAXIMALIST stays as it is now.** It is documented, not redesigned. | Re-V0, 2026-10-01 |
| D3 | ReviSH builds **full desktop environments**. Each must feel "nativeish". | Re-V0, 2026-10-01 |
| D4 | Guidelines go in **one file** in the Project docs. | Re-V0, 2026-10-01 |
| D5 | Depth: all 16 presets get full guidelines. OCCULT and AERO also get phase plans. | Re-V0, 2026-10-01 |
| D6 | Values come from the spec and historical reference, not from reading the code. | Re-V0, 2026-10-01 |
| D7 | **KDE / KWin is off the table.** It is not a target and not a dependency. | Re-V0, 2026-10-01 |
| D8 | **OCCULT** is inspired by **Lovecraft, Fear & Hunger and Bloodborne**, and must feel like **a completely different style of computing**, not a themed desktop. | Re-V0, 2026-10-01 |
| D9 | **labwc is replaced by Wayfire.** Targets are **Hyprland + Wayfire**. (This supersedes the labwc part of D3.) | Re-V0, 2026-10-01 |
| D10 | **One desktop environment.** The whole quickshell must feel like one complete DE (like the complete Quickshell desktops others ship), with **parts the user can customise**. | Re-V0, 2026-10-01 |
| D17 | **The shell has its own icon theme, apart from KDE** (2026-10-01). A monochrome desktop theme (for example `char-white`) makes every shell icon a flat silhouette in the surface ink, which is dark on AERO's white start menu. Setting `shellIconTheme` (Settings → LOOK, "Shell icon theme (not KDE)", outside presets and resets) chooses another theme for the shell only. It is a state file (`revish/icon-theme`, written by `scripts/shell-icons.py`) that the session supervisor turns into `QS_ICON_THEME` at every start; the shell quits once so that it is started again with it. kdeglobals, qt6ct and Plasma are never read or written for this, and the recolouring follows the theme the shell really uses. | Re-V0, 2026-10-01 |
| D17b | **Public display names are neutral** (2026-10-02, answers Appendix B #2). IBM 3270 → **MAINFRAME GREEN**, MS-DOS → **VGA BLUE**, AERO → **FRUTIGER** (renamed **SKY GLASS** by D20), NEXTSTEP → **SLAB WORKSPACE**, WINDOWS 3.1 → **PROGMAN**, AMIGA WORKBENCH → **DRAWERS**, BLACK/RED BSD → **BLACK/RED**. Internal ids and the old names still resolve (`ibm-3270`, `ms-dos`, `aero`, `nextstep`, `win31`, `amiga`, `bsd`), so saved settings keep working. The colour packs followed (AMIGA → COBALT BENCH, COMMODORE 64 → PURPLE BASIC, APPLE II → GREEN SCREEN). Descriptions and settings labels no longer name third-party products; a test guards this. | Re-V0, 2026-10-02 |
| D18 | **Session and scope** (2026-10-02). ReviSH is a session on **Hyprland and Wayfire** (D9). The look of the old KWin session is **irrelevant**: no golden screenshots are needed (Appendix B #3 closed) and KWin stays out (D7). The project is **not under version control** for now. Optional compositor plugins are installed by the user with `scripts/install-plugins.sh --yes` (it never uses sudo; where `hyprpm` is missing it says so and Hyprland keeps a plain frame). | Re-V0, 2026-10-02 |
| D19 | **PARTS and MY CHANGES are built** (2026-10-02, PRESETS 0.15). The settings have a PARTS page (eight slots, each taken from any preset: the Native frame and Toolkit slots reach the compositor and the toolkit through `apply.py source frame|toolkit`) and a MY CHANGES page (every knob that differs from the applied preset, reset one or all, save as my preset, export and import one JSON file). The applied preset's name is remembered (`config.presetName`). "Show expert options" and the first-run welcome are not built. | Claude, 2026-10-02 |
| D20 | **Before a first release** (2026-12-03). Licence **MPL-2.0**. AERO's public name FRUTIGER (a typeface trademark) becomes **SKY GLASS**; the old names still resolve. No product name anywhere the user reads (option labels, cursor themes, wallpapers, colour-scheme files; a test guards it). `revish-deco` (D14, Q16) and the greetd greeter (Q7) are **built** now, not deferred. No public release yet. | Re-V0, 2026-12-03 |
| D21 | **The shell is ReviSH** (2026-12-03): *R Versioned Interface SHell*, subtitled *ReviSH's Versioned Interface SHell* (recursive, as GNU). Written ReviSH, lowercase `revish` in paths, commands and the package; one-line places carry the subtitle form (a bare "R" reads as the R language). The codename RE-V1 / `re-v1` is gone; `scripts/rename-to-revish.sh` moved an existing installation. | Re-V0, 2026-12-03 |
| D22 | **The bundled apps** (2026-12-03). SEXTANT becomes **DRAGNET** (*Detached Reader And Gateway for the NET*), ZOETROPE becomes **GLOAM** (*Gallery of Local & Online Audio and Movies*); their folders move over on first start. Both now take the desktop's live palette and fonts (the shell writes `$XDG_STATE_HOME/revish/app-theme.json`; the apps watch it), which answers question 13 for now. Each app has a menu entry and a cat icon (white cat on black, one character each: a fisherman for DRAGNET, a cinema night for GLOAM, headphones for GRINDER); none is made the default by itself. **GRINDER** gets its panel back (it was never wired) and becomes a song tool: sections that inherit from the groundwork, a `song` line, ramps (`a>b`), chords and pads, stems, gapless playback that takes a save at the next bar. |
| D23 | **OCCULT and NOIR rebuilt** (2026-12-03). **OCCULT is the Grimoire**: a light book of vellum and iron-gall ink, rubricated in red. The bar becomes the left page of an open book (`barStyle: page`, `pageWidth`): the chapter (workspace) in blackletter with a roman numeral in the book's face, the chapters, an index of pinned apps with red versals, the folios (windows) open in the chapter, the hour, the date and the state in the margin; the right page lies under the windows (running head, folio number, the place's sigil). Faces: Crimson Pro and UnifrakturMaguntia (packaged fonts). Its menus take the book's serif (`occultMenuFace: book`); the parts that assumed a black page now take the theme's colours. Vitals shows the **Tree of Life** in place of the stick figure: ten sefirot with their planets, twenty-two paths lettered aleph to tav; Keter = cpu, Chokhmah = network, Binah = memory, Gevurah = heat, Tiferet = battery, Malkuth = disk. **NOIR is a desk late at night**, not a film set: warm dark wood, cream and amber, soft rounded surfaces, a floating panel at the bottom; on the desk (`deskWidgets`, `deskLamp`) a big quiet serif clock, the music playing and the newest note under a lamp's pool of light. No blinds, fog, marquee or brackets. |
| D24 | **OCCULT and NOIR taken out** (2026-12-03, the user's call after seeing both rebuilt). Eighteen presets remain. A settings file that still names either one starts again from STANDARD (`Settings.removedPresets`). Their chapters (15 and 17) are kept as stubs so the numbering holds; their full text and every file only they used are set aside in `.work/removed-occult-noir/`. What other presets share stayed: the centred clock and its fans (MIDNIGHT), live green (AURORA GLASS), the empty-desktop key hints, reduced motion. |
| D25 | **STANDARD gets the tonal language** (2026-12-03, the user's call: richer, more attractive, after the complete Quickshell desktops; "think what it means for a person"). What it means for a person, and what was built for each: *a glance, not a read* — the bar's state is in its glyphs (`barLabelStyle: icons`: the Wi-Fi strength, the volume level, the battery level; a number only where it is news, the battery's); *chunks, not a line* — the bar's groups sit on soft islands (`barIslands`), the workspaces are numbered pills, the current one wide in the accent (`workspacePills`; the number stays, it is the key); *calm, not alarm* — hover lays a faint tint, what is on sits in a soft accent container, nothing inverts, the destructive buttons turn red only under the pointer (`tonal`); *addressed, not administered* — CONTROL opens with your picture, a greeting and the date, the toggles are tiles that say what they are doing ("Connected", "Silenced", the network's name), the machine is four rings that warm to amber and red, an empty list says "You're all caught up" (`controlStyle: cards`); *words for people* — sentence case, no `//` headers or `[ brackets ]` under the tonal language (`Theme.say`, `Theme.tag`); *a place, not a strip* — the panel floats with the same gap and a soft shadow all round, and CONTROL, the menu and the notices line up with its edge. Your picture: `config.avatar` (outside presets), else ~/.face, ~/.face.icon or the account's; "Choose…" in LOOK, a click on the picture, or `action avatar PATH` (a copy is kept in the state folder; ~/.face is never written). Every branch is gated by its knob: the other presets render as before. Found on the way: applying a preset dropped the noPreset values from the settings file (fixed in `resetAll`). | Re-V0, 2026-12-03 |
| D26 | **Six families** (2026-12-03, the user's call: "too many presets"; nothing removed). The heads, in this order: **STANDARD** (Modern), **PORCELAIN** (Light), **SKY GLASS** (Glass), **PROGMAN** (Retro), **MAXIMALIST** (Cyberpunk), **SLAB WORKSPACE** (Workstation). Every other preset is a variant of one (`variantOf` in its file; `group` names a head's family): STANDARD ← GRAPHITE FLOW, MIDNIGHT; PORCELAIN ← POLAR LIGHT; SKY GLASS ← AURORA GLASS; PROGMAN ← DRAWERS, VGA BLUE, MAINFRAME GREEN; MAXIMALIST ← NEON NOIR, BLACKOUT, TERMINAL; SLAB WORKSPACE ← BLACK/RED, RIO. The gallery shows six cards with the variants as choices; all eighteen still apply by name. **MAXIMALIST is polished** (this supersedes D2's "stays as it is"): the same black HUD, palette launcher, ASCII meters, CRT and typewriter, now with cyan ink for what is live (`#36e8d8`), cool cyan-grey frames, amber warnings, Fira Sans Condensed headings and clock (packaged, unlike the DOS face it replaces, which lived only in one home folder), the workspaces as one row, subtler scanlines and grain; the old palette is the MONOCHROME colour pack. **Switching is fast**: a switch writes the next shell's settings and reloads at once; the new shell pushes the look out to GTK, Qt, the compositor and the terminal (2.0–2.6 s → ~0.4 s to the new shell in a headless session). | Re-V0, 2026-12-03 |
| D27 | **MAXIMALIST goes monochrome; two moods join it** (2026-12-03, the user's call; the rest stays). MAXIMALIST is the monochrome command deck: pure greys from `#050505` to `#ececec`, white hairlines and corner marks, white blocks for what is on, red (`#ff3b3b`) only for what is critical; the palette launcher, ASCII meters, CRT and typewriter stay, with D26's type and workspace row. Its family is labelled *Retrofuture* (a genre word, not a product's). Two variants, named for their mood and nothing else: **NET DIVE** — a dive into the net: teal black, aqua phosphor (`#3cffd0`), amber corner marks, text typed in as it arrives, a faint glow; **CHROME CITY** — a neon street at night: black, signal yellow (`#f5e600`) for what is on, hot red frames (`#ff3e4d`), yellow corner marks, a glitch on every arrival, Fira Sans Compressed headings. Only the mood and the conventions of the genre are used: no names, logos, type or assets of any work. Two small general knobs came with them: `theme.bracketInk` (the HUD corner marks' own colour) and the neon glow on HUD surfaces as well as glass (both off unless a preset sets them). Twenty presets in all. The adapters (frames, GTK/Qt scheme, lock screen) know both; STANDARD's frame and toolkit scheme were brought to its D25 palette on the way. | Re-V0, 2026-12-03 |
| D28 | **The six up front, a whole desktop each** (2026-12-04, the user's call: "too many presets", "not complete"; no setting removed). The gallery, the first-run welcome and the SKY GLASS list show the six; their variants are behind one switch ("Show the variants"), and a card shows a variant only while it is the look in use. Each preset has a **desktop picture of its own** (`config.presetWallpaper`, drawn by `scripts/build-wallpapers.py`: STANDARD a quiet dusk, MAXIMALIST a monochrome reticle deck, PROGMAN a slate weave, SLAB WORKSPACE graphite slabs; PORCELAIN, SKY GLASS and four variants had theirs) — the desktop shows it until you choose your own wallpaper (`wallpaperFromPreset`, outside presets; Settings → Wallpaper brings it back), and the gallery's cards show it. A **session screen** (Super+Escape, `ui:session`): lock, sleep, log out, restart, shut down, under the hour and your name, in the preset's own surfaces; what cannot be undone asks a second time. **Your events**: the helper (`revish-helper agenda`, once `scripts/agenda.py`) reads the .ics files and vdir folders your calendar app keeps (Evolution, Thunderbird, khal; nothing fetched or written), the clock's calendar marks the busy days and lists the chosen one, CONTROL shows *Up next* (`calendarSources`). Screenshot tests keep comparing the shell's surfaces (no preset picture there). | Re-V0, 2026-12-04 |
| D29 | **Motion and one menu** (2026-12-04, the user: "still missing the flair of the other Quickshell desktops"). Nothing pops any more: CONTROL glides in from its edge, the launcher rises from its panel (the palette grows in the middle), the session screen dims the room and grows its choices, the OSD rises and sinks, bar popups slide out of the bar, notices slide in from the right, floating panels settle in (`components/Reveal.qml`; a surface stays mapped while it leaves). The motion is the preset's: fluid glides long and soft, snappy is short, mechanical moves in a straight line, none cuts (the retro presets never moved); reduced motion keeps a short fade. **The menu for everything** (Super+Alt+Space, `ui:menu`): Apps, Look (the six presets, the desktop picture, colours from the wallpaper, night light), Capture, Toggles (each with its state), Setup (the settings pages), System, Learn — from the keyboard: arrows, Enter, Left to go back, typing filters. | Re-V0, 2026-12-04 |
| D30 | **The window scanner and the window menu** (2026-12-04, the user's pick from the retrofuture list; the two looks aimed at are MAXIMALIST and SLAB WORKSPACE, the column menu for the latter by the user's call). **Super+I** (`ui:scanner`) lays a transparent layer over every screen and marks each window in front where it is, with the load of its program: processor since the last second (100 = one core), private memory (anonymous pages: no double count across a browser's processes), open connections, time running, all over the window's whole process tree (`bin/revish-helper scan`, from /proc, `ss` and the compositor; read once a second only while it is open). The costliest window (a quarter of a core or more) stands out. It only looks. A right click on a window (or Enter on the chosen one, or **Super+Alt+I** for the focused window, `ui:winmenu`) opens that window's menu: Close, Pin (every workspace), On top, Kill (asks twice: TERM, then KILL after 2 s; never the compositor, the shell or another user's program), Move to a workspace, Float/Tile (Maximize where the compositor does not tile). `config.scannerStyle` picks the look: **hud** (MAXIMALIST and the default) corner marks, tags, a readout and a **wheel** under the pointer (Close at the top, Kill at the bottom, never side by side; Move puts out a ring of workspaces); **inspector** (SLAB WORKSPACE) dashed outlines, an **Inspector** panel and a **column menu** with a black title strip, raised cells, key letters at the right and a Workspace submenu beside it. What a compositor cannot do stays in its place, greyed (the positions never move): Hyprland has no always-on-top; Wayfire maximises instead of tiling; labwc and KWin say neither where windows are nor which process owns them, so there the scanner is a list with each program's load found by name (every instance summed), the menu offers Close and Maximize, and Kill is never offered on a guess. Checked in private Hyprland, Wayfire and labwc sessions (`tests/scanner.py`; `tests/test_helper.py`). | Re-V0, 2026-12-04 |
| D31 | **SONAR: who your programs talk to, what can be reached, the firewall** (2026-12-04, the user's picks: a look and Block host, a notice, inside the SONAR panel). The panel opens on a map: in most looks a **sonar** (this computer in the middle, each program a bearing, each host a blip as far out as its round trip is long, rings at 1, 10 and 100 ms; the host a program reached for the first time in the last ten minutes in the critical ink; a sweep unless motion is reduced), in the inspector look (SLAB WORKSPACE, `config.scannerStyle`) a **column browser**: programs, their hosts, the host. Under it the chosen host (traffic, connections, round trip, first seen) with **Block host** and **Scan process** (the window scanner on that program); **Who listens** (each socket waiting for others, judged against the firewall: reachable, some sources only, blocked, this computer only, reachable with no firewall) and the **firewall** (ufw: on or off, the default each way, the rules, SONAR's own marked). Blocking is staged; **Apply** runs `ufw prepend deny out to ADDRESS comment revish-sonar` (and `in from` where incoming is allowed) through pkexec, one password question per rule; Revert drops what is staged; SONAR's blocks can be taken back the same way. Nothing runs as root otherwise (ufw's files in /etc are readable by anyone). With the panel closed a look every 20 s finds the hosts a program reaches for the first time and tells about them (`config.sonarNewHosts`, on; at most a notice a minute, a program at most every ten minutes; browsers and other wanderers stay quiet; the notice has **Show in SONAR** and **Not for PROGRAM**). The interface graphs stay below; the per-process connection bars went (the map has them). (`tools/helper/sonar.cpp`; `tests/test_helper.py`, `tests/sonar_panel.py`.) | Re-V0, 2026-12-04 |
| D47 | **RAVEN: files between your own computers** (2026-12-05; the user's choices: a light program of ReviSH's own rather than a wrapper around someone's protocol, and its name, Rapid, Autonomous, Verified Exchange over Networks). Autonomous: each computer says "I am here" every three seconds to its own network's broadcast address only, never further; one unheard for twelve seconds is gone from the list. Verified: a connection is TLS 1.3 between two certificates the computers made for themselves with openssl (no cryptography of RAVEN's own); a device is its certificate's fingerprint. A sender connects only to the fingerprint that was announced (another device answering at that address gets nothing), and the first time two meet both show six digits made from both fingerprints, to compare before anything is offered; accepting remembers the device, FORGET takes that back. Nothing arrives unasked: an offer names the files and their size and waits for ACCEPT; a name is only a name (no folder, nothing hidden), a taken name gets " (2)", each file's SHA-256 is checked and a file that does not match is not kept, nor one longer than was offered. It is off until switched on: no port open, nobody sees the computer. | Re-V0 + Claude, 2026-12-05 |
| D46 | **NOX: what it is for and what it may do** (2026-12-05, the user's list). Three jobs, one switch in its panel: CHAT (as before), DESKTOP (the desktop agent, first of the two asked for) and CODE (a project); each has its own instructions and a change of job starts a new conversation. What it may do is three settings, each ask, allow or never: changing files, running commands (always inside bwrap), and reaching a path outside its folder. Never is not a refusal after the fact: the tool is not offered to the model. A path outside asks apart for reading and for writing; "always" grants that folder until the conversation ends or its chip is clicked away, and bwrap then binds it (read-only unless granted to write). The desktop agent still acts only through desktop.md's list and every action still waits for a click; two kinds are made on the spot and checked against what the page showed: window:focus|minimize|close:N and launch:ID (an installed application's id: no command line). After each action it gets the desktop's new state. Models: the panel lists the llama-servers that answer on this machine and the GGUF files it finds, and starts llama-server for a file you pick (the shell's child: it ends with the shell; `Config.noxServerArgs`). Tests start only tests/bin/llama-server, a stand-in. | Re-V0 + Claude, 2026-12-05 |
| D45 | **NOX runs on local models only; the cloud is a deliberate override** (2026-12-05, the user's design decision). NOX sends nothing to a model that does not run on this machine (or on the user's own LAN, which counts as local): local inference is the default and the only thing that works out of the box. Hosted models (GPT, Claude and the like) can be used, but only after the user overrides this on purpose, through three confirmations in a row, each its own screen with its own button, the text the user wrote: (1) **"There is no cloud."** "Are you sure you want to do this?" "Cloud models do not exist in an imaginary cloud. They run on computers owned and controlled by private companies." "By enabling external inference, you are choosing to send information from your computer to someone else's infrastructure." (2) **"Your data leaves your machine."** "Depending on which integrations you enable, NOX may transmit files, system logs, personal journal entries, prompts and other contextual information to an external provider." "Their privacy policies, retention rules and terms of service apply. ReviSH cannot guarantee what happens to your data once it leaves your computer." (3) **"Your machine. Your decision."** "ReviSH believes that intelligence running on your computer should serve you, not its provider." "External inference is supported because your freedom to choose matters more than our preference for local computing." "You are deliberately overriding NOX's default privacy policy." "L opsec." Cancelling any of the three leaves everything local. Once overridden: NOX shows where each request goes (local or the provider's name) every time, the override can be withdrawn in one click (back to local, the three screens again next time), the provider's key is kept in the Secret Service (LOCKET), never in a settings file, and each AI function (ROADMAP 25) can still be switched off on its own. Nothing NOX does depends on the cloud. | Re-V0, 2026-12-05 |
| D44 | **The identity scan: GHOST's own lock screen** (2026-12-05, the user's picks from two animated mockups: "B", the shell holds the lock itself rather than hyprlock drawing it; the scan only in GHOST, which as with D41 means GHOST, ABYSSAL and TUNGSTEN). There is no fingerprint reader here, so the scan is theatre and says so (SENSOR none, MODE passphrase): the password unlocks. components/GhostScan.qml draws a head as a cloud of points in a bracketed frame, a beam sweeping it (faster while typing, fast while PAM checks), four landmarks, the subject, the time it was locked, a stream of hex, the passphrase field and a status line: AWAITING KEY, KEY ENTRY, CROSS-CHECKING…, NO MATCH · ATTEMPT n (the head blinks in the critical ink), IDENTITY CONFIRMED (half a second, then black, then the desktop); with reduced motion nothing moves. services/ShellLock.qml holds the lock (modules/lock/LockScreen.qml, ext-session-lock, one surface per screen) and starts PAM (the `login` stack, as hyprlock's own file does) only when Enter is pressed, answering its question at once, so no conversation is left unanswered for pam_faillock to count; PAM's own words (a locked account) show under the status. What was typed is never in the IPC state, a log or a file. The lock outlives the shell: a reload keeps it, a crash leaves the compositor locked and a mark in the runtime directory from which the next shell locks again, and every reload of the shell (a preset switch included) waits for the unlock. scripts/labwc-lock.sh (Super+L, idle, before sleep) asks the shell first and waits for the compositor's confirmation; any other preset, no shell, or a lock never confirmed: hyprlock, as before. config.lockScan (TUNER → LOCK). Tests never reach PAM or hyprlock: tests/lock_session.py checks a test password instead (REVISH_TEST only) and hyprlock is a stub there (tests/bin/hyprlock); tests/test_qml_rules.py ShellLockRules. | Re-V0 + Claude, 2026-12-05 |
| D43 | **LOCKET: passwords from the keyring, and the keys (SHARDS)** (2026-12-05, the user's picks: the Secret Service only; a panel and the launcher's `*`; read, copy, add, change and generate; the name LOCKET, "Logins, OTP Codes, Keys: Encrypted, Tucked away"). PASSWORDS: the entries of the Secret Service (KWallet, gnome-keyring, or KeePassXC serving it), read through busctl (labels, attributes, times; `secret-tool search` is never used, it prints secrets), grouped (KeePassXC's group, the application, the collection) and searchable. A password is never shown: COPY (also Enter in the search, a double click, Enter in the launcher's `*`; Shift+Enter copies the login) sends it from `secret-tool lookup` through a pipe to `wl-copy --sensitive --foreground`, so no clipboard history keeps it (clip-keeper, Klipper, CopyQ), and ends the holder after `config.locketClearSecs` (20 s): the clipboard empties only if the password is still on it, and clip-keeper puts the last ordinary copy back; a ring counts down, CLEAR NOW ends it early. ADD AN ENTRY (name, login, site, and a password typed in a silent password field, or GENERATE), TYPE ONE and NEW PASSWORD (REPLACE IT? first) go to `secret-tool store` on stdin, never as an argument; GENERATE takes `config.locketLength` (24) characters from /dev/urandom through `tr -dc` (letters and digits; symbols too with `config.locketSymbols`), saves them and copies them. LOCK locks the open collections; unlocking is the keyring's own question at the first copy. Nothing is deleted. One-time codes wait (no oathtool; LOCKET does no cryptography of its own). SHARDS, read only: ssh-agent's keys and ~/.ssh/*.pub (`ssh-keygen -l`) and gpg's (`--with-colons`): a crystal drawn from each fingerprint, the fingerprint, in the agent or not, where the secret key is, and each key's and subkey's validity on one time line; a key within `config.locketWarnDays` (30) of its end is marked. No secret in the QML, a log, the IPC state (label, service, login) or a shot. Settings → LOCKET, outside the presets. (`scripts/locket.sh`, `services/Locket.qml`, `modules/panels/LocketPanel.qml`, `components/LocketShard.qml`; `tests/test_locket.py` against a keyring of its own, `tests/locket_panel.py`.) | Re-V0 + Claude, 2026-12-05 |
| D42 | **STRATA, the day journal** (2026-12-05; Stacked Timeline of Recorded Activity, Through the Ages; the user's picks: the layout "A, the logbook", what it keeps, where the words go, the name). The hours from top to bottom: the application in front (its name, never a window's title) and what played, kept every 30 seconds and on each change while the user is not idle (five minutes), in $XDG_STATE_HOME/revish/strata/YYYY-MM-DD.json; the calendar's events (Agenda) and the notes saved (SCRIBE) as the day is shown; screenshots and warnings left out at the user's word. Beside them the user's own words for the day, a plain markdown file in ~/Documents/Journal (saved as they type, always to the day they were written for), the month with a dot on the days that have something, and the day in numbers. Settings → STRATA: keep at all, applications, music, the entries' folder; outside the presets. Nothing leaves the computer. tests/test_strata.py, tests/strata_panel.py. | Re-V0 + Claude, 2026-12-05 |
| D41 | **Headers that decrypt themselves** (2026-12-05, the user's pick of three animated mockups: "B, cracking the cipher"; on in GHOST and its sub-presets). components/TypeText.qml: every letter of a panel header starts as a scrambled glyph (dim), they land in a random order, each flashing the accent for 180 ms as it lands; a common prefix stays put; long headers land faster (at most 30 steps). Config.decrypt and decryptSpeed (Settings → Effects → Text): on in GHOST, ABYSSAL and TUNGSTEN (18 ms a step), off everywhere else; with both on, decrypt wins over the typewriter. tests/test_decrypt.py. | Re-V0 + Claude, 2026-12-05 |
| D40 | **NOX, the local agent** (2026-12-05, the user's answers). Hermeticus extended, but only here and renamed: NOX (Native Orchestrator of eXecution; the user's pick of four), a black cat with a white belly for a mascot and a new cat logo. C++/Qt, after Hermeticus (the user: Python allowed here, C++ preferred). Its own floating panel. The work shown as a network of tasks, a tree of files and a flow of tokens and work (the user rejected a plain timeline: "something like rhizomes, networks, flows, trees"). `desktop.md`: read freely, actions only on a click, journalled. Sent from a right click on files and from the selection or clipboard. ROADMAP 19. Logo: the user's own drawing (a black cat peering over a wizard's hat, tail curled, a paw on the brim, a star hanging from the tip), made 48 × 48 pixel art at the user's request and kept as a character grid in `revish-assets app-icons`. Engine: `bin/revish-nox` (C++/Qt Core and Network): llama-server streamed with the prompt cache kept; Hermeticus's tools (read, ls, grep, edit, write, bash), approvals (reading never asks; writing, risky shell commands and every desktop action do; "always" for the session), the bwrap sandbox (only the workspace writable, no home, no network, no .git), broken or cut-off calls never run, repeated calls stopped; `tasks` with `<- n` dependencies for the network, `desktop` for actions the shell runs. One JSON object a line with the panel. Added the same day: the mascot in the panel (`revish-assets nox-cat`, components/NoxCat.qml: it rests and blinks, swishes its tail while NOX works and looks down at what waits for a click), the journal (every answer to an approval and every desktop action, one markdown line each, in $XDG_STATE_HOME/revish/nox/journal.md; JOURNAL in the panel opens it), and the quick verbs on a right click: SUMMARISE WITH NOX and RENAME BY CONTENT (a name is suggested and asked about; the rename itself waits for a click) in the launcher and as Nemo actions. | Re-V0 + Claude, 2026-12-05 |
| D39 | **Sub-presets again: new ones, two at most for each preset** (2026-12-05, the user's call: "sub-presets for every preset, two at most" — and then "do not bring the old ones back, they are not in the spirit; make new ones loosely after the old"). The D33 variants stay folded in presets/variants; fourteen new ones, each its head in another light (the same structure, surfaces and type; its own palette, picture and window frames; the console follows its colours): STANDARD → WARDEN (indigo night, the panel along the top; after MIDNIGHT) and CARBON (graphite with a mint line, Nerd Font labels; after GRAPHITE FLOW); VESPER → LANTERN (cold moonlight) and ASHEN (ash and bone, no colour), with the nave drawn at their hours (`lantern-nave.png`, `ashen-nave.png`); PORCELAIN → LICHEN (a green-grey glaze; after POLAR LIGHT) and RAKU (fired black, one orange signal); SKY GLASS → STARGLASS (indigo glass over the aurora; after AURORA GLASS) and LAGOON (pale aqua); PROGMAN → ARCHIVE (cobalt title bars with orange type; after DRAWERS) and DRAFTING (deep blue bevels; after VGA BLUE); GHOST → ABYSSAL (aqua ink, amber corners; after NET DIVE) and TUNGSTEN (street-lamp amber; after CHROME CITY); SLAB WORKSPACE → OXIDE (black anodising, one red light; after BLACK/RED) and BRASS (olive slabs, brass edges, teal lights; after RIO). Every one keeps 7:1 for text and 4.5:1 for text on its accent (tests/test_families.py). The gallery shows them under their head's card ("Show the variants"). The glass buttons of SKY GLASS follow a dark theme now (STARGLASS): `Theme.lightInk`. Review sheets: .work/shots/review-d39-*.png; screenshot references wait for the user's look. | Re-V0 + Claude, 2026-12-05 |
| D38 | **VESPER: STANDARD toned down, for gothic wallpapers** (2026-12-05, the user's ask: "a standard toned-down preset that fits gothic wallpapers, clean hypermodern"). The seventh family (group Gothic), with STANDARD's structure: the same floating panel, launcher, CONTROL and tonal pieces, with the volume down. Bone white (#e3ded4) on night stone (#111216, panel #1d1f25), one dried-blood garnet accent (#c2625c, readable as text: 4.6:1) and a vermilion of its own for what is critical, so a warning never reads as decoration; Crimson Pro (ttf-crimson-pro, optional) for the headings and the clock, Inter for the rest; corners 8 instead of 14, a softer shadow, slower motion; no colour taken from album art or notification images; the console follows the shell's colours (`shell`). Its picture, `vesper-nave.png`, is a lancet window drawn in hairlines like a mason's elevation, a dim moon in its head and one garnet mark: quiet enough that the user's own gothic pictures take its place well (review shots with three of them: .work/shots/review-vesper-*). Window frames and toolkit colours of its own for the adapters. | Re-V0 + Claude, 2026-12-05 |
| D37 | **Interface sounds: the terminal keyboard** (2026-12-05, the user's pick of three styles: "A, the terminal keyboard, but slower and with weight, in the shell's own fields, and with switches"). A key is a low, dry clack with a thock as it bottoms out and a small second tick, about 125 ms (Enter heavier and longer, Space deeper, Backspace lighter; four key variants, never the same twice running); a panel or popup opening and closing, a notification, a critical warning, another workspace, a screenshot (its notice, app "Screenshot", plays the shutter even in Do Not Disturb) and a switch or quick toggle flipped each have their own. Typing sounds only in the shell's own fields (`components/TypingSounds.qml` follows the window's focused field, one character at a time; pasting, clearing and password fields are silent); nothing reads the keyboard device. The sounds are ReviSH's own, synthesised from nothing by `revish-assets sounds` (tools/assets/sounds.hpp: filtered noise and a falling sine, 48 kHz mono) into assets/sounds. They play through QtMultimedia (`services/sound/SoundBank.qml`, loaded by URL: qt6-multimedia is optional and the shell is silent without it). Settings → Interface sounds: one switch for all, the volume, and a switch for each kind, outside the presets. A test session never reaches a sound card: the bank is compiled but never made, and the log of what would have played is read over IPC (`qs ipc call sounds list`; tests/sounds_session.py, tests/test_sounds.py). | Re-V0 + Claude, 2026-12-05 |
| D36 | **Critical warnings: a module in the bar and a pinned card** (2026-12-05, the user's pick of three mockups: "C, the module in the bar"). What can lose work or the machine if nobody notices: the battery at or below 5% on battery, the processor at 95 °C, a drive that reports it is failing (SMART, read from UDisks2 without root), a disk 95% full (the root, and /home when it is space of its own), a program the kernel stopped for lack of memory, and a failed service (system or user). The bar's module (`modules/bar/AlertChip.qml`) is filled red while a warning waits for an answer, a red outline once acknowledged, gone when its cause is; each new warning pins a card on top of the notification stack (`AlertCard.qml`) until ACKNOWLEDGE, and a click on the module shows the cards again. A warning that comes back alerts again. Battery and temperature come from SysMon; the rest from `revish-helper alerts` once a minute (tools/helper/alerts.cpp, about 10 ms, nothing written). The thresholds are on Settings → Critical warnings, outside the presets. A test session leaves the host's state out (`REVISH_TEST`) and takes its warnings over IPC (`qs ipc call alerts inject …`; tests/alerts_bar.py, tests/test_alerts.py). | Re-V0 + Claude, 2026-12-05 |
| D35 | **The KDE migrations: two kept in C++, four set aside** (2026-12-05, the user's call). `revish-helper kde-cleanup [--apply]` (was remove-kde-integration.py: what ReviSH, RE-V1 and GITS left in KDE, moved into a backup with a manifest) and `revish-helper icon-themes` (was install-icon-themes.py: the bundled icon themes with their provenance; the archives are unpacked by the system's `tar`) are byte for byte what the Python did (`tests/adapter_parity.py kde`, KDE's own programs replaced by stand-ins). plasma-panels.py, detach_global_appearance.py (with its tests), install-historic-decorations.py with integrations/kwin, and rename-to-revish.py are in `.work/removed-kde-migrations`, not deleted. | Re-V0, 2026-12-05 |
| D34 | **Retrofuture: each family as its lineage might have looked further on; MAXIMALIST is now GHOST** (2026-12-04, the user: "zamiast klasycznego nextstepa daj wyobrażenie przyszłego nextstepa tak samo aero etc … wszystko retrofuturystycznie"; the mockup's direction for all six, lightly; the name GHOST is the user's pick). STANDARD → a mission console (warm white on blue-black, one orange status line along the bar, `config.barRule`; orbits on the desktop). PORCELAIN → a ceramic appliance (warm glaze, a ribbed grille in the menu bar, `config.ribs`; round grey window keys with an orange close; one orange signal). SKY GLASS → liquid sky (deeper glass, a light rim along every panel's top edge, `config.edgeLight`; great bubbles). PROGMAN → Program Manager 3000 (deep teal grid space, panels with cut corners, `config.cornerCut`; indigo title bars with cyan, magenta for warnings). GHOST → a vector deck (cut-corner frames, a wireframe floor to the horizon; still monochrome, red only for what is critical). SLAB WORKSPACE → the next workstation (dark matte magnesium, machined light top edges, violet status lights; window frames, GTK/Qt, the lock screen and Ly follow). Each has a new desktop picture (`scripts/build-wallpapers.py`); the old pictures stay for the former sub-presets. The adapters' keys do not change (`maximalist` names GHOST's frames; saved settings naming MAXIMALIST become GHOST). The four new knobs are off everywhere else. Screenshot references of the six were updated on 2026-12-05 after the user looked at them side by side (`.work/shots/review-d34-*.png`) and accepted, with two changes: STANDARD's panel a little lighter (#252a32, so it stands off the dark dusk), and GHOST with Nerd glyphs by default (the bar's modules and the meters, `barLabelStyle` and `meterStyle` nerd). The retro test now takes its colours from the presets themselves. | Re-V0 + Claude, 2026-12-04 |
| D33 | **Firefox is no longer themed; only the six families are offered** (2026-12-04, the user: "wywal zmianę themu firefoxa", "wywal podpresety ale nie wywalaj ich ustawień"). Firefox: the option, the session's colours and the Plasma-start guard are gone; a session start takes out once what the option left in the default profile (ReviSH's own stylesheets, the marked import block, the user.js line, the guard), your own stylesheet and its backups stay; the stylesheets are kept in `.work/removed-firefox`. Presets: STANDARD, PORCELAIN, SKY GLASS, PROGMAN, MAXIMALIST and SLAB WORKSPACE are the only ones listed; the fourteen former sub-presets are not shown anywhere, but their values are kept whole in `presets/variants` (every knob they brought stays in TUNER, the adapters still know their frames and colours), and a session on one keeps all its settings — only the name it shows becomes its family's (`Settings.foldedPresets`). | Re-V0, 2026-12-04 |
| D32 | **No Python sits in a session; then no Python at all** (2026-12-04, the user: less memory, a simple compiled language, C or C++ but not Rust, no Python runtime bundled with the shell; then "zero Python"). Step one: `bin/revish-helper` (tools/helper, C++17, the standard library only, ~430 KB) does what Python processes did for the whole session: Wayfire's IPC watchers (workspaces, windows in front, modifier keys), the idle supervisor (swayidle with the desktop's idle policy), the window scanner and SONAR — about 1 MB PSS each instead of 10–12. The session start builds it when missing (and again in the background when its source is newer), the package ships it in /usr/lib/revish. The wheel menu also follows the pointer: any direction past a small dead zone, the scroll wheel goes round, a middle click on a window opens its wheel at the pointer (the user's call, plain middle button, no modifier: the compositor takes it — Hyprland keeps it from applications, Wayfire and labwc pass it on to them as well; over the shell's own bar, dock, tray and desktop it still does what it did there, those parts say so while the pointer is on them), and a held middle button, moved and let go, takes a field (its release comes from the compositor too; the reading is taken at the press, so the wheel stands where the pointer is) (`tests/wheel_pointer.py`). The rest of the Python (adapters, installer, settings tools, the three apps, the asset builders) follows in phases, each checked against the Python it replaces before that is removed. Moved the same evening, each compared with the Python it replaced: the calendar reader (`agenda`: iCalendar, repeats with BYDAY/BYSETPOS/EXDATE/moved occurrences, time zones from the system's tzdata; python-icalendar is no longer needed), `sched`, `mono-theme`, `plugins`, `shell-icons`, `keyboard`, `kwin-desktops`, `displays` (with its 20-second way back), `diag`, `netmap`, `webapp`; the frame tokens became data (`assets/frames.json`), read by the adapters. Then everything the adapters write and everything a session runs, each compared byte for byte with the Python it replaced (`tests/adapter_parity.py`, about 4,500 checks, all equal): the Hyprland and Wayfire configuration, the toolkit colours (GTK, qt6ct, the KDE scheme), the lock screen, the fish, zsh and bash prompts, the login screens (SDDM, the ReviSH greeter, Ly), the presets' bundles, the key sheet, Zed and Firefox, the live entry the shell calls (`revish-helper apply`, apply.py's successor), the terminal palette and its includes, the sessions' private profiles, labwc's whole configuration and its runtime operations, the INPUT and system settings, the KDE colour schemes and the installer (`./install.sh` runs the helper; Python is no longer required, only optional for the three apps). Pictures — the wallpaper's colours, the mono icon masks — went to a second program, `bin/revish-imaging` (tools/imaging, C++ with QtGui's image readers, no window, no QGuiApplication), which reproduces Pillow's resampling (its kernels, fixed point, pass order and reduce step) and its median cut exactly. Two intended differences: the Plasma-start guard for Firefox now calls the helper, and the helper copies a CRLF file's backup byte for byte. The Python modules stay as the parity test's reference until the unit tests are moved, then go to `.work`. Phase two began on 2026-12-05 with GRINDER, now whole in the helper (`revish-helper grinder`: the language, the panel's grid, the synth, render, stems, and the player that takes a save or a section switch at the next bar). Its random numbers are numpy's own (SeedSequence, PCG64, the ziggurat, Lemire, the shuffle), so a song's random hits and chops are the ones it had; the sound matches to the last bit of 16-bit audio on all but a few hundredths of a percent of samples (one step of a crusher where one is on), and it renders about four times faster. python-numpy is no longer needed. Then DRAGNET: `bin/revish-dragnet` (tools/apps/dragnet.cpp, C++ with Qt WebEngine, about 250 KB; the theme file is read by tools/apps/apptheme.hpp) does everything dragnet.py did — one instance over the same socket, the same profile, history, bookmarks, state, per-site zoom, dark pages and SIPHON's download reports — and its folders and files are the same, so nothing moves. `scripts/build-apps.sh` builds it (the session start in the background, `scripts/app.sh` before a start in a checkout whose source is newer); the shell, the launcher, GLOAM and the menu entry start it through `scripts/app.sh`; the package ships it in /usr/lib/revish and takes qt6-webengine (pyside6 stays optional, for GLOAM). dragnet.py went to `.work/removed-python`. Then GLOAM: `bin/revish-gloam` (tools/apps/gloam.cpp, Qt Widgets with libmpv's render API into a QOpenGLWidget) — the folder browsers, the music library, the image viewer, the player and the search, with the same config, state, caches, thumbnails and socket as gloam.py. Music tags come from ffmpeg's libavformat (mpv brings it) instead of mutagen, equal to it on mp3, flac, opus, m4a and untagged files; the search (tools/apps/vidsearch.hpp) runs inside GLOAM, the same rows in the same order as vidsearch.py (`revish-gloam --vidsearch …` prints them). A newer program on disk restarts an idle GLOAM, as a newer gloam.py did. `tests/gloam_play.py` plays a video through mpv into the window, reads a library's tags and shows an image in a private labwc session. With that no part of ReviSH runs Python: the package no longer depends on python or python-pillow and ships no .py file; gloam.py, vidsearch.py and apptheme.py went to `.work/removed-python`. Phase three, the same day: the asset builders became `bin/revish-assets` (tools/assets: `wallpapers`, `cursor`, `pixel-icons`; built by `scripts/build-assets.sh`, a tool for changing the pictures, not part of a session or the package). It draws with Pillow's own algorithms ported from its C — the polygon filler, the wide lines, the ellipse, arc and pie rasteriser with its clipping tree, the box-blur Gaussian, the rank filter, alpha compositing, overlay and multiply, effect_noise on the C library's rand() — and with Python's Mersenne Twister seeded as CPython seeds it, so all 16 wallpapers, the 11 cursor themes and the 14 pixel icons come out exactly as they are in the tree (`--check` compares without writing; `tests/test_assets.py`), three times faster. One intended difference: the Python builder's grain depended on which pictures one run drew; each picture now starts the noise where the run that drew its copy in the tree had it. The three scripts went to `.work/removed-python`. Last, the tests: the ones that imported the Python modules now import stand-ins of the same names in `tests/shim/`, which call the helper (`revish-helper testcall NAME`, tools/helper/testhooks.cpp: each part offers its own functions to the tests, private ones included, without making them public), so 331 unit tests check the C++ with their old assertions; GRINDER's, the SYSTEM page's and the session helpers' tests use the helper's command lines. All of scripts/*.py, scripts/adapters/ and the parity test went to `.work/removed-python`. No Python is left outside the tests. | Re-V0, 2026-12-04 |
| D16 | **Public fastfetch art** (2026-10-01): AERO uses the original `aero-orb` and OCCULT the original `occult-eye` profiles. The older `aero` and `occult` profiles stay selectable. **PORCELAIN's toolkit selection blue is `#0070F0`**, not `#007AFF`: white on `#007AFF` is 4.0:1, under rule 0.9.4. The link colour keeps `#007AFF`. | Re-V0, 2026-10-01 |
| D15 | **Text mode is built on a measured character cell** (2026-10-01). `config/Cell.qml` measures the UI font (Terminus 18 px is 10 × 18, the DOS VGA font at 16 px is 8 × 16; the doc's 9 × 18 was an example) and every text-mode size is a whole number of those cells. The scale is an integer (`cellScale`, or by screen height). Deviations from 4.8 / 5.8: the PF keys and the DOS F-keys are **not bound globally** (a bare F3 or F5 belongs to the focused app); the key bar and the PF row are mouse targets, and `Super+F1…F10` (`action fkey N`) focus the apps of the key bar. The 3270 PF row lives inside the two-row bar so its place above the OIA does not depend on layer order. Pointer position in the OIA, the minor-notice message line, the bloom layer, curvature, CGA/EGA sets, the beep and the memory test are registered and dimmed (0.15 rule 7). | Claude, 2026-10-01 |
| D14 | **`revish-deco` is deferred** (2026-10-01). Wayfire presets ship at stock fidelity (`~`) and the adapters log every difference. The installed `pixdecor` plugin cannot stand in: it is built against wlroots 0.19 and does not load on Wayfire 0.11 here. A rebuilt `pixdecor` or a small custom plugin stays the way to reach `✓` later. The desktop-icon layer (`modules/desktop/DesktopIcons.qml`) and the bevel primitives are built. | Claude, 2026-10-01 |
| D13 | **NOIR is reworked** (2026-10-01): closer to jazz-age occult and real film noir, taking its mood from the current look of *Deadlock* (a 1920s Art Deco city with eldritch horror and gaslamp-green magic). New inks (cream, lamp amber, gaslamp green), a blind of light, smoke, a marquee of bulbs, stepped corners. | Re-V0, 2026-10-01 |
| D12 | **NOIR is added** as preset 17, inspired by the look of *Deadlock* (Valve). Only the *mood and design conventions* are used. No assets, names or characters. The count is **17** again: D1 removed CDE, D12 adds NOIR. | Re-V0, 2026-10-01 |
| D11 | **All preset options are available in Settings** (TUNER), at all times, not only while that preset is active. | Re-V0, 2026-10-01 |

**How I read D7.** No KWin, no Plasma shell, no Plasma services. KDE *applications* (Dolphin, Kate) are still ordinary Qt apps the user may run, and ReviSH may still write a `kdeglobals` colour file so they follow the palette. If you want KDE software gone too, say so (Appendix B).

**How I read D9.** Wayfire is a stacking compositor with a plugin system, so it keeps the "floating by default" property you asked for. Its stock window decorations are basic (no gradients, no button images, no double borders). Presets that need more get an **optional custom plugin**, `revish-deco` (0.4, Appendix B #16). The presets are written so they still work without it, with the nearest substitute.

**How I read D10 and D11.** Sections 0.14 and 0.15 define both. In short: one session, one launcher, one settings app, one theme switch; every knob always exists in Settings, grouped by area, and a preset is only a named set of values for those knobs.

### 0.3 What "nativeish" means

A desktop feels nativeish when an app that knows nothing about ReviSH still looks like it belongs. Four levels:

| Level | Covers | Example |
|---|---|---|
| **L0** | Shell surfaces only (quickshell: bar, dock, launcher, CONTROL, notifications) | The panel looks right |
| **L1** | Compositor chrome: borders, title bars, buttons, corner radius, shadows, blur, window animation, placement | A file-manager window has the right frame |
| **L2** | Toolkit and theme: GTK, Qt, icon theme, cursor, fonts, terminal colours | A GTK app and a Qt app both match |
| **L3** | System surfaces: lock screen, login, fastfetch, wallpaper, desktop icons, portal dialogs, optional sounds | Everything from boot to lock matches |

**Required fidelity:**

- Every preset reaches **L0–L2 on both compositors**. Where a compositor cannot do something, the preset uses the closest substitute (listed in subsection 10) and says so.
- L3 is required on **Hyprland**. On Wayfire it is best effort. (The lock screen and wallpaper are drawn by quickshell, so they are L3 on both anyway. The login screen is the part that may differ.)
- A preset is "done" only when its acceptance checklist (subsection 13) passes on every compositor it claims.

### 0.4 Compositor capabilities

Wayfire facts below were checked this session against the Wayfire plugin list, the `decoration` and `blur` option docs, and the 0.10 and 0.11 release notes. Hyprland facts come from the `hyprbars` README, the `ext-background-effect-v1` support table and the Quickshell 0.3.1 docs.

| Capability | Hyprland | Wayfire |
|---|---|---|
| Window model | Tiling, floating, and a **scrolling layout** (native in recent releases, a plugin before) `[verify version]` | **Stacking by default.** Optional tiling with the `simple-tile` plugin. **No scrolling layout** |
| Plugin system | `hyprpm`. Plugin ABI breaks between releases | Plugins are shared libraries loaded from the `plugins` list. Rebuild per release. 0.11 is described as the last release before 1.0, so expect an ABI change at 1.0 |
| Server-side title bars | **None native.** Plugin `hyprbars` | **Yes**, plugin `decoration` |
| Title bar options | `bar_height`, `bar_color`, `bar_blur`, `col.text`, `bar_text_font`, `bar_text_size`, `bar_text_align`, `bar_buttons_alignment`, `bar_part_of_window`, `bar_precedence_over_border`, `icon_on_hover`, `buttons_on_hover`, `on_double_click` ✓ | `title_height` (default 30), `border_size` (default 4), `active_color`, `inactive_color`, `font` (Pango), `button_order`, `ignore_views` ✓. Colour applies to the frame as a whole `[verify]` |
| Title bar fill | Flat colour. Can be blurred ✓ | **Flat colour only.** No gradient |
| Buttons | `hyprbars-button = bgcolor, size, icon, on-click, fgcolor` ✓ | Stock set only (minimise, maximise, close). Order via `button_order`. **No custom button art** |
| Rounded corners | **Yes**: `rounding`, `rounding_power` | Third-party plugin `rounded-corners` (targets 0.9, may need small changes for 0.10–0.11) `[verify]` |
| Shadows | Yes, coloured (`decoration:shadow:*`) | Third-party plugin `wayfire-shadows` `[verify]` |
| Window blur | Yes (`decoration:blur:*`) | **Yes, stock `blur` plugin.** `blur_by_default` view rule, methods `kawase` (default), `gaussian`, `box`, `bokeh`, with `offset`, `degrade`, `iterations` ✓ |
| **Blur behind shell surfaces** | **Yes** (verified on installed 0.56.2) | **Not available through `ext-background-effect-v1` on installed 0.11.0.** A tested `blur_by_default = type is "layer-shell"` rule did not blur the shell surface. Another rule or plugin remains unverified; plan an underlay fallback |
| Window animations | **Full** (bezier curves) | **Stock `animate` plugin**: fade, zoom, and from 0.10 `spin`, `zap`, `squeezimize` (magic-lamp minimise). Plus `wobbly`, `vswitch`, `cube`, `expo`, `scale`. Fixed easing, per-animation duration `[verify]` |
| Double or bevel borders | `borders-plus-plus` plugin `[verify]` | **No** in stock. Only with `revish-deco` |
| Tile gaps | Yes | `simple-tile` only: inner and outer gaps `[verify]` |
| Placement | Script on the window-open event | Stock `place` plugin (`center`, `cascade`, `random`, `maximize` and more `[verify]`) |
| Window rules | `windowrule` (syntax changes between releases) | Stock `window-rules` plugin ✓ |
| Fonts per element | `bar_text_font` only | `decoration.font` only |
| Compositor menu / OSD look | n/a (shell draws them) | n/a (shell draws them) |
| Window list for the shell | `Quickshell.Hyprland` | `Quickshell.Wayland.ToplevelManager` (foreign-toplevel). 0.11 adds `ext-foreign-toplevel-list` and IPC view properties ✓ |
| Hotkeys | Native `bind` → `qs ipc call` | Stock `command` plugin: `binding_*` + `command_*` in INI ✓ |
| Workspaces | Native named workspaces | **A grid of viewports** on one output (`vswitch`). Names do not exist. The shell keeps its own names `[verify]` |
| Input settings | `input {}` block | `[input]` section of `wayfire.ini` ✓ |
| Monitors | `monitor=` lines | `[output:NAME]` sections (mode, position, scale, transform) ✓. `kanshi` also works via wlr-output-management `[verify]` |
| Idle, lock | `hypridle`, `ext-session-lock` | Stock `idle` plugin, `session-lock` plugin (compositor side of `ext-session-lock`), or `swayidle` ✓ |
| Autostart | `exec-once` | Stock `autostart` plugin ✓ |
| IPC | `hyprctl`, socket events | JSON over a Unix socket (`WAYFIRE_SOCKET`). 0.10 and 0.11 add view properties and custom events ✓. Quickshell's `Socket` can speak it `[verify]` |
| Config format and GUI | Hyprland config language | INI. `wcm` is the stock GUI. ReviSH replaces it with the TUNER |
| Dim inactive windows | Yes (`dim_inactive`) | **No** in stock |

**What `revish-deco` is.** An optional C++ Wayfire plugin, maintained in the ReviSH repo, that adds what the stock `decoration` plugin cannot do: vertical-gradient title bars, per-button image art (SVG), per-state label colours, **single / double / bevel borders**, and an inactive-window dim. It is the Wayfire counterpart of `hyprbars` + `borders-plus-plus`. It is a go/no-go decision (Appendix B #16). The index in 0.12 shows both outcomes: "Wayfire stock" and "Wayfire + `revish-deco`".

**What this means for presets.** On stock Wayfire every preset reduces to: one-colour frames, flat title bars with the stock buttons, optional shadows and rounding through two third-party plugins, real blur, and stock animations. Presets that depend on gradient title bars, button art, double borders or dim-inactive say so and accept a "~" on stock Wayfire and a "✓" with `revish-deco`.

### 0.5 Blur: where it works

The spec (§3, §9.3, §11) says a layer-shell client cannot request blur. **That is no longer true.**

- The standard **`ext-background-effect-v1`** protocol lets a client ask the compositor to blur behind a surface.
- Quickshell 0.3.1 has `Quickshell.Wayland.BackgroundEffect`. It is an attached object on any `QsWindow`. Its one property `blurRegion` (a `Region`) sets the area to blur. Set it to `null` to remove blur.
- **Hyprland** lists support from 0.52.1.
- **Wayfire 0.11.0 on this host** does not advertise the protocol. Its stock
  `blur` plugin handles window views, but the tested `blur_by_default = type is
  "layer-shell"` rule did not blur the Quickshell panel. Do not assume shell
  blur from either path on Wayfire until a working method is demonstrated.

Consequences:

1. Glass presets (AERO, PORCELAIN, AURORA GLASS, NEON NOIR, POLAR LIGHT) use **real blur** through `BackgroundEffect.blurRegion` where the compositor supports it. This works on the installed Hyprland 0.56.2. Wayfire 0.11.0 needs a separate proven method.
2. The "wallpaper-sampled blurred underlay" from the spec is the fallback (P10) when shell-surface blur is unavailable. On the installed Wayfire 0.11.0 this fallback is required unless a working compositor method is found.
3. The blur **strength** is chosen by the compositor, not the client. The shell can only say where to blur. Presets document the target values in subsection 10. Hyprland's adapter writes `decoration:blur:*`; Wayfire's `[blur]` controls window blur and is not yet a verified shell-surface solution.
4. Test this first, on both compositors. Everything in the glass presets depends on it. The isolated probe is in `tests/blur-probe/`; its 2026-10-01 results and screenshots are in that directory's README and `.work/blur-verification/`.

### 0.6 Frame tokens

A preset does not contain compositor syntax. It contains **tokens**. One backend adapter per compositor turns tokens into config. When a compositor changes its syntax, only the adapter changes, never the presets.

| Token | Meaning | Hyprland | Wayfire (stock) | Wayfire + `revish-deco` |
|---|---|---|---|---|
| `border.width` | Frame width in px | `general:border_size` | `decoration.border_size` | same |
| `border.active` / `border.inactive` | Frame colours | `general:col.active_border`, `general:col.inactive_border` (gradients allowed) | `decoration.active_color`, `decoration.inactive_color` | separate border and title colours |
| `border.style` | `single`, `double`, `bevel` | `borders-plus-plus` `[verify]` | `single` only | all three |
| `radius` | Corner radius in px | `decoration:rounding` | `rounded-corners` plugin | same plugin |
| `radius.power` | Squircle factor (2 = circle, 4 = squircle) | `decoration:rounding_power` | n/a | n/a |
| `gap.in` / `gap.out` | Tile gaps | `general:gaps_in`, `general:gaps_out` | `simple-tile` only | same |
| `shadow` | Size, colour, offset | `decoration:shadow:*` | `wayfire-shadows` plugin | same plugin |
| `blur` | Window blur: size, passes | `decoration:blur:*` | `[blur]` `method`, `offset`, `iterations`, `degrade` | same |
| `titlebar` | Height, fill, text colour, gradient | `hyprbars`: `bar_height`, `bar_color`, `col.text`, `bar_blur` | `title_height`, one flat colour | gradient, label colours |
| `titlebar.font` | Title font, size, alignment | `bar_text_font`, `bar_text_size`, `bar_text_align` | `decoration.font` | same, plus alignment |
| `buttons.layout` | Which buttons, which side | `bar_buttons_alignment` + one `hyprbars-button` per button | `button_order` | left and right blocks |
| `buttons.art` | Button look | `hyprbars-button` colour, size, icon | stock art only | SVG per button and state |
| `anim` | Open, close, move, workspace curves | `animations:*`, `bezier` | `[animate]` types and durations, `[vswitch]` | same |
| `win.default` | `tiled`, `floating`, `scrolling` | `general:layout`, `windowrule` | `floating` (or `tiled` with `simple-tile`). **No `scrolling`** | same |
| `win.placement` | `cascade`, `center`, `cursor`, `smart` | script on window-open | `[place]` `mode` | same |
| `focus.dim` | Dim inactive windows (0–1) | `decoration:dim_inactive`, `dim_strength` | n/a | supported |
| `menu` | Compositor menu colours | n/a (shell draws) | n/a (shell draws) | n/a |
| `osd` | Alt-Tab switcher look | shell draws it | shell draws it (stock `switcher` disabled) | same |

Rules for the adapters:

- **Determinism (P2).** Applying a preset writes every token. A token a compositor cannot honour is written as the nearest value and logged, not skipped.
- **One generated file per compositor**, written to the user config dir and included from the user's main config. Hyprland: `source=`. Wayfire has no include mechanism `[verify]`, so the adapter owns a **marked block** inside `wayfire.ini` (`# >>> revish … # <<< revish`) and never touches lines outside it. The user's own lines are never overwritten (P6).
- **Optional plugins degrade (P10).** If `hyprbars`, `borders-plus-plus`, `rounded-corners`, `wayfire-shadows` or `revish-deco` is missing, the preset falls back to a plain border and shows the title in the shell's window strip. The shell says what is missing.
- **Plugin ABI** breaks between releases on both compositors. The installer checks each plugin against the running compositor version and pins it (`hyprpm` on Hyprland; a pinned build per Wayfire release).
- **Minimum versions:** Hyprland 0.52.1 (blur protocol), Wayfire **0.11** (IPC view properties, ext-foreign-toplevel-list). Appendix B #15 asks whether to go lower.

### 0.7 Toolkit tokens (level L2)

| Token | What it controls | How it is applied |
|---|---|---|
| `scheme` | One colour-role file per preset (the palette in subsection 5, mapped to toolkit roles) | Written as: a `qt6ct` colour scheme, a Kvantum theme, and a `kdeglobals` colour file (so KDE apps such as Dolphin follow it, with no Plasma needed) |
| `qt` | Qt widget style | `QT_QPA_PLATFORMTHEME=qt6ct` + Kvantum `[verify]` |
| `gtk` | GTK3 and GTK4 look | Generated CSS in `~/.config/gtk-3.0/` and `~/.config/gtk-4.0/` (`gtk.css`), named `revish-<preset>`. libadwaita apps need the CSS override |
| `icons` | Icon theme | One icon theme per family (subsection 11). `iconStyle` = `theme`, `mono` or `native` |
| `cursor` | Cursor theme and size | `XCURSOR_THEME` and `XCURSOR_SIZE` in the session environment. Hyprland also `hyprctl setcursor`. Wayfire sets the cursor theme and size in `[input]` `cursor_theme`, `cursor_size` `[verify]` |
| `font.ui` / `font.display` / `font.mono` | Three families (spec §6.1) | `fontconfig` defaults + GTK and Qt settings |
| `terminal` | Terminal colours and cell font | alacritty `revish.toml` (spec §6.4) |
| `shell` | Prompt and greeting | fish `conf.d` (spec §6.4) |
| `fetch` | fastfetch profile | per spec §9.5 |

The propagation script `theme-apply.sh` (spec §6.4) loses its KDE colour-scheme target and gains the Qt and GTK targets above.

### 0.8 What a full desktop environment needs

Without Plasma, ReviSH supplies everything. Each row is a work item.

| Need | Hyprland | Wayfire |
|---|---|---|
| Session entry | `revish-hyprland.desktop` in `wayland-sessions` + start script | `revish-wayfire.desktop` + start script |
| Start script starts | compositor, quickshell, polkit agent, portals, idle daemon, keyring | same |
| Portals | `xdg-desktop-portal-hyprland` + `-gtk` | `xdg-desktop-portal-wlr` + `-gtk`, with a `wayfire-portals.conf` `[verify]` |
| Polkit agent | quickshell polkit service `[verify]` or a standalone agent | same |
| Lock screen | ReviSH locker via `ext-session-lock` (`WlSessionLock`) `[verify]` | same, with the stock `session-lock` plugin enabled |
| Idle and screen off | `hypridle` or `ext-idle-notify` | stock `idle` plugin, or `swayidle` |
| Wallpaper | ReviSH background layer (quickshell) | same |
| Desktop icons | ReviSH desktop-icon layer `[new]` | same |
| Night light | `hyprsunset` | `wlsunset` or `gammastep` |
| Input settings | `input {}` block, generated | `[input]` section, generated |
| Monitors | `monitor=` lines, generated | `[output:NAME]` sections, generated; `kanshi` for profiles |
| Game mode | batch-disable animation, blur, shadow, rounding | set `animate`, `blur` options off through IPC, restore after `[verify]` |
| Hotkeys | native `bind` | `command` plugin bindings |
| Window list | `Quickshell.Hyprland` | `ToplevelManager` + Wayfire IPC |
| Workspaces | native | viewport grid via IPC. Names kept by the shell |
| Screenshots and recording | `grim` + `slurp` + `wl-clipboard`, `gpu-screen-recorder` | same |
| Power and battery | `upower`, `power-profiles-daemon` | same |
| File manager | any, set in `Config.fileManager` (P8) | same |
| Plugin list management | `hyprpm` | the adapter edits `plugins =` in its marked block |

Notes:

- **Desktop icons are a new component.** NEXTSTEP, WINDOWS 3.1 and AMIGA WORKBENCH depend on them (disk icons, groups, drawers).
- The INPUT (KDE) group in TUNER becomes **INPUT** and writes to the active compositor's config.
- Spectacle (spec §3) is a KDE app. Replace it with `grim` + `slurp`.
- The hotkey pipeline in spec §4.3 (KWin script + D-Bus ping) is no longer needed.
- Wayfire's own config GUI (`wcm`) is not used. The TUNER replaces it, so there is one settings app (0.14).

### 0.9 Rules that every preset obeys

1. **English only** in UI, files and docs.
2. **No "GITS" or "gits-unix"** in anything the user sees (spec §1). The same rule covers any brand the preset imitates: see 0.10.
3. **Structure, not paint (P1).** A preset sets *every* axis. Colours alone never count as a preset.
4. **Contrast.** Body text on its surface ≥ 4.5 : 1. Dim text ≥ 3 : 1. Selected text on selection ≥ 4.5 : 1. Retro presets may break this only if the original did, and the preset says so.
5. **Fonts must be redistributable** (OFL, GPL with font exception, CC BY, public domain). Each preset names a **primary** and a **fallback**. Never ship Segoe UI, SF, Helvetica Neue, or an original ROM or Topaz font. If a licence is unclear it is marked `[licence?]` and must be checked before release.
6. **Every option goes in Settings (P4).** Each new knob in subsection 12 is registered in `Settings.schema` in the same change as the code (schema fields in 0.15).
7. **Missing tools degrade (P10).** A preset that needs a plugin, font or protocol the system lacks shows the nearest look and names what is missing.
8. **Scaling (§9.1).** All sizes derive from the real height of the surface they sit in, never from a fixed number. Cell-grid presets (3270, MS-DOS) snap to whole cells.
9. **No leftover "other-preset" surfaces.** After a preset applies, no surface from another preset may remain. This is the OCCULT failure in spec §9.2, and it applies to all.
10. **One idea per preset.** If a feature does not serve the preset's single intent (subsection 1), it is left out.
11. **Reduced motion.** Every preset honours a reduced-motion setting. Flicker, glitch, shake and large movement turn off first.
12. **No component reads the preset name.** Components read **axes and knobs**, never `Config.preset == "…"`. This is what makes every option usable with every preset (0.15). If a component needs a special case, the case becomes a knob.
13. **Same desktop contract everywhere.** Every preset keeps the contract in 0.14 (same keys, same system menu, same settings app). A preset changes how things look and move, not where the user finds them. The one allowed exception is OCCULT's *vocabulary layer*, which renames things but never moves them.

### 0.10 Legal hygiene for the public release

The spec already treats "GITS" as a trademark. Several preset names are trademarks too, and so are some assets.

- **Names.** `Windows`, `MS-DOS`, `IBM`, `NeXTSTEP`, `Amiga`, `Aero`, `BSD`, and game titles are third-party marks. Internal ids may keep them. **Public display names should be neutral.** Suggested names are in each preset's header. Re-V0 decides (Appendix B).
- **Never ship** another company's or game's logos, icons, wallpapers, sounds, fonts, cursors or characters. Draw original ones in the same *style*.
- **Fastfetch logos** that Re-V0 supplies for their own machine are fine locally. The public repo ships original or generic art only.
- The look of a system (bevels, colour layout, geometry) is not protected the way artwork and names are. Copy the *conventions*, not the *assets*.
- The axis values `plasma` (bar style and launcher style) and `plasma-fullscreen` are named after KDE Plasma. With D7 they should be renamed (suggestion: `floating-panel`, `start-menu`, `fullscreen-grid`). See Appendix A.

### 0.11 Preset template

Every preset below has these subsections, in this order:

| # | Heading | Holds |
|---|---|---|
| 1 | Identity | One-line intent, mood, three "must read as" words |
| 2 | Reference | What the real thing was or what the design language is |
| 3 | Rules | Do and don't |
| 4 | Axes | Value for every axis in spec §6.1 |
| 5 | Palette | Colour roles with hex |
| 6 | Type | Three families with fallbacks |
| 7 | Geometry and surfaces | Radius, border, shadow, gap, pad, opacity, blur |
| 8 | Shell components | Bar, dock, launcher, notifications, CONTROL, OSD, admin, panels, popups, lock |
| 9 | Motion and ambience | Curves, durations, texture, visualizer |
| 10 | Native layer | Frame tokens and per-compositor exceptions |
| 11 | Toolkit and system | GTK, Qt, icons, cursor, terminal, fastfetch, lock, login |
| 12 | Settings knobs | Preset-specific options. They exist in Settings at all times; the preset only sets their defaults |
| 13 | Acceptance | Testable "done when" list |
| 14 | Pitfalls | What usually goes wrong |

Palette tables use these role names:

| Role | Use |
|---|---|
| `bg` | Desktop / lowest layer |
| `panel` | Bar and dock surface |
| `surface` | Window, card and menu body |
| `surfaceAlt` | Hover, alternate row, inset |
| `border` | Default frame and divider |
| `fg` | Body text on `surface` |
| `fgDim` | Secondary text on `surface` |
| `accent` | Main highlight |
| `accent2` | Secondary highlight |
| `select` | Selection background |
| `selectFg` | Text on selection |
| `ok`, `warn`, `danger` | State colours |

Some presets add roles (for example `bevelLight`, `bevelDark`, `gold`, `blood`).

### 0.12 Index of presets

Native difficulty: ✓ = straightforward, ~ = needs a substitute or a plugin. The two Wayfire columns show the outcome of the `revish-deco` decision (0.4, Appendix B #16).

| # | Preset | Family | Work type | Hyprland | Wayfire stock | Wayfire + `revish-deco` |
|---|---|---|---|---|---|---|
| 1 | MAXIMALIST | HUD | **Frozen** | ✓ | ✓ | ✓ |
| 2 | BLACKOUT | HUD | Polish + new native layer | ✓ | ✓ | ✓ |
| 3 | TERMINAL | Text | Polish + new native layer | ✓ | ✓ | ✓ |
| 4 | IBM 3270 | Text | Polish + new native layer | ~ | ~ | ✓ |
| 5 | MS-DOS | Text | Polish + new native layer | ~ | ~ | ✓ |
| 6 | AERO | Glass | **Rework** (§9.3) | ✓ | ~ | ✓ |
| 7 | PORCELAIN | Glass | Polish + new native layer | ✓ | ~ | ✓ |
| 8 | AURORA GLASS | Glass | Polish + new native layer | ✓ | ~ | ✓ |
| 9 | NEON NOIR | Glass | Polish + new native layer | ✓ | ~ | ✓ |
| 10 | GRAPHITE FLOW | Modern | Polish + new native layer | ✓ | ✓ | ✓ |
| 11 | POLAR LIGHT | Modern | Polish + new native layer | ✓ | ✓ | ✓ |
| 12 | NEXTSTEP | Retro stacking | Polish + new native layer | ~ | ~ | ✓ |
| 13 | WINDOWS 3.1 | Retro stacking | Polish + new native layer | ~ | ~ | ✓ |
| 14 | AMIGA WORKBENCH | Retro stacking | Polish + new native layer | ~ | ~ | ~ |
| 15 | OCCULT | Other computing | **Rework + new paradigm** (§9.2, D8) | ✓ | ~ | ~ |
| 16 | BLACK/RED BSD | Workstation | Polish + new native layer | ✓ | ✓ | ✓ |
| 17 | NOIR | Stylised | **New** (D12) | ✓ | ✓ | ✓ |

Why the two "~" in the last column: AMIGA needs a menu bar that the shell draws on top of the compositor's frame (a shell job, not a `revish-deco` job). OCCULT's Scroll needs a scrolling layout, which is a separate plugin (Appendix B #17).

### 0.13 Suggested build order

1. **Backend adapters, the session scripts, and the `BackgroundEffect` test.** Nothing else can be judged until both a Hyprland session and a Wayfire session start and blur is tested. Without KWin, the shell owns wallpaper, desktop icons, lock, hotkeys and the window list.
2. **The desktop contract and the Settings registry (0.14, 0.15).** Build the settings app, the generated keybinding sheet and the first-run check *before* the presets, so each preset is born with its knobs registered.
3. **BLACKOUT, TERMINAL, GRAPHITE FLOW.** Simple presets. They prove the token pipeline on both compositors.
4. **AERO.** The first glass preset. It proves real blur and the gloss primitives.
5. **OCCULT.** The biggest piece of work. It needs the `relic` surface, the three registers, banners, the menu-list launcher, the scroll layout (Hyprland first) and the Insight and Strain systems.
6. **`revish-deco`** (if approved). Build it before the retro presets, because they need gradients, button art and double borders.
7. **Retro stacking** (NEXTSTEP, WINDOWS 3.1, AMIGA). They need the desktop-icon layer and bevel primitives.
8. **Text mode** (IBM 3270, MS-DOS). They need the cell grid.
9. **The rest** (PORCELAIN, AURORA GLASS, NEON NOIR, POLAR LIGHT, BLACK/RED BSD).
10. Fastfetch profiles (§9.5) land with each preset, not at the end.

### 0.13a Implementation status (2026-10-02)

Build steps 1–5 and 7–9 are done at the level below; step 6 (`revish-deco`) is deferred (D14). Fidelity on Wayfire is `~` wherever the
doc asks for `revish-deco`. "Shell" means the Quickshell surfaces, "native" the generated Hyprland and Wayfire configuration. Every preset
has a regression reference in `tests/reference/`, taken on the private stack of `tests/privatewl.py`.

| Preset (public name) | Shell | Native | Still open |
|---|---|---|---|
| BLACKOUT, TERMINAL, GRAPHITE FLOW | done | done | none |
| AERO (FRUTIGER) | done (glass, orb, jump lists) | done | sounds |
| OCCULT | done (all phases) | done | folio captions under Insight; first-choice fonts; sounds |
| NOIR | done | done | display fonts (Poiret One, Limelight) |
| IBM 3270 (MAINFRAME GREEN) | done (cells, OIA + PF row, ISPF menu, dot-leader CONTROL, phosphor) | done | pointer position in the OIA, MSG line, bloom, curvature |
| MS-DOS (VGA BLUE) | done (menu bar, key bar, Run box, double frames, shadow cells) | done | CGA/EGA sets, beep, memory test |
| NEXTSTEP (SLAB WORKSPACE) | done (slab, dock tiles, column browser, Preferences window) | done | tray as a vertical menu |
| WINDOWS 3.1 (PROGMAN) | done (menu bar, group windows, icon row, Task List) | done | Run dialog shape, Control Panel icon window |
| AMIGA WORKBENCH (DRAWERS) | done (drawers, desktop icons, screen bar) | done | `menu.trigger rmb-hold`, depth gadget |
| PORCELAIN | done (glass, magnification, Apps tab, app name, light and dark) | done | glass saturation and edge highlight knobs |
| AURORA GLASS | done (ribbons, gradient edge, soft glow) | done | spring knobs |
| NEON NOIR | done (glow, gradient edge, glitch, scanlines) | done | `neon.hue` variants |
| POLAR LIGHT | done (hairlines, frosted bar, soft shadows) | done | `accent.hue`, `line.weight` |
| BLACK/RED BSD (BLACK/RED) | done (labelled task buttons, dense) | done | panel density and pager knobs |

Login (Ly): looks for MAINFRAME GREEN, VGA BLUE, PROGMAN, DRAWERS, SLAB WORKSPACE and OCCULT (`scripts/adapters/ly.py`, staged by `scripts/install-ly.sh`, which prints the root commands; it changes only the look keys of `/etc/ly/config.ini` and adds a language file for the two prompts). The glass presets keep your current Ly look.

Settings: the registry, Safe apply, the cheat sheet, PARTS and MY CHANGES (D19) are built; "Show expert options" and the first-run welcome are not.

Open across all presets: `revish-deco` (D14), Kvantum themes, sounds, the graphical greeter, and original first-choice fonts that are not
installed on the development machine (fallbacks are used and logged in each preset's section).

### 0.14 One desktop environment

Goal (D10): a user who installs ReviSH gets **one complete desktop**, like a full Quickshell desktop, not a collection of parts. Presets change the look and the feel. They never change the contract below.

**The contract** (each line is testable):

| # | Part | Rule |
|---|---|---|
| C1 | **One session** | One login entry per compositor. The start script launches everything. No second bar, notifier, launcher, wallpaper tool or lock screen is ever running. |
| C2 | **One launcher** | `Meta+Space` opens the launcher (the command palette; its look is the `launcherStyle` axis) in every preset. It finds apps, files, commands, windows, calculator results and settings pages. |
| C3 | **One System menu** | One place for lock, sleep, restart, shut down, log out, screenshots, recording, night light, network, Bluetooth, audio, power profile, and "Settings". The shell shows it in every preset (CONTROL). |
| C4 | **One settings app** | The TUNER is the only settings app. It covers: looks (all preset knobs), compositor behaviour, input, monitors, wallpaper, night light, default apps, startup apps, keybindings, notifications, power, about and backup. `wcm`, `nwg-*` and `hyprland` GUI tools are never required. |
| C5 | **One theme switch** | Choosing a preset, a palette or a part restyles shell, frame, GTK, Qt, icons, cursor, terminal, fastfetch, lock and wallpaper **in one atomic step**, with a preview and a revert (see "Safe apply" below). |
| C6 | **One keybinding set** | The same default keys in every preset and on both compositors (below). A **generated cheat sheet** (`Meta+/`) always shows the live bindings. |
| C7 | **Bundled defaults** | The ReviSH apps (spec §7): DRAGNET (browser), GLOAM (media), GRINDER (music). The floating panels (spec §5.8): TAPEDECK, HOURGLASS, SCRIBE, SONAR, SIPHON, ALMANAC, COMMANDS, TUNER. Also: screenshot tool, screen recorder, clipboard history, notification centre, polkit prompt, power menu, volume/brightness OSD, wallpaper picker. All work without extra setup. DRAGNET is the default browser and GLOAM the default media player, and the user can change both (P8). |
| C8 | **First-run welcome** | The first login opens a short welcome: pick a preset, check dependencies, pick default apps, show the keys. Dependencies are checked by `selfcheck.sh`. Missing items are listed with the one command that fixes each (P10). |
| C9 | **Same behaviour on both compositors** | Same keys, same menus, same settings, same lock. Differences are limited to what 0.4 lists, and the Settings app shows those as dimmed knobs with a reason. |
| C10 | **Customisable by part** | Any part can be replaced (see "Parts" in 0.15). Replacing a part never breaks another part. |
| C11 | **Safe apply** | Every change that can make the screen unusable (preset, monitor layout, compositor plugin set) shows a **15 second revert countdown**. No click keeps the old state. Every apply creates an undo step. |
| C12 | **No Plasma, no wcm, no leftovers** | See D7. ReviSH never starts a service from another desktop environment. |

**Default keys** (same on both compositors; the user can rebind all of them in the TUNER):

| Keys | Action |
|---|---|
| `Meta+Space` | Launcher |
| `Meta+Return` | Terminal |
| `Meta+E` | File manager (`Config.fileManager`) |
| `Meta+Q` | Close window |
| `Meta+F` | Toggle fullscreen |
| `Meta+V` | Toggle floating (Hyprland) or toggle tiling for this window (Wayfire with `simple-tile`) |
| `Meta+Arrows` | Move focus |
| `Meta+Shift+Arrows` | Move window |
| `Meta+1…9` | Go to workspace N (on Wayfire: viewport N) |
| `Meta+Shift+1…9` | Send window to workspace N |
| `Meta+Tab` | Window switcher (drawn by the shell) |
| `Meta+C` | CONTROL (system menu and quick settings) |
| `Meta+N` | Notification centre |
| `Meta+L` | Lock |
| `Meta+,` | Settings (TUNER) |
| `Meta+/` | Keybinding cheat sheet |
| `Print` / `Meta+Print` | Screenshot region / full screen |
| `Meta+Shift+R` | Screen recording toggle |
| `Meta+I` (hold) | Insight, when the Insight component is enabled. It is on by default in OCCULT and off elsewhere, but any user can turn it on (rule 12) |

Presets may add keys but never remove or move the default ones. OCCULT's "places" use the same `Meta+1…9` keys.

**Compositor access.** The shell does not talk to compositor config files while running. It talks to the **adapter** (Hyprland: `hyprctl` + generated file; Wayfire: IPC + the marked block in `wayfire.ini`). This is how the one settings app can change compositor behaviour on both.

### 0.15 Settings model: every option, always available

Goal (D11): **every knob of every preset is always present in Settings.** A preset does not hide or unlock options. It only sets their default values.

**Principles**

1. **A flat registry.** `Settings.schema` holds one entry per knob. Every knob from every preset's subsection 12, from the spec's TUNER, and from the adapters (compositor behaviour) is in it, all the time.
2. **Organised by area, not by preset.** The user browses *Frame*, *Panels*, *Launcher*, *Notifications*, *Motion*, *Colour*, *Type*, *Sound*, *Desktop*, *Input*, *Monitors*, *Keys*, *Apps*, *Language*. Each knob shows a small tag, "from OCCULT", so people can tell where it came from. A **search box** finds any knob by name or id.
3. **A preset is a named bundle of values (P2).** Applying a preset writes all values. The user's own edits are **overrides** stored separately (P5), so updating the app never loses them.
4. **Borrowing.** Because of rule 12 in 0.9 (no component reads the preset name), the user can set any knob in any preset. Example: AERO with OCCULT's hold-to-confirm, or GRAPHITE FLOW with the 3270 phosphor glow.
5. **"My changes".** A page lists every override against the current preset's defaults, each with a reset button. Buttons: *Save as my preset* (becomes a user preset, stored as a bundle), *Export* and *Import* (a single JSON file), *Share* (the same file, with palette only if the user wants P3).
6. **Reset at four levels:** per knob, per group, to the preset's defaults, and global factory reset. Each shows what will change before it applies.
7. **Honest about requirements.** A knob whose requirement is not met (compositor, plugin, protocol, font) is **dimmed with a reason**, not hidden: "Needs Hyprland" or "Needs `revish-deco`". Its value is still stored, so it works after the user installs the missing piece or switches compositor (P10).
8. **Safe apply** (C11) wraps risky knobs, marked `risky` in the schema.
9. **Expert flag.** Knobs marked `expert` appear only when "Show expert options" is on. They are never *absent*, only collapsed behind one switch.

**Parts.** A preset is made of eight independent slots. The user may pick each slot's source separately:

| Slot | Holds | Example of mixing |
|---|---|---|
| **Structure** | The axes: surface, bar, dock, launcher, notification, control, desktop layout, bar position | GRAPHITE FLOW structure with OCCULT colours |
| **Palette** | Colour roles (P3, theme packs) | NEON NOIR palette on AERO structure |
| **Type** | The three font families and sizes | PORCELAIN structure with a mono UI |
| **Motion** | Motion style, curves, durations, reduced-motion defaults | BLACKOUT with AERO motion |
| **Ambience** | Texture, glow, scanlines, grain, sound | MAXIMALIST structure with calm ambience |
| **Native frame** | Frame tokens (0.6): border, radius, shadow, blur, title bar, buttons, placement | A tiled Hyprland with 3.1-style title bars |
| **Toolkit and icons** | GTK, Qt, icon theme, cursor, terminal, fastfetch | Dark GTK on a light shell |
| **Language** | Vocabulary layer (OCCULT's renaming) | Plain English everywhere, or "relic" words on any preset |

Choosing a preset sets all eight slots. Choosing a single slot changes only that slot and marks the result "custom". Theme packs (P3) are the *Palette* slot only. This keeps P2 and P3 intact: a preset is still a full-write bundle; a slot swap is a partial write the user asked for.

**Schema fields.** Every knob has:

| Field | Meaning |
|---|---|
| `id` | Stable key, such as `frame.border.width` or `occult.insight.hold` |
| `group` | Settings area and subgroup |
| `label`, `help` | Plain-English name and one-line help |
| `type` | `bool`, `int`, `float`, `enum`, `color`, `font`, `path`, `list`, `keybind` |
| `default` | A map: value per preset, plus one global fallback |
| `range` / `options` | Limits or allowed values |
| `slot` | Which of the eight parts it belongs to |
| `appliesTo` | `shell`, `hyprland`, `wayfire`, `toolkit`, `system` |
| `requires` | Compositor, plugin, protocol, font or tool, with a version if needed |
| `restart` | `none`, `shell`, `compositor` or `session` |
| `risky` | True if Safe apply must wrap it |
| `expert` | True if hidden unless expert options are on |
| `introducedBy` | The preset that first needed it (the "from" tag) |

**Consequences for the presets**

- Each subsection 12 below lists knobs with their **default for that preset**. It does not decide visibility.
- Knob ids are global. If two presets need the same behaviour, they share one knob with different defaults. Do not create `aero.glossStrength` and `neon.glossStrength`; create `glass.gloss.strength`.
- Knobs that only make sense with one structure (for example OCCULT's `strain.*`) are still in the registry. If the matching component is not on screen, the knob is dimmed with the reason "Needs the Strain meter component", and the user can add that component.
- A preset-specific *component* (the 3270 status line, the DOS F-key bar, OCCULT's place indicator) is a **component the user can enable on any structure**. It is not tied to its preset. This is what makes the knobs usable everywhere.
- Each preset still passes its acceptance checklist **with default values**. Mixed combinations are the user's responsibility, but must never crash or leave the screen unreadable. The contrast guard (rule 4 in 0.9) warns when a mix breaks it.

---

# Part 1 — Hard-edged and text-mode presets

---

## Preset 1 — MAXIMALIST

**Id:** `maximalist` · **Public name:** MAXIMALIST · **Work type:** **FROZEN** (decision D2)

#### 1.1 Identity

- **Intent:** The default preset. A calm black-and-white retro-unix HUD: command-palette launcher, ASCII meters, bracket frames, CRT scanlines and typewriter headers.
- **Must read as:** calm · monochrome · terminal.
- **Role in the project:** every other preset is judged against it, and every shared component must keep rendering it unchanged.

#### 1.2 Reference

The original look of ReviSH. It is the black-and-white retro-unix HUD from the project's start. The code is the source of truth. This file does not redefine it.

#### 1.3 Rules

**Frozen means:**

1. No change to any axis value, palette role, font, size, geometry or motion setting.
2. Allowed changes are only these:
   - Bug fixes from spec §9.1 (layout scaling), as long as the default result looks the same.
   - Backend adapters that reproduce the same look on Hyprland and Wayfire.
   - New TUNER knobs whose default equals today's behaviour.
3. **Regression guard.** All other presets share components with MAXIMALIST. Before changing any shared component:
   1. Capture golden screenshots of MAXIMALIST: bar, launcher, CONTROL, notifications, admin, one floating panel, lock screen.
   2. Make the change.
   3. Capture again and compare. Any visible difference is a bug.

#### 1.4 Axes

Values come from the code. The spec names only these:

| Axis | Value | Note |
|---|---|---|
| `surfaceStyle` | `hud` | Bracket frames |
| `barStyle` | `hud` | Fixed module order (spec §5.2) |
| `dockStyle` | as in code | |
| `launcherStyle` | `palette` | Ranked search, prefixes `>` `;` `:` |
| `notificationStyle` | `hud` | |
| `controlStyle` | `hud` | |
| `motionStyle` | as in code | CRT / typewriter feel |
| `meterStyle` | `ascii` | |
| `iconStyle` | as in code | |
| `desktopLayout` | as in code | |

#### 1.5 Palette

Frozen. Black, white and grey steps. Hex values live in `Theme.qml`. Do not copy them here, so there is one source.

#### 1.6 Type

Frozen. Monospace-led. Families and sizes live in `Theme.qml`.

#### 1.7 Geometry and surfaces

Frozen. Bracket corners, hairline borders, no blur, no shadow.

#### 1.8 Shell components

Frozen. For reference, from the spec:

- **Bar:** modules launcher, workspaces, overview, media, cpu, mem, gpu, temp, … clock. Thermoptic idle fade.
- **Launcher:** one ranked search. Prefixes `>`, `;`, `:`.
- **CONTROL, notifications, OSD, admin, floating panels:** as built.
- **Ambience:** CRT scanlines and grain, typewriter headers, radial Cava visualizer on the desktop layer.

#### 1.9 Motion and ambience

Frozen.

#### 1.10 Native layer

The current session (which still runs on KWin) is the reference until it is retired. Hyprland and Wayfire must match it **by eye**.

| Token | Value | Note |
|---|---|---|
| `border.width` | 1 | `[verify]` against the current session |
| `border.active` | white (or the HUD's active line colour) | |
| `border.inactive` | dim grey | |
| `border.style` | `single` | |
| `radius` | 0 | |
| `gap.in` / `gap.out` | 0 / 0 | |
| `shadow` | none | |
| `blur` | none | |
| `titlebar` | thin, flat, text only | `[verify]` against the current session |
| `anim` | none or `snappy` | match the current session's effects |
| `win.default` | tiled on Hyprland | |

**Exceptions:**

- **Hyprland:** no title bar. The title shows in the shell's window strip.
- **Wayfire (stock):** `decoration` with `title_height` 18, `border_size` 1, active and inactive colours from the tokens above, stock buttons, no rounding plugin, no shadow plugin. This matches by eye `[verify]`.
- **Wayfire + `revish-deco`:** flat title bar in the panel colour with 1-bit SVG buttons.

**First step, before leaving the current session:** capture golden screenshots and the frame settings into the repo. They are the target both adapters match. After the migration this look can no longer be read from a live session.

#### 1.11 Toolkit and system

- **Scheme:** existing `ReviSH MAXIMALIST`.
- **GTK / Qt:** generated from the same scheme. Square corners, 1px borders.
- **Icons, cursor, terminal, fish, fastfetch, lock, login:** as they are now.

#### 1.12 Settings knobs

*These knobs exist in Settings at all times, for every preset. This preset only sets their defaults (0.15).*

None new.

#### 1.13 Acceptance

- [ ] Golden screenshots before and after any shared change are identical.
- [ ] Hyprland and Wayfire sessions match the golden screenshots side by side.
- [ ] Applying MAXIMALIST after any other preset restores it exactly (P2).

#### 1.14 Pitfalls

- "Small improvements" to MAXIMALIST while working on another preset.
- A shared component (`Box`, `Brackets`, `Txt`) gaining a default that changes MAXIMALIST.
- Preset-specific code that fires for every preset except MAXIMALIST. Prefer opt-in axes with default off.

---

## Preset 2 — BLACKOUT

**Id:** `blackout` · **Public name:** BLACKOUT · **Work type:** polish + new native layer

#### 2.1 Identity

- **Intent:** Pure OLED black. Everything is square, flat and hard-edged. The launcher is a full-screen app grid.
- **Must read as:** black · hard · minimal.

#### 2.2 Reference

- Cockpit and instrument displays: white linework on black.
- OLED-first UI: true black saves power and hides screen edges.
- A full-screen application grid, restyled with no softness at all.
- Selection by **inverse video** (white block, black text), as on a terminal.

#### 2.3 Rules

**Do:**

- Make every surface exactly `#000000`. No near-black greys.
- Separate things with 1px lines, not with fills.
- Draw hard bracket corners on floating surfaces.
- Show selection as inverted: white fill, black text.
- Use colour **only for state**: ok, warn, danger.

**Don't:**

- No blur, shadow, glass, gradient, rounding or translucency.
- No easing curves. Fades are linear and short, or cuts.
- No CRT scanlines or grain. That is MAXIMALIST's job.

#### 2.4 Axes

| Axis | Value | Note |
|---|---|---|
| `surfaceStyle` | `hud` | with a hard-bracket option |
| `barStyle` | `hud` | |
| `dockStyle` | `shelf` | autohide |
| `launcherStyle` | `plasma-fullscreen` | The defining structure. Rename to `fullscreen-grid` (Appendix A) |
| `notificationStyle` | `hud` | |
| `controlStyle` | `hud` | |
| `motionStyle` | `snappy` | |
| `meterStyle` | `blocks` | Solid blocks read best on black |
| `iconStyle` | `mono` | White glyph icons only |
| `desktopLayout` | `panel+dock` | |
| `barPosition` | `top` | |

#### 2.5 Palette

| Role | Hex | Use |
|---|---|---|
| `bg` | `#000000` | Desktop fallback |
| `panel` | `#000000` | Bar, dock |
| `surface` | `#000000` | All windows, cards |
| `surfaceAlt` | `#121212` | Hover or inset only. Never a resting surface |
| `border` | `#3A3A3A` | Dividers, resting frames |
| `borderStrong` | `#FFFFFF` | Active frames, brackets |
| `fg` | `#F2F2F2` | Body text |
| `fgDim` | `#8C8C8C` | Secondary text |
| `accent` | `#FFFFFF` | Focus, selection fill |
| `accent2` | `#BDBDBD` | Secondary emphasis |
| `select` | `#FFFFFF` | Selection background |
| `selectFg` | `#000000` | Text on selection |
| `ok` | `#3DDC84` | State only |
| `warn` | `#FFB020` | State only |
| `danger` | `#FF3B30` | State only |

#### 2.6 Type

| Role | Primary | Fallback | Size |
|---|---|---|---|
| UI | Inter | Noto Sans | 13 px base, labels uppercase with +6 % tracking |
| Display | Inter Tight | Inter | 28 px (launcher headings) |
| Terminal | JetBrains Mono | DejaVu Sans Mono | 13 px |

All sizes scale from the surface height (§9.1).

#### 2.7 Geometry and surfaces

| Property | Value |
|---|---|
| Radius | 0 |
| Border | 1 px |
| Brackets | on, 10 px legs, 1 px |
| Shadow | none |
| Gap | 0 (bar flush to the screen edge) |
| Pad | 8 px |
| Opacity | 1.0 on every surface |
| Blur | none |

#### 2.8 Shell components

- **Bar:** top, full width, one text row. Labels uppercase, separated by `│`. Clock on the right. 1px `border` line underneath.
- **Dock:** autohide shelf. 40 px square tiles with a 1px outline. A running app has a 2px white underline. Hover inverts the tile.
- **Launcher:** full-screen black.
  - Search field top-left with an underline only.
  - Category list on the left, as a hard list.
  - App grid with 96 px mono icons and uppercase labels.
  - Selection inverts the tile.
  - Prefixes `>` `;` `:` still work in the search field.
- **Notifications:** top-right cards. Black, 1px white border, corner brackets, uppercase title. Progress as block bars.
- **CONTROL:** panel flush to the right edge. Toggles are squares: filled means on. Sliders are block bars.
- **OSD:** bottom centre. A 20-segment block bar.
- **Admin:** black, white 1px frames, black PTYs.
- **Floating panels:** 1px white title strip with an uppercase title. Inverted while focused.
- **Lock:** pure black. Large clock. Nothing else.

#### 2.9 Motion and ambience

- Windows and panels: 90 ms linear fade, or a cut when `motionStyle = none`.
- No scanlines, grain, glow or vignette.
- Visualizer: `bars`, white.
- **OLED burn-in:** use the existing idle fade (spec §5.2). Static white elements dim after `idleFadeSeconds`.

#### 2.10 Native layer

| Token | Value |
|---|---|
| `border.width` | 1 |
| `border.active` | `#FFFFFF` |
| `border.inactive` | `#3A3A3A` |
| `border.style` | `single` |
| `radius` | 0 |
| `gap.in` / `gap.out` | 0 / 0 |
| `shadow` | none |
| `blur` | none |
| `titlebar` | 20 px, bg `#000000`, text `#FFFFFF`, uppercase, left-aligned |
| `buttons.layout` | right: minimise, maximise, close |
| `buttons.art` | 9 px outlined squares, white |
| `anim` | linear, 90 ms |
| `win.default` | tiled on Hyprland, floating elsewhere |
| `win.placement` | `smart` |
| `focus.dim` | 0 |

**Exceptions:**

- **Hyprland:** frameless. Active window gets the 1px white border. Title bar only if `hyprbars` is present.
- **Wayfire (stock):** `border_size` 1, `active_color` `#FFFFFF`, `inactive_color` `#3A3A3A`. The frame is one colour, so the 20 px black title bar is not possible `[verify]`. Use `title_height` 0 if the plugin allows it, otherwise keep the thin white frame and show the title in the shell's window strip. Fidelity: ~.
- **Wayfire + `revish-deco`:** black 20 px title bar with white uppercase text and outlined 9 px square buttons. Fidelity: ✓.

#### 2.11 Toolkit and system

- **Scheme `ReviSH BLACKOUT`:** Window, Base `#000000`. Alternate `#121212`. Text `#F2F2F2`. Highlight `#FFFFFF`. HighlightedText `#000000`. **Tooltips must also be black.**
- **GTK:** square corners, 1px `#3A3A3A` borders, no shadows.
- **Qt:** Kvantum theme with zero radius `[verify]`.
- **Icons:** white monochrome symbolic set, `revish-mono`.
- **Cursor:** white arrow with a 1px black outline, 24 px.
- **Terminal:** bg `#000000`, fg `#F2F2F2`, white block cursor.
- **fastfetch:** polish pass. Hard single-line frame, one colour.
- **Login (Ly):** black, white text, no art.

#### 2.12 Settings knobs

*These knobs exist in Settings at all times, for every preset. This preset only sets their defaults (0.15).*

- `bracket.on`, `bracket.length`
- `trueBlack` (force `#000000` everywhere, or allow `surfaceAlt`)
- `invertSelection` (inverse video or accent fill)
- `launcher.gridColumns`, `launcher.iconSize`

#### 2.13 Acceptance

- [ ] Ten sampled pixels from each of bar, launcher, CONTROL, notification and admin screenshots are exactly `0,0,0`.
- [ ] No surface has alpha below 1.
- [ ] No corner radius above 0 anywhere, including GTK and Qt dialogs.
- [ ] Selection is inverted in launcher, lists and menus.
- [ ] Tooltips and popups are black.
- [ ] The three compositor sessions match in side-by-side screenshots.

#### 2.14 Pitfalls

- Dark-grey drift (`#111`) from reused components.
- Qt tooltips and menus keeping a default grey.
- GTK client-side shadows on libadwaita dialogs.
- Anti-aliased grey edges at fractional scale. Prefer integer scale.
- Static white UI burning into the OLED. Keep the idle fade on.

---

## Preset 3 — TERMINAL

**Id:** `terminal` · **Public name:** TERMINAL · **Work type:** polish + new native layer

#### 3.1 Identity

- **Intent:** A desktop that behaves like a terminal multiplexer. Compact, keyboard-first, text only.
- **Must read as:** dense · keyboard · tmux.

#### 3.2 Reference

- The `tmux` status line, `dmenu`, `dwm`, and tiling-WM bars.
- It is a modern terminal workstation, not a historical system.
- The 16-colour ANSI palette is the whole colour vocabulary.

#### 3.3 Rules

**Do:**

- Show everything as text. Use glyphs, not images.
- Keep the bar to one status line at the bottom.
- Show the active item inverted.
- Make every action reachable from the keyboard.

**Don't:**

- No dock. No icons as images. No shadows, blur or rounding.
- No animation longer than 80 ms.
- No proportional fonts in the shell.

#### 3.4 Axes

| Axis | Value | Note |
|---|---|---|
| `surfaceStyle` | `flat` | |
| `barStyle` | `workbench` | The tiny bottom bar |
| `dockStyle` | `none` | |
| `launcherStyle` | `compact` | dmenu-like |
| `notificationStyle` | `toast` | One line |
| `controlStyle` | `compact` | Text list |
| `motionStyle` | `none` | |
| `meterStyle` | `blocks` | with text labels |
| `iconStyle` | `mono` | glyphs only |
| `desktopLayout` | `bar` | |
| `barPosition` | `bottom` | |

#### 3.5 Palette

| Role | Hex | Use |
|---|---|---|
| `bg` | `#0C0C0C` | Desktop fallback |
| `panel` | `#161616` | Status line |
| `surface` | `#0C0C0C` | Windows |
| `surfaceAlt` | `#1E1E1E` | Hover, inactive tab |
| `border` | `#3A3A3A` | Dividers |
| `fg` | `#D0D0D0` | Body text |
| `fgDim` | `#7A7A7A` | Secondary text |
| `accent` | `#34E2E2` | Active window, active workspace |
| `accent2` | `#8AE234` | Secondary highlight |
| `select` | `#34E2E2` | Selection |
| `selectFg` | `#0C0C0C` | Text on selection |
| `ok` | `#8AE234` | |
| `warn` | `#FCE94F` | |
| `danger` | `#EF2929` | |

**ANSI 16** (Tango-style):

| Normal | Hex | Bright | Hex |
|---|---|---|---|
| black | `#0C0C0C` | black | `#555753` |
| red | `#CC0000` | red | `#EF2929` |
| green | `#4E9A06` | green | `#8AE234` |
| yellow | `#C4A000` | yellow | `#FCE94F` |
| blue | `#3465A4` | blue | `#729FCF` |
| magenta | `#75507B` | magenta | `#AD7FA8` |
| cyan | `#06989A` | cyan | `#34E2E2` |
| white | `#D3D7CF` | white | `#EEEEEC` |

#### 3.6 Type

All three roles use one monospace family.

| Role | Primary | Fallback | Size |
|---|---|---|---|
| UI, display, terminal | Terminus | JetBrains Mono, DejaVu Sans Mono | 12 px (one row = 16 px) |

#### 3.7 Geometry and surfaces

| Property | Value |
|---|---|
| Radius | 0 |
| Border | 1 px |
| Shadow | none |
| Gap | 0 |
| Pad | 4–6 px |
| Bar height | one text row + 2 px, derived from the font size |
| Opacity | 1.0 |
| Blur | none |

#### 3.8 Shell components

- **Bar (bottom):** tmux-style segments.
  - Left: `[0] 1:web 2:code* 3:term`. The active workspace is inverted.
  - Centre: focused window title, truncated.
  - Right: `cpu 12% mem 41% net ↓ 1.2M │ 12:34`.
- **Launcher:** a single input line at the top of the screen with a horizontal match list, or a vertical list of at most 8 lines. Prefixes `>` `;` `:` work.
- **Notifications:** a one-line toast at top right, or a message in the bar for 3 s. History lives in CONTROL.
- **CONTROL:** a text list with `[x]` and `[ ]` toggles.
- **OSD:** text in the bar for 1 s: `vol [#####-----] 50%`.
- **Admin, floating panels:** 1px frames, no extra decoration.
- **Lock:** text only: `locked — user@host`, then `Password:`.

#### 3.9 Motion and ambience

- No motion. Instant.
- Block cursor blinking at 530 ms, in text inputs only.
- No CRT effect. Visualizer: `bars` made of block glyphs `▁▂▃▄▅▆▇█`.

#### 3.10 Native layer

| Token | Value |
|---|---|
| `border.width` | 1 |
| `border.active` | `#34E2E2` |
| `border.inactive` | `#3A3A3A` |
| `border.style` | `single` |
| `radius` | 0 |
| `gap.in` / `gap.out` | 0 / 0 |
| `shadow` | none |
| `blur` | none |
| `titlebar` | 18 px, bg `#161616`, text `#D0D0D0`, active text `#34E2E2` |
| `buttons.layout` | right: close only |
| `buttons.art` | text-like `[x]` bitmap |
| `anim` | none |
| `win.default` | **tiled** on Hyprland |
| `win.placement` | `smart` |
| `focus.dim` | 0 |

**Exceptions:**

- **Hyprland:** dwindle layout, zero gaps. No title bar unless `hyprbars` is present.
- **Wayfire:** floating by default. Enable the `simple-tile` plugin to tile (`tile_by_default`) `[verify]`. The 18 px title bar is flat in stock `decoration`; the `[x]` button art needs `revish-deco`.

#### 3.11 Toolkit and system

- **Scheme:** from the palette. Highlight `#34E2E2`, HighlightedText `#0C0C0C`.
- **GTK / Qt:** flat, 1px borders, monospace UI font where layouts allow.
- **Icons:** symbolic mono. Never coloured.
- **Cursor:** plain arrow, 1px outline.
- **Terminal:** the ANSI table above. Terminus 12.
- **fish prompt:** `user@host path $`.
- **fastfetch:** polish. Compact, at most 8 lines, small ASCII art.
- **Login (Ly):** text login.

#### 3.12 Settings knobs

*These knobs exist in Settings at all times, for every preset. This preset only sets their defaults (0.15).*

- `statusline.format` (segment order and separators)
- `statusline.activeStyle` (`inverse` or `underline`)
- `launcher.lines`, `launcher.position` (`top`, `bottom`, `center`)
- `ansi.variant` (Tango, Solarized-like, custom)
- `cursor.blink`

#### 3.13 Acceptance

- [ ] Bar height equals one font row + 2 px at three font sizes.
- [ ] Every shell string is monospace.
- [ ] No raster image appears in the shell, only glyphs.
- [ ] Hyprland tiles by default. Wayfire floats unless `simple-tile` is enabled.
- [ ] Launcher fits the stated line count and ranks by `Usage`.

#### 3.14 Pitfalls

- Nerd-font glyphs with uneven widths break alignment. Pin glyph widths.
- A tiny bar at fractional scale gets sub-pixel gaps.
- Mixing in a proportional font through a Qt or GTK dialog.

---

## Preset 4 — IBM 3270

**Id:** `ibm-3270` · **Public name (suggested):** MAINFRAME GREEN · **Work type:** polish + new native layer

#### 4.1 Identity

- **Intent:** A green-phosphor mainframe terminal. The whole desktop is a screen of fields, a command line and a status row.
- **Must read as:** green · block-mode · fields.

#### 4.2 Reference

The IBM 3270 family of block-mode terminals, and emulators such as `x3270`.

- **Screen:** a character grid. 80 columns × 24 rows is the common model.
- **Colour:** most 3278 units were monochrome green phosphor. Normal intensity is plain green. **High intensity** is a brighter, whiter green. The colour 3279 added blue, red, pink, green, turquoise, yellow and white.
- **Fields:** the screen is divided into *protected* fields (labels, read-only) and *unprotected* fields (input). Emulators draw input fields with an underline.
- **OIA:** the Operator Information Area is the bottom row. It shows system state, an input-inhibited indicator, insert mode, and cursor position.
- **PF keys:** a row above the OIA lists function keys, for example `PF3=End  PF12=Cancel`.
- **ISPF style:** menus show `Option ===>` and a numbered list. Settings screens use **dot leaders**: `Volume . . . . . : 40`.
- **Block mode:** the screen is sent on Enter, not per key.

#### 4.3 Rules

**Do:**

- Lay out everything on the character grid. Every size is a whole number of cells.
- Draw borders with box-drawing glyphs, 1 cell wide.
- Use intensity, underline and reverse video for emphasis.
- Show state in the OIA row.
- Make all redraws instant.

**Don't:**

- No gradients, icons, rounding, shadows or blur.
- No proportional fonts in the shell.
- No colour outside the 3279 set, and use that set sparingly.

#### 4.4 Axes

| Axis | Value | Note |
|---|---|---|
| `surfaceStyle` | `flat` | Box-drawing frames |
| `barStyle` | `workbench` | Bottom row acts as the OIA |
| `dockStyle` | `none` | |
| `launcherStyle` | `compact` | Target: numbered ISPF menu `[new]` value `menu-numbered` |
| `notificationStyle` | `dialog` | Plus a message line for minor ones |
| `controlStyle` | `compact` | Dot-leader form |
| `motionStyle` | `none` | |
| `meterStyle` | `ascii` | `[#####.....]` |
| `iconStyle` | `mono` | Text only |
| `desktopLayout` | `bar` | |
| `barPosition` | `bottom` | |

#### 4.5 Palette

| Role | Hex | Use |
|---|---|---|
| `bg` | `#000000` | Everything |
| `panel` | `#000000` | OIA row |
| `surface` | `#000000` | Windows |
| `surfaceAlt` | `#0A1F0A` | Input field background |
| `border` | `#1F8F1F` | Frames |
| `fg` | `#33FF33` | Normal intensity |
| `fgDim` | `#1FA01F` | Low intensity |
| `accent` | `#B8FFB8` | High intensity |
| `accent2` | `#33FF33` | |
| `select` | `#33FF33` | Reverse video background |
| `selectFg` | `#000000` | Reverse video text |
| `ok` | `#33FF33` | |
| `warn` | `#E6E64D` | 3279 yellow |
| `danger` | `#FF5555` | 3279 red |
| `labelBlue` | `#6F8FFF` | 3279 blue for protected labels, used rarely |
| `glow` | `#33FF33` at 25 % | Phosphor bloom |

#### 4.6 Type

| Role | Primary | Fallback | Size |
|---|---|---|---|
| UI, display, terminal | IBM 3270 font (`3270font` project) `[licence?]` | Terminus, DejaVu Sans Mono | one cell size per scale, for example 9 × 18 px at 1×, 18 × 36 px at 2× |

Pick the font size so the cell is a whole number of pixels. All layout is in cells.

#### 4.7 Geometry and surfaces

| Property | Value |
|---|---|
| Radius | 0 |
| Border | 1 cell of box-drawing glyphs |
| Shadow | none |
| Gap | 0 |
| Pad | 1 cell |
| Opacity | 1.0 |
| Blur | none |
| Bloom | 0.25 (glow around text) |
| Scanlines | low, on |
| Curvature | off |

#### 4.8 Shell components

- **Bar = OIA row (bottom, 1 cell tall).**
  - Left: `READY` or `X SYSTEM`, and `MORE...` when a list is cut off.
  - Middle: session id (the workspace letter).
  - Right: `CPU 012%  MEM 041%  14:05:09`, and pointer position `024/001`.
- **PF-key row** sits above the OIA. It shows the keys of the focused panel, for example `F1=Help F3=End F12=Cancel`. In admin it shows the real F1–F8 row actions (spec §5.7).
- **Launcher:** an ISPF primary-option menu.
  - Top: an action bar `Menu  Utilities  Options  Help`.
  - Body: `Option ===> _` and a numbered list of ranked results.
  - A number plus Enter runs that entry. Typing text filters. Prefixes `>` `;` `:` still work.
- **Notifications:** a message line above the PF row: `MSG: text`, cleared on the next key. Urgent ones open a boxed dialog with a reverse-video title.
- **CONTROL:** a full-screen form with dot leaders and fields: `Volume . . . . . : [ 40]`.
- **OSD:** the message line.
- **Admin:** header `Command ===>`. Resource strip as a row of fields.
- **Floating panels:** 1-cell box frame, title in reverse video.
- **Lock:** `ENTER PASSWORD ===>` with hidden input and a keyboard-locked indicator.

#### 4.9 Motion and ambience

- No motion. Panels appear instantly.
- Optional "screen paint": a top-to-bottom reveal over 120 ms (reuses the typewriter feature). Default off.
- Block cursor, 1 Hz blink, in input fields only.
- Visualizer: `bars` as green block glyphs.
- Phosphor bloom, scanlines, flicker and curvature are knobs. **Flicker defaults to off.**

#### 4.10 Native layer

| Token | Value |
|---|---|
| `border.width` | 1 |
| `border.active` | `#33FF33` |
| `border.inactive` | `#145214` |
| `border.style` | `single` |
| `radius` | 0 |
| `gap.in` / `gap.out` | 0 / 0 |
| `shadow` | optional glow: size 6, colour `#33FF33` at 15 % |
| `blur` | none |
| `titlebar` | 1 cell high. Inactive: bg `#000000`, text `#33FF33`. **Active: reverse video** (bg `#33FF33`, text `#000000`) |
| `buttons.layout` | right: close |
| `buttons.art` | text `[X]` bitmap |
| `anim` | none |
| `win.default` | tiled on Hyprland (each window is a session) |
| `win.placement` | `smart` |
| `focus.dim` | 0 |

**Exceptions:**

- **Hyprland:** the glow shadow is a nice-to-have. Without `hyprbars`, frameless with a 1px border.
- **Wayfire (stock):** `decoration` frame, 1 px, one colour per state. The reverse-video title bar needs a title bar whose colour differs from the border, so stock gives a plain frame with the title in the shell's window strip. Fidelity: ~.
- **Wayfire + `revish-deco`:** one-cell title bar in reverse video when active, text `[X]` button, optional glow through `wayfire-shadows`. Fidelity: ✓.

#### 4.11 Toolkit and system

- **Scheme:** Window `#000000`, Base `#000000`, Text `#33FF33`, Highlight `#33FF33`, HighlightedText `#000000`, Link `#B8FFB8`.
- **GTK / Qt:** flat, monospace UI font. Layouts can overflow in monospace, so allow the `font.ui` fallback.
- **Icons:** none, or green mono symbolic.
- **Cursor:** solid green block or a plain green arrow.
- **Terminal:** bg `#000000`, fg `#33FF33`. ANSI colours map to green intensities. Blue, red and yellow use the 3279 values.
- **fish prompt:** `===> `.
- **fastfetch:** polish. Generic block art. No vendor name.
- **Login (Ly):** `ENTER USERID ===>` and `ENTER PASSWORD ===>`.

#### 4.12 Settings knobs

*These knobs exist in Settings at all times, for every preset. This preset only sets their defaults (0.15).*

- `phosphor` (`green`, `amber`, `white`): recolours the whole preset, the toolkit colour scheme and the terminal.
- `bloom`, `scanline`, `flicker`, `curvature`
- `cellScale`
- `oia.show`, `pfRow.show`
- `dotLeaders`
- `launcher.numbered`

#### 4.13 Acceptance

- [ ] Every shell width and height is a whole number of cells at 1×, 1.5× and 2×.
- [ ] The OIA row shows at least six live fields.
- [ ] The launcher runs an entry by number plus Enter.
- [ ] CONTROL shows dot leaders.
- [ ] No raster icon appears in the shell.
- [ ] Switching `phosphor` recolours shell, toolkit scheme, alacritty and fastfetch.
- [ ] Contrast checks pass (0.9 rule 4).

#### 4.14 Pitfalls

- Fractional scaling breaks the cell grid. Snap the font size to whole cells.
- Apps with proportional fonts (a browser) cannot be matched. Only the chrome matches.
- Flicker and strong bloom can hurt. Keep them off by default and honour a reduced-motion setting.
- Glow applied to the text layer blurs the text. Apply it to a separate layer.

---

## Preset 5 — MS-DOS

**Id:** `ms-dos` · **Public name (suggested):** VGA BLUE · **Work type:** polish + new native layer

#### 5.1 Identity

- **Intent:** VGA blue text mode. Menus, double-line boxes, shadowed dialogs and an F-key bar.
- **Must read as:** blue · cells · double-line.

#### 5.2 Reference

Text-mode applications of the DOS era: the DOS shell, the QBasic editor, Norton Commander, and Turbo Vision tools such as the Borland IDEs.

- **Display:** an 80 × 25 text grid with 8 × 16 pixel cells and the 16 VGA colours.
- **Window frames:** double-line box glyphs `╔ ═ ╗ ║ ╚ ╝`. Title centred in the top border: `═[ Title ]═`.
- **Gadgets (Turbo Vision):** close `[■]` at top left, zoom `[↑]` at top right.
- **Dialogs:** grey body, black text, buttons `< OK >` with a shadow.
- **Shadows:** popups cast a 2-column × 1-row shadow made of darkened cells.
- **Menu bar:** grey row, black text, hotkey letter in red.
- **Selection:** green bar with black text (Turbo Vision) or cyan bar (Norton Commander).
- **F-key bar:** the last row, for example `1Help 2Menu 3View 4Edit 5Copy`. The number is grey on black. The label is black on cyan.

**The 16 VGA colours:**

| Name | Hex | Name | Hex |
|---|---|---|---|
| black | `#000000` | dark grey | `#555555` |
| blue | `#0000AA` | light blue | `#5555FF` |
| green | `#00AA00` | light green | `#55FF55` |
| cyan | `#00AAAA` | light cyan | `#55FFFF` |
| red | `#AA0000` | light red | `#FF5555` |
| magenta | `#AA00AA` | light magenta | `#FF55FF` |
| brown | `#AA5500` | yellow | `#FFFF55` |
| light grey | `#AAAAAA` | white | `#FFFFFF` |

#### 5.3 Rules

**Do:**

- Use an 8 × 16 cell grid. At HiDPI use 16 × 32. Integer scale only.
- Use only the 16 VGA colours.
- Draw frames with double-line glyphs.
- Give every popup shadow cells.
- Highlight hotkey letters.
- Render the bitmap font with anti-aliasing off.

**Don't:**

- No colour outside the 16. No gradients, rounding, blur or alpha. Shadow cells are the one allowed darkening.
- No smooth animation.
- No photo wallpaper. Use solid `#0000AA` or a tiled pattern.

#### 5.4 Axes

| Axis | Value | Note |
|---|---|---|
| `surfaceStyle` | `flat` | Target: `cell` `[new]` (box glyph frames, shadow cells) |
| `barStyle` | `workbench` | Top = menu bar |
| `dockStyle` | `taskstrip` | Bottom = F-key bar. Running apps are numbered 1–10 |
| `launcherStyle` | `compact` | Centred "Run" box |
| `notificationStyle` | `dialog` | Grey box, `< OK >` |
| `controlStyle` | `classic` | Setup-screen look |
| `motionStyle` | `none` | |
| `meterStyle` | `blocks` | `████░░░░` |
| `iconStyle` | `mono` | Mostly hidden. Text first |
| `desktopLayout` | `panel+dock` | Top bar + bottom strip |
| `barPosition` | `top` | |

#### 5.5 Palette

| Role | Hex | Use |
|---|---|---|
| `bg` | `#0000AA` | Desktop and window body |
| `panel` | `#AAAAAA` | Menu bar |
| `surface` | `#AAAAAA` | Dialogs, menus |
| `surfaceAlt` | `#00AAAA` | Inset, F-key labels |
| `border` | `#FFFFFF` | Frames |
| `fg` | `#000000` | Text on `surface` (grey) |
| `fgDim` | `#555555` | Disabled text on grey |
| `fgOnBg` | `#AAAAAA` | Text on the blue `bg` |
| `accent` | `#55FFFF` | Highlights on blue |
| `accent2` | `#FFFF55` | Hotkeys on blue, titles |
| `select` | `#00AAAA` | Selection bar |
| `selectFg` | `#000000` | Text on selection |
| `ok` | `#55FF55` | |
| `warn` | `#FFFF55` | |
| `danger` | `#FF5555` | |
| `hotkey` | `#AA0000` | Hotkey letter on grey |
| `shadow` | `#555555` on `#000000` | Shadow cells |

#### 5.6 Type

| Role | Primary | Fallback | Size |
|---|---|---|---|
| UI, display, terminal | Px437 IBM VGA 8x16 (VileR font pack, CC BY-SA 4.0. Check share-alike against the repo licence) | Unscii (public domain), Terminus | 16 px cell height at 1×, 32 px at 2× |

fontconfig rule for this font: `antialias = false`, `hinting = true`, `hintstyle = hintfull`.

#### 5.7 Geometry and surfaces

| Property | Value |
|---|---|
| Radius | 0 |
| Border | double line, 1 cell |
| Shadow | 2 columns right, 1 row down, hard-edged |
| Gap | 0, neighbouring windows share a border |
| Pad | 1 cell |
| Opacity | 1.0 |
| Blur | none |
| Text cursor | blinking underscore, 2 px tall |

#### 5.8 Shell components

- **Top bar (menu bar):** grey row, black text, red hotkey letters.
  - Left: menu items such as `≡ Menu  Windows  System  Help`. Each opens a drop-down popup, restyled as a shadowed grey box.
  - Right: text modules `CPU 12%  MEM 41%  14:05`.
- **Bottom strip (F-key bar):** `1Term 2Web 3Files …`. Each label is a running or pinned app. **F1–F10 focus them.** Context keys (admin F1–F8) override while a panel has focus.
- **Launcher:** a centred double-line box titled `Run`, a filter input, and a list with a cyan selection bar.
- **Notifications:** a centred grey dialog with double border, shadow and a `< OK >` button.
- **CONTROL:** a "Setup" screen: `[X]` checkboxes, `(•)` radio buttons, sliders as `◄■■■■□□□►`.
- **OSD:** a small dialog at bottom centre with a block bar.
- **Admin:** lists with a `░` scroll column and `▲ ▼` arrows. F1–F8 legend row.
- **Floating panels:** `╔═[■]══ TAPEDECK ══[↑]═╗`, with close at left and zoom at right.
- **Lock:** black screen, `C:\>` style prompt, `Password:`.

#### 5.9 Motion and ambience

- No motion.
- Optional boot lines on login: a fake memory test. Default off.
- CRT: off by default. A faint scanline knob.
- Visualizer: `bars` using `▁▂▃▄▅▆▇█`.
- Optional PC-speaker beep for notifications: an original square-wave tone. Default off.

#### 5.10 Native layer

| Token | Value |
|---|---|
| `border.width` | 4 px, `double`: 1 px line, 2 px gap, 1 px line |
| `border.active` | `#FFFFFF` |
| `border.inactive` | `#AAAAAA` |
| `border.style` | `double` |
| `radius` | 0 |
| `gap.in` / `gap.out` | 0 / 0 |
| `shadow` | hard 16 px offset right and down |
| `blur` | none |
| `titlebar` | 16 px (one cell), bg `#0000AA`, text `#FFFFFF`, centred |
| `buttons.layout` | left: close `[■]`. Right: zoom `[↑]` |
| `buttons.art` | 1-bit glyph bitmaps |
| `anim` | none |
| `win.default` | tiled on Hyprland, floating dialogs |
| `win.placement` | `center` for dialogs |
| `focus.dim` | 0 |

**Exceptions:**

- **Hyprland:** three stacked borders with `borders-plus-plus`: 1 px white, 2 px `#0000AA` (the gap), 1 px white. Shadows are blurred, so **disable the window shadow**. `hyprbars` can set `bar_text_font` (Px437) and `bar_text_align = center` for the title. Fidelity: ~.
- **Wayfire (stock):** one border colour only, so use `border_size` 2 in white and `title_height` 16 with `active_color` `#0000AA` `[verify]`. Stock buttons stay. Disable the shadow plugin (its shadows are blurred). Fidelity: ~.
- **Wayfire + `revish-deco`:** the three-layer double border, centred title, and exact `[■]` and `[↑]` glyph buttons. Hard 16 px offset shadow drawn by the plugin. Fidelity: ✓.

#### 5.11 Toolkit and system

- **Scheme:** Window `#AAAAAA`, WindowText `#000000`, Base `#0000AA`, Text `#AAAAAA`, Highlight `#00AAAA`, HighlightedText `#000000`, Button `#AAAAAA`, ButtonText `#000000`.
- **GTK:** `border: 3px double #FFFFFF` on windows `[verify]`. No radius. Bitmap font.
- **Qt:** Kvantum or Fusion with the scheme.
- **Icons:** mostly none. A small 1-bit 16 × 16 set for the essentials.
- **Cursor:** an 8 × 16 inverted block (a reverse-video cell).
- **Terminal:** the exact VGA 16 palette, Px437 8×16.
- **fish prompt:** optional `C:\HOME>` style, off by default.
- **fastfetch:** polish. Double-line frame.
- **Login (Ly):** blue screen with a double-line box.

#### 5.12 Settings knobs

*These knobs exist in Settings at all times, for every preset. This preset only sets their defaults (0.15).*

- `cell.size` (`auto`, `8x16`, `16x32`)
- `colors.variant` (`VGA`, `CGA`, `EGA`)
- `shadow.cells`
- `borders.double`
- `fkeybar.show`
- `hotkey.highlight`
- `speaker.beep`
- `boot.memtest`

#### 5.13 Acceptance

- [ ] A screenshot histogram of the shell shows at most 16 distinct colours (shadow cells use two of them).
- [ ] Every size is a whole number of cells.
- [ ] F-key strip labels match running apps, and F-keys focus them.
- [ ] Every popup has shadow cells.
- [ ] Admin shows the F1–F8 legend.
- [ ] Hyprland shows the three-layer double border. Wayfire shows it with `revish-deco`, and the stock single border without it.
- [ ] Bitmap font renders without anti-aliasing at 1× and 2×.

#### 5.14 Pitfalls

- A bitmap font at fractional scale turns to mush. Offer only 1× and 2×.
- Photo wallpapers break the look. Default to solid blue.
- Fallback fonts that lack box-drawing glyphs. Check Unscii covers them.
- GTK may ignore `double` borders. Test on GTK 3 and 4.
- Apps with their own fonts cannot be matched. Only the chrome matches.

---

# Part 2 — Glass and modern presets

---

## Preset 6 — AERO

**Id:** `aero` · **Public name (suggested):** FRUTIGER or GLASS 7 · **Work type:** **REWORK** (spec §9.3), with a phase plan at the end

#### 6.1 Identity

- **Intent:** Faithful Frutiger Aero as seen in Windows 7: real glass, a glossy taskbar with large icons, a round start orb, and an optimistic aqua-and-sky look.
- **Must read as:** glossy · translucent · aqua.
- **Why it was blocked:** no real blur (spec §3). That is solved. See 0.5.

#### 6.2 Reference

Windows 7 "Aero Glass" and the wider Frutiger Aero style (about 2004–2013).

- **Glass:** window frames are translucent and blurred. A faint diagonal highlight (a soft reflection band) crosses the upper part. Each frame has a 1px light inner border and a 1px dark outer border. Caption text has a soft white glow.
- **Corners:** rounded, about 8 px, on the top corners of windows.
- **Taskbar ("Superbar"):** about 40 px tall, translucent glass. Large 32 px icons, no labels by default. A running app has a glass tile. Hovering an icon draws a radial glow tinted by the icon's own colour, and the glow follows the pointer.
- **Start orb:** a round glossy blue button, larger than the bar and overlapping its top edge, at the left.
- **Tray:** a chevron for hidden icons, tray icons, a two-line clock (time over date), and a narrow "show desktop" glass sliver at the far right.
- **Start menu:** two columns. Left: white list of pinned and recent programs, an "All Programs" fold, a search box at the bottom. Right: dark glass list of places, and a shut-down split button.
- **Jump lists:** right-clicking a taskbar icon opens a glass popup with recent items, tasks, pin and close.
- **Thumbnails:** hovering a taskbar icon shows live window previews above it.
- **Balloons:** notifications are small rounded balloons with a tail that points at the tray.
- **Imagery:** blue sky, green hills, water droplets, bubbles, lens flare, saturated aqua and green.

#### 6.3 Rules

**Do:**

- Use **real blur** through `BackgroundEffect.blurRegion` on every glass surface (0.5).
- Build every glass surface from the same layers, in this order, bottom to top:
  1. compositor blur
  2. tint (`glassTint` at 0.55 alpha)
  3. vertical gradient (lighter at the top)
  4. diagonal highlight band
  5. 1px white inner border at 50 % alpha
  6. 1px dark outer border
- Tint hover glow from the icon's dominant colour.
- Add a text shadow on glass so text stays readable over any wallpaper.

**Don't:**

- No flat alpha pretending to be glass.
- No sharp corners on shell surfaces. No ASCII, bracket or CRT elements.
- No Microsoft artwork. The orb emblem, icons, wallpapers and sounds must be original.

#### 6.4 Axes

| Axis | Value | Note |
|---|---|---|
| `surfaceStyle` | `glass` | with the layered recipe above |
| `barStyle` | `taskbar` | bottom, about 40 px |
| `dockStyle` | `none` | the taskbar is the dock |
| `launcherStyle` | `win7` | two-column start menu |
| `notificationStyle` | `toast` | target: `balloon` variant `[new]` |
| `controlStyle` | `classic` | a flyout list |
| `motionStyle` | `fluid` | ease-out, 150–250 ms |
| `meterStyle` | `blocks` | target: `smooth` `[new]` green progress bar |
| `iconStyle` | `native` | glossy original icons |
| `desktopLayout` | `panel` | one integrated task panel |
| `barPosition` | `bottom` | |

#### 6.5 Palette

| Role | Hex | Use |
|---|---|---|
| `bg` | `#123B6D` | Desktop fallback under the wallpaper |
| `panel` | `#1F4E8C` | Taskbar base. Used at 0.60 alpha over blur |
| `surface` | `#FFFFFF` | Window body, start menu left column |
| `surfaceAlt` | `#EAF1FA` | Navigation pane, alternate rows |
| `border` | `#5E7FA6` | Outer frame line |
| `fg` | `#1E1E1E` | Text on `surface` |
| `fgDim` | `#5B6675` | Secondary text |
| `fgOnPanel` | `#FFFFFF` | Text on the taskbar and glass |
| `accent` | `#1769C9` | Links, focus |
| `accent2` | `#2EC46B` | Progress bar green |
| `select` | `#CDE8FF` | List selection, with a `#7DA2CE` border |
| `selectFg` | `#000000` | |
| `ok` | `#2EB82E` | |
| `warn` | `#F5B800` | |
| `danger` | `#D14A3C` | |
| `glassTint` | `#4F8FD6` | Window frame tint, 0.55 alpha |
| `glow` | `#7FC4FF` | Default hover glow |
| `highlight` | `#FFFFFF` | Highlight band and inner border, 0.35–0.55 alpha |
| `orbBlue` | `#1E73D8` | Orb body |
| `orbLight` | `#6FB8FF` | Orb top gloss |
| `closeRed` | `#C9473E` | Close button, hover `#E04A3F` |
| `aqua` | `#3CCFCF` | Imagery, fastfetch |
| `grass` | `#6FBF3B` | Imagery, fastfetch |

**Frame colour variants** (like the original colour options): Sky (default), Twilight, Sea, Leaf, Lime, Pumpkin, Blush, Violet, Slate, Frost. Each changes `glassTint` and `glow` only.

#### 6.6 Type

| Role | Primary | Fallback | Size |
|---|---|---|---|
| UI | Selawik (OFL) `[verify]` | Open Sans, Noto Sans | 9 pt equivalent: 12 px at 96 dpi |
| Display | Selawik Light | Open Sans Light | 20 px for headings, 36 px for lock clock |
| Terminal | Inconsolata | DejaVu Sans Mono | 12 px |

#### 6.7 Geometry and surfaces

| Property | Value |
|---|---|
| Radius | 8 px (windows, menus), 3 px (buttons, list items), full round (orb) |
| Border | 1 px outer dark + 1 px inner light |
| Shadow | soft, 20 px, offset 0 / 4 px, black at 0.35 alpha. Active window stronger |
| Gap | 0 |
| Pad | 6–8 px |
| Opacity | glass 0.55 tint over blur, body surfaces opaque |
| Blur | compositor strength: see 6.10 |
| Taskbar height | 40 px at 1×, scaled |
| Taskbar icon | 32 px |

#### 6.8 Shell components

- **Taskbar (bottom, full width):** glass recipe, tint `panel`.
  - Orb at left, 54 px, overlapping the bar's top edge by 7 px.
  - Icons: 32 px, centred in 48 px tiles, **no labels by default**.
  - Running app: a glass tile with 1px light border. Focused app: a brighter tile.
  - Hover: a radial glow behind the icon, tinted from the icon's dominant colour, following the pointer horizontally.
  - Click press: the tile darkens by about 10 %.
  - Tray: chevron, icons, then the existing modules (net, vol, bat, …) as small glyphs, then a two-line clock.
  - Far right: a 12 px "show desktop" sliver. Hover shows an outline of the desktop. Click minimises all.
- **Start menu (`win7`):** glass frame with an opaque body.
  - Left column: pinned and recent apps, 32 px icons, "All Programs" fold with an arrow, a search box at the bottom with a magnifier. Typing searches (ranked by `Usage`). Prefixes `>` `;` `:` still work in the box.
  - Right column: dark glass list of places and panels (`:tapedeck`, `:dragnet`, …), white text.
  - Bottom right: "Shut down" split button with an arrow menu (sleep, restart, lock, log out).
- **Jump lists:** right-click a taskbar icon: a glass popup with Recent, Tasks, Pin, Close window. Recent comes from `Usage`.
- **Thumbnails:** hover shows live previews above the icon. This needs window capture `[verify]`. If it is not available, show the window title only.
- **Notifications:** balloons: a rounded box, white-to-`#F0F5FA` gradient, 1px `#8FA6C4` border, small tail pointing at the tray icon area. Close "x" at top right.
- **CONTROL:** a flyout from the tray. White list rows with 24 px icons, a glass footer.
- **Volume and calendar popups:** a vertical slider with a glossy thumb. A calendar flyout with an analog clock on top.
- **OSD:** a glass rounded rectangle with a glossy green bar.
- **Admin and floating panels:** window-style frames with the glass title bar.
- **Lock:** blurred wallpaper, a centred user tile in a glass frame, a password box with a blue arrow button.

#### 6.9 Motion and ambience

| Event | Motion | Curve | Duration |
|---|---|---|---|
| Window open | fade in + scale 95 % → 100 % | ease-out cubic | 250 ms |
| Window close | fade out + scale 100 % → 95 % | ease-in cubic | 200 ms |
| Minimise | shrink toward the taskbar tile | ease-in | 250 ms |
| Hover glow | fade in / out | linear | 150 ms |
| Start menu | fade + 8 px rise | ease-out | 200 ms |
| Tile press | darken | linear | 80 ms |

- **Ambience:** no CRT, no grain. A faint specular sweep on the orb on hover.
- **Visualizer:** `bars` in aqua, only if enabled.
- **Sound:** none by default. Never use Microsoft sounds.

#### 6.10 Native layer

| Token | Value |
|---|---|
| `border.width` | 2 px: 1 px dark outer + 1 px light inner |
| `border.active` | outer `#3A5F8F`, inner `#FFFFFF` at 50 % |
| `border.inactive` | outer `#7D8FA6`, inner `#FFFFFF` at 30 % |
| `border.style` | `double` |
| `radius` | 8 |
| `gap.in` / `gap.out` | 0 / 0 |
| `shadow` | size 20, offset 0 / 4, colour `#00000059` |
| `blur` | strength medium: Hyprland size 8, passes 3, noise 0.02, brightness 1.05 `[verify]` |
| `titlebar` | 30 px glass. Text black with a white glow |
| `buttons.layout` | right: minimise, maximise, close |
| `buttons.art` | glossy glass buttons. Close is wide and red |
| `anim` | see 6.9 |
| `win.default` | floating |
| `win.placement` | `cascade`, 26 px offsets |
| `focus.dim` | 0 |

**Exceptions:**

- **Hyprland:** `rounding` 8, real blur, shadow, and `borders-plus-plus` for the inner light border `[verify]`. `hyprbars` gives a title bar with buttons, a tint colour and `bar_blur`, so the title bar can be real glass. It has no glowing caption text. Fidelity: ✓ for blur and shape, ~ for the caption glow.
- **Wayfire (stock):** the `blur` plugin gives **real blur** behind windows (`kawase`, `offset` and `iterations` set by the preset), and `animate` gives fade-and-zoom open and close. `rounded-corners` gives the radius and `wayfire-shadows` the shadow `[verify]`. The `decoration` title bar is a **flat** colour with stock buttons, so the glossy gradient caption and the red close button are not possible. Use a translucent light-blue flat tint. Fidelity: ~.
- **Wayfire + `revish-deco`:** vertical-gradient caption, glossy SVG buttons per state, a wider close button, and an inner light border. Fidelity: ✓.

#### 6.11 Toolkit and system

- **Scheme `ReviSH AERO`:** Window `#F0F0F0`, Base `#FFFFFF`, Text `#1E1E1E`, Highlight `#CDE8FF`, HighlightedText `#000000`, Link `#1769C9`, Button `#E6EDF6`.
- **GTK:** gradient buttons with a glossy top half, 3 px radius, 1px `#8FA6C4` borders, blue focus glow.
- **Qt:** a Kvantum theme can do gradient and gloss `[verify]`.
- **Icons:** an original glossy icon set, `revish-aero-icons`, 32 and 48 px. Never copy Microsoft icons.
- **Cursor:** original: a white arrow with a blue-grey outline and a soft shadow. Busy cursor: a spinning blue ring.
- **Terminal:** a light-on-dark profile: bg `#0B1E36`, fg `#E6F1FF`, accent `#7FC4FF`.
- **fastfetch:** new art. A glossy orb built from `▀▄█` blocks in truecolour, blue to cyan to green. Frame in rounded box glyphs `╭─╮`. Modules show in `aqua`. No Microsoft logo.
- **Wallpapers:** original Frutiger-Aero art: sky, hills, bubbles, droplets, lens flare. Briefs, not stock images.
- **Login:** Ly is text-only and cannot show glass. A faithful login needs a graphical greeter (greetd + quickshell) `[new, optional]`.

#### 6.12 Settings knobs

*These knobs exist in Settings at all times, for every preset. This preset only sets their defaults (0.15).*

- `glass.gloss` (0–1)
- `glass.tint`, `glass.tintAlpha`
- `glass.highlightBand` (on/off)
- `frame.variant` (Sky, Twilight, …)
- `glow.tint` (`auto-from-icon` or a fixed colour)
- `orb.style` (`orb`, `none`)
- `taskbar.iconSize` (24, 32, 40)
- `taskbar.labels` (`never`, `combine`, `always`)
- `jumplist.on`, `peek.on`, `balloon.on`
- `blur.fallback` (`protocol`, `underlay`, `none`)

#### 6.13 Acceptance

- [ ] On Hyprland, the taskbar and start menu show real blur of the wallpaper behind them.
- [ ] Moving a bright window behind the taskbar visibly changes the blur.
- [ ] Hovering a coloured icon produces a glow of that colour.
- [ ] The orb overlaps the taskbar edge and has a gloss.
- [ ] Right-click on a taskbar icon opens a jump list.
- [ ] Screenshots of taskbar, start menu, balloon, CONTROL and a window frame read as one family.
- [ ] No flat-alpha "fake glass" surface remains.
- [ ] With `blur.fallback = underlay`, glass still looks acceptable when neither the protocol nor a compositor rule gives blur (test by disabling the Wayfire `blur` plugin).

#### 6.14 Pitfalls

- Blur strength is set by the compositor, not the shell. Document the value and let the installer or user set it.
- Tint too low: text on glass becomes unreadable over bright wallpapers. Keep alpha at 0.55 or higher and keep the text shadow.
- The wallpaper-sampled underlay must update when the wallpaper or window behind it changes, or it looks wrong.
- Copying real Windows icons, sounds or wallpapers. Do not.
- Gloss on every control: apply it to the taskbar, orb, buttons and title bars only.

#### 6.15 Phase plan (rework)

Each phase ends with screenshots reviewed by Re-V0 before the next starts.

| Phase | Goal | Output |
|---|---|---|
| **0** | Prove blur | The isolated probe verifies real shell blur on Hyprland 0.56.2. Wayfire 0.11.0 lacks the protocol and the tested layer-shell matcher did not blur it. Implement and review a Wayfire fallback or other proven method before closing this phase |
| **1** | Primitives | `GlassSurface` (the six-layer recipe), `GlossButton`, `Orb`, `GlowIcon` (dominant-colour glow), `Balloon`. One test page that shows them all |
| **2** | Taskbar | Bar with orb, 32 px icons, running tiles, hover glow, tray, two-line clock, show-desktop sliver. Scales per §9.1 |
| **3** | Start menu | The two-column menu, search box, shut-down split button, All Programs fold |
| **4** | Popups and notices | Jump lists, balloons, volume and calendar flyouts, CONTROL flyout, OSD. One placement helper (§9.1) |
| **5** | Native layer | Hyprland tokens (with `hyprbars` and `bar_blur` for glass title bars), Wayfire tokens (stock first, then `revish-deco` if approved). Cursor |
| **6** | Toolkit | GTK CSS, Kvantum theme, icon set, colour scheme, terminal profile |
| **7** | Imagery and system | Wallpaper briefs, fastfetch art, lock screen, optional greeter |
| **8** | TUNER and polish | All knobs registered. Frame colour variants. Regression screenshots |

---

## Preset 7 — PORCELAIN

**Id:** `porcelain` · **Public name:** PORCELAIN · **Work type:** polish + new native layer

#### 7.1 Identity

- **Intent:** The look of a recent macOS release ("Tahoe", Liquid Glass): a translucent menu bar, a floating rounded dock, large rounded windows and a tile-based Control Center.
- **Must read as:** clean · rounded · luminous.

#### 7.2 Reference

macOS 26 "Tahoe" and its Liquid Glass material `[verify details against current screenshots]`.

- **Material:** translucent glass that blurs, picks up the colour behind it, and shows a soft specular highlight along edges.
- **Shapes:** large, concentric corner radii. Capsule buttons and pills.
- **Menu bar:** nearly transparent, with a small app menu at the left and status items at the right.
- **Dock:** a floating rounded glass capsule, with magnification on hover.
- **Windows:** traffic-light buttons at the top left. Large radius. Large soft shadows.
- **Launcher:** the Spotlight-style search window. In Tahoe it also holds the app list, so there is no separate full-screen grid.
- **Control Center:** a grid of rounded glass tiles (connectivity, focus, display, sound, now playing).
- **Colour:** system blue accent, plus red, orange, yellow, green, teal, indigo, purple, pink.

#### 7.3 Rules

**Do:**

- Use real blur on every glass surface (0.5), with a high-saturation, low-tint look.
- Keep radii large and concentric: an inner radius equals the outer radius minus the padding.
- Use capsule shapes for buttons and pills.
- Support light and dark appearance.

**Don't:**

- No bevels, hard borders or sharp corners.
- No monospace in the chrome.
- No Apple logo, icons, wallpapers or SF fonts. Draw original ones in the same style.

#### 7.4 Axes

| Axis | Value | Note |
|---|---|---|
| `surfaceStyle` | `glass` | light, high blur, thin highlight |
| `barStyle` | `plasma` | target: `menubar` `[new]` (app menu left, status right, no task buttons) |
| `dockStyle` | `floating` | rounded capsule, magnification |
| `launcherStyle` | `palette` | Spotlight-like, with an Apps view |
| `notificationStyle` | `toast` | rounded glass banners, top right |
| `controlStyle` | `dashboard` | Control Center tiles |
| `motionStyle` | `fluid` | spring feel |
| `meterStyle` | `blocks` | target: `smooth` `[new]`, a pill bar |
| `iconStyle` | `native` | rounded-square icons |
| `desktopLayout` | `panel+dock` | |
| `barPosition` | `top` | |

#### 7.5 Palette (light appearance, default)

| Role | Hex | Use |
|---|---|---|
| `bg` | `#EDEFF4` | Desktop fallback |
| `panel` | `#FFFFFF` | Menu bar and dock glass, at 0.55 alpha |
| `surface` | `#FFFFFF` | Window body |
| `surfaceAlt` | `#F2F2F7` | Sidebar, inset, hover |
| `border` | `#D1D1D6` | Hairlines |
| `fg` | `#1D1D1F` | Primary text |
| `fgDim` | `#6E6E73` | Secondary text |
| `accent` | `#007AFF` | System blue |
| `accent2` | `#5856D6` | Indigo |
| `select` | `#CCE4FF` | Selection |
| `selectFg` | `#0A2A52` | Text on selection |
| `ok` | `#34C759` | |
| `warn` | `#FF9500` | |
| `danger` | `#FF3B30` | |
| `trafficRed` | `#FF5F57` | |
| `trafficYellow` | `#FEBC2E` | |
| `trafficGreen` | `#28C840` | |
| `highlight` | `#FFFFFF` | Edge highlight at 0.6 alpha |

**Dark appearance overrides:** `bg` `#1C1C1E`, `panel` `#2C2C2E` at 0.55, `surface` `#2C2C2E`, `surfaceAlt` `#3A3A3C`, `border` `#48484A`, `fg` `#F5F5F7`, `fgDim` `#A1A1A6`, `accent` `#0A84FF`, `select` `#1F4F8F`, `selectFg` `#FFFFFF`, `ok` `#30D158`, `warn` `#FF9F0A`, `danger` `#FF453A`.

#### 7.6 Type

| Role | Primary | Fallback | Size |
|---|---|---|---|
| UI | Inter | Noto Sans | 13 px, semibold for titles |
| Display | Inter Display | Inter | 20–34 px, light weight for clock |
| Terminal | JetBrains Mono | DejaVu Sans Mono | 13 px |

Do not ship SF Pro. Inter is the open stand-in.

#### 7.7 Geometry and surfaces

| Property | Value |
|---|---|
| Radius | 22 px windows, 16 px cards, 12 px buttons, capsule for pills and dock |
| Corner power | squircle (power 4 where supported) |
| Border | 1 px, white at 0.18 alpha (light edge) |
| Shadow | 40 px blur, offset 0 / 12 px, black at 0.25 alpha |
| Gap | 8 px tiles, 12 px outer |
| Pad | 12–16 px |
| Opacity | glass 0.55 |
| Blur | strong: Hyprland size 18, passes 3, vibrancy 0.3 `[verify]` |

#### 7.8 Shell components

- **Menu bar (top):** transparent glass, 28 px. Left: a launcher glyph, the focused app's name in semibold. Right: status items (net, bt, vol, bat, clip, …), the clock `Thu 1 Oct 11:55`, and a CONTROL button.
- **Dock:** floating capsule, 56 px tiles with 12 px gaps. Hover magnifies neighbouring icons by up to 1.6× with a spring. A running app has a 4 px dot below it. A bouncing icon marks a launch.
- **Launcher:** a centred rounded search window, 680 px wide, with a large search field. Results as rows with 32 px icons and a right-aligned type label. An "Apps" tab shows a grid. Prefixes work.
- **Notifications:** rounded glass banners, 360 px wide, with an app icon, title, body and action buttons as capsules. They slide in from the right edge.
- **CONTROL (`dashboard`):** a Control Center panel: a grid of glass tiles. Large tile: connectivity. Medium tiles: focus, night, awake. Sliders: display and sound as long pills with a knob. A now-playing tile.
- **OSD:** a centred 200 px rounded glass square with an icon and a pill bar.
- **Admin and floating panels:** large-radius windows with traffic lights. A sidebar column in `surfaceAlt`.
- **Lock:** a blurred wallpaper, a large thin clock, a round avatar, a pill password field.

#### 7.9 Motion and ambience

- Spring-like curves, no hard stops. Open: scale 96 % → 100 % + fade, 350 ms, `cubic-bezier(0.22, 1, 0.36, 1)`.
- Dock magnification: spring, 250 ms.
- Menus: 120 ms fade.
- No CRT, no grain. The wallpaper carries the colour.
- Visualizer: `mirror` bars with rounded caps, pastel.

#### 7.10 Native layer

| Token | Value |
|---|---|
| `border.width` | 1 |
| `border.active` | `#FFFFFF2E` |
| `border.inactive` | `#FFFFFF14` |
| `border.style` | `single` |
| `radius` | 22 |
| `radius.power` | 4 |
| `gap.in` / `gap.out` | 8 / 12 |
| `shadow` | size 40, offset 0 / 12, `#00000040` |
| `blur` | size 18, passes 3, vibrancy 0.3 |
| `titlebar` | 32 px, transparent over the window colour |
| `buttons.layout` | **left**: close, minimise, maximise |
| `buttons.art` | 12 px circles in traffic-light colours, symbol on hover |
| `anim` | spring-like bezier, 350 ms |
| `win.default` | floating |
| `win.placement` | `center` |
| `focus.dim` | 0 |

**Exceptions:**

- **Hyprland:** the best fit. `hyprbars` supports left-aligned circular buttons with a colour, size and command each `[verify]`. `rounding_power` gives the squircle. Fidelity: ✓.
- **Wayfire (stock):** `blur` plugin gives the translucent frame. `rounded-corners` rounds all corners `[verify]`. The traffic-light buttons are the stock minimise, maximise and close with `button_order` set to put them on the left, and they are **not** coloured circles. Fidelity: ~.
- **Wayfire + `revish-deco`:** coloured circle buttons at the left, with glyphs on hover. Fidelity: ✓.

#### 7.11 Toolkit and system

- **Scheme `ReviSH PORCELAIN` (light):** Window `#F2F2F7`, Base `#FFFFFF`, Text `#1D1D1F`, Highlight `#007AFF`, HighlightedText `#FFFFFF`, Link `#007AFF`. A dark variant follows the overrides above.
- **GTK:** libadwaita-like with radii 10 (buttons), 14 (cards), 8 (inputs).
- **Qt:** Kvantum theme `[verify]`.
- **Icons:** an original rounded-square icon set (squircle, soft gradient, subtle gloss). Fallback: Papirus, recoloured (GPL).
- **Cursor:** original black arrow with a white outline.
- **Terminal:** a dark profile: bg `#1E1E1E`, fg `#E5E5E5`, accent `#0A84FF`. A light profile for the light appearance.
- **fastfetch:** new art. A simple teacup or porcelain-plate line drawing in truecolour. No Apple logo. Rounded frame.
- **Login:** a graphical greeter is needed for fidelity `[new, optional]`.

#### 7.12 Settings knobs

*These knobs exist in Settings at all times, for every preset. This preset only sets their defaults (0.15).*

- `appearance` (`auto`, `light`, `dark`)
- `glass.blur`, `glass.saturation`, `glass.edgeHighlight`
- `dock.magnification`, `dock.size`, `dock.bounce`
- `menubar.transparent`
- `corner.power`
- `accent.hue` (system colour picker)

#### 7.13 Acceptance

- [ ] Menu bar, dock, launcher, CONTROL and notifications show real blur on Hyprland.
- [ ] Radii are concentric: no inner shape pokes out of an outer one.
- [ ] Traffic lights are at the top left on Hyprland and on Wayfire (`button_order`; circles need `revish-deco`).
- [ ] Light and dark appearance both pass contrast checks.
- [ ] Dock magnification runs at a steady frame rate.

#### 7.14 Pitfalls

- Concentric radii are easy to get wrong. Derive inner radius from outer radius minus padding in one helper.
- Low-contrast text on bright wallpapers. Keep the tint and the secondary-text colour readable.
- Stock Wayfire has no rounding. If `rounded-corners` is missing, windows are square. Say so in the preset notes.
- Copying Apple icons or wallpapers.

---

## Preset 8 — AURORA GLASS

**Id:** `aurora-glass` · **Public name:** AURORA GLASS · **Work type:** polish + new native layer

#### 8.1 Identity

- **Intent:** Deep indigo glass over a night sky, with slow aurora colours and very smooth motion.
- **Must read as:** indigo · luminous · flowing.

#### 8.2 Reference

- The aurora: green and violet ribbons over a dark blue night.
- Frosted glass panels floating over a gradient wallpaper.
- Spring-based motion as used in modern mobile and desktop systems.

#### 8.3 Rules

**Do:**

- Use real blur on every glass surface (0.5).
- Keep the base dark indigo. Use aurora colours (green, violet) only as accents, glows and the border gradient.
- Use soft glows instead of hard outlines.
- Make motion continuous: springs and long ease-outs.

**Don't:**

- No hard 1-bit borders, no square corners, no ASCII, no CRT.
- No more than two aurora colours visible in one small area.

#### 8.4 Axes

| Axis | Value | Note |
|---|---|---|
| `surfaceStyle` | `glass` | |
| `barStyle` | `plasma` | floating, inset 8 px from the edge |
| `dockStyle` | `floating` | |
| `launcherStyle` | `plasma` | start-menu-like, glass (rename: Appendix A) |
| `notificationStyle` | `toast` | |
| `controlStyle` | `dashboard` | |
| `motionStyle` | `fluid` | |
| `meterStyle` | `blocks` | target: `smooth` `[new]` |
| `iconStyle` | `theme` | |
| `desktopLayout` | `panel+dock` | |
| `barPosition` | `top` | |

#### 8.5 Palette

| Role | Hex | Use |
|---|---|---|
| `bg` | `#0B1030` | Desktop fallback |
| `panel` | `#141A4A` | Bar and dock glass, at 0.55 alpha |
| `surface` | `#1B2260` | Window and card body, at 0.50–0.90 alpha |
| `surfaceAlt` | `#262F7A` | Hover, inset |
| `border` | `#3C4796` | Hairlines |
| `fg` | `#EAF0FF` | Body text |
| `fgDim` | `#9AA8E0` | Secondary text |
| `accent` | `#7C9CFF` | Main highlight |
| `accent2` | `#5CFFC3` | Aurora green |
| `accent3` | `#B57CFF` | Aurora violet |
| `select` | `#4A5BE8` | Selection |
| `selectFg` | `#FFFFFF` | |
| `ok` | `#4ADE80` | |
| `warn` | `#FBBF24` | |
| `danger` | `#F87171` | |

#### 8.6 Type

| Role | Primary | Fallback | Size |
|---|---|---|---|
| UI | Manrope | Inter, Noto Sans | 13 px |
| Display | Manrope ExtraLight | Inter Light | 28–40 px |
| Terminal | JetBrains Mono | DejaVu Sans Mono | 13 px |

#### 8.7 Geometry and surfaces

| Property | Value |
|---|---|
| Radius | 16 px windows and panels, 10 px controls |
| Border | 1 px, aurora gradient where supported, otherwise `#7C9CFF` at 0.35 alpha |
| Shadow | 30 px blur, a soft indigo glow `#4A5BE866` plus a dark base |
| Gap | 6 px tiles, 12 px outer |
| Pad | 12 px |
| Opacity | 0.55 glass, 0.90 for dense content |
| Blur | size 10, passes 4, vibrancy 0.4 `[verify]` |
| Grain | 2 % noise on glass |

#### 8.8 Shell components

- **Bar:** a floating glass pill, 40 px, inset 8 px. Workspaces as small dots that stretch when active. Modules as small glyphs and values. Clock centred.
- **Dock:** floating glass capsule. The running indicator is a short aurora-gradient line under the icon.
- **Launcher (`plasma`):** a glass panel with a search field on top, a pinned grid, then a recent list. Categories as tabs.
- **Notifications:** glass cards with a thin aurora-gradient left edge. Slide and fade in.
- **CONTROL (`dashboard`):** glass tiles with soft glows when on. Sliders have a gradient fill and a round knob.
- **OSD:** a glass pill with a gradient bar.
- **Admin and floating panels:** large-radius glass windows with a gradient hairline.
- **Lock:** a blurred, slowly shifting aurora wallpaper and a large light-weight clock.

#### 8.9 Motion and ambience

- Windows: open scale 94 % → 100 % + fade, 450 ms, `cubic-bezier(0.22, 1, 0.36, 1)`.
- Workspace switch: slide, 500 ms.
- Fades: 300 ms.
- Hover glows: 200 ms.
- **Aurora ribbons** `[new]`: a slow animated gradient overlay (period 60 s) on the desktop layer, sampled from the wallpaper. Default on, reduced-motion off.
- 2 % grain. Visualizer: `wave`, in the aurora gradient.

#### 8.10 Native layer

| Token | Value |
|---|---|
| `border.width` | 1 |
| `border.active` | gradient `#7C9CFF` → `#5CFFC3`, 45° (Hyprland). Others: `#7C9CFF` |
| `border.inactive` | `#3C4796` |
| `border.style` | `single` |
| `radius` | 16 |
| `radius.power` | 3 |
| `gap.in` / `gap.out` | 6 / 12 |
| `shadow` | size 30, colour `#4A5BE866` |
| `blur` | size 10, passes 4, vibrancy 0.4 |
| `titlebar` | 30 px, glass tint `#141A4A` |
| `buttons.layout` | right: minimise, maximise, close |
| `buttons.art` | round 14 px, soft glow on hover |
| `anim` | easeOutQuint, 450 ms |
| `win.default` | floating |
| `win.placement` | `center` |
| `focus.dim` | 0.05 |

**Exceptions:**

- **Hyprland:** the gradient border and the glow shadow work natively. Fidelity: ✓.
- **Wayfire (stock):** real blur with `blur`, fluid fade and zoom with `animate`, and `vswitch` for place changes. Coloured shadow needs `wayfire-shadows` `[verify]`. The frame is a single colour, so the gradient border is not possible. Fidelity: ~.
- **Wayfire + `revish-deco`:** gradient border. Fidelity: ✓.

#### 8.11 Toolkit and system

- **Scheme `ReviSH AURORA GLASS`:** Window `#1B2260`, Base `#141A4A`, Text `#EAF0FF`, Highlight `#4A5BE8`, HighlightedText `#FFFFFF`, Link `#7C9CFF`.
- **GTK:** dark, radius 10, soft inner glow on focus.
- **Qt:** Kvantum dark with the scheme.
- **Icons:** a flat colourful set (Papirus-Dark recoloured toward indigo).
- **Cursor:** white arrow with a soft indigo outline.
- **Terminal:** bg `#0B1030`, fg `#EAF0FF`, accent `#5CFFC3`.
- **fastfetch:** polish. A gradient aurora band in the art.
- **Login:** a graphical greeter for fidelity `[new, optional]`. With Ly: indigo background colours only.

#### 8.12 Settings knobs

*These knobs exist in Settings at all times, for every preset. This preset only sets their defaults (0.15).*

- `aurora.ribbons`, `aurora.speed`, `aurora.hueShift`
- `glass.tintAlpha`, `glow.strength`
- `spring.stiffness`, `spring.damping`
- `border.gradient` (on/off)

#### 8.13 Acceptance

- [ ] Real blur on bar, dock, launcher, CONTROL and notifications (Hyprland).
- [ ] Border gradient visible on Hyprland. Single colour on the others.
- [ ] Motion has no abrupt stops in a screen recording.
- [ ] Reduced-motion turns ribbons and springs off.
- [ ] Text contrast passes on the lightest part of the aurora wallpaper.

#### 8.14 Pitfalls

- Too much glow turns the screen into noise. Keep one glow source per region.
- Animated overlays cost GPU. Keep the ribbons cheap and pause them while a full-screen app runs.
- Low-alpha glass over bright windows loses text contrast. Use 0.90 alpha for dense content.

---

## Preset 9 — NEON NOIR

**Id:** `neon-noir` · **Public name:** NEON NOIR · **Work type:** polish + new native layer

#### 9.1 Identity

- **Intent:** A rainy cyberpunk city at night. Dark violet glass, hot magenta and cyan edges, glowing text.
- **Must read as:** violet · neon · night.

#### 9.2 Reference

- Neon signs reflected in wet streets.
- Cyberpunk fiction and synthwave visuals.
- Dark glass with glowing outlines. Subtle scanlines and chromatic edges.

#### 9.3 Rules

**Do:**

- Use real blur (0.5), darkened (brightness below 1).
- Draw edges with 1 px neon lines and a coloured glow.
- Use only two neon hues at a time: magenta and cyan by default.
- Make text glow only on titles and active items. Body text stays clean.

**Don't:**

- No light surfaces. No pastel. No rounded "friendly" shapes: keep radii small.
- No glow on every element. Glow means "active".

#### 9.4 Axes

| Axis | Value | Note |
|---|---|---|
| `surfaceStyle` | `glass` | dark, neon-edged |
| `barStyle` | `hud` | floating, neon outline |
| `dockStyle` | `floating` | |
| `launcherStyle` | `palette` | |
| `notificationStyle` | `toast` | neon outline |
| `controlStyle` | `dashboard` | |
| `motionStyle` | `snappy` | sharp, with glow pulses |
| `meterStyle` | `blocks` | thin glowing bars |
| `iconStyle` | `theme` | |
| `desktopLayout` | `panel+dock` | |
| `barPosition` | `top` | |

#### 9.5 Palette

| Role | Hex | Use |
|---|---|---|
| `bg` | `#0B0614` | Desktop fallback |
| `panel` | `#14092A` | Bar, dock glass at 0.60 alpha |
| `surface` | `#1A0D33` | Window body, 0.60–0.92 alpha |
| `surfaceAlt` | `#261245` | Hover, inset |
| `border` | `#5B2A9A` | Resting edges |
| `fg` | `#EDE7FF` | Body text |
| `fgDim` | `#9B8CC9` | Secondary text |
| `accent` | `#FF2BD6` | Neon magenta |
| `accent2` | `#00F0FF` | Neon cyan |
| `select` | `#8A2BE2` | Selection |
| `selectFg` | `#FFFFFF` | |
| `ok` | `#3DFFA2` | |
| `warn` | `#FFD400` | |
| `danger` | `#FF3860` | |

#### 9.6 Type

| Role | Primary | Fallback | Size |
|---|---|---|---|
| UI | Rajdhani | Exo 2, Noto Sans | 14 px, medium weight |
| Display | Orbitron | Exo 2 | 18–32 px, uppercase, wide tracking |
| Terminal | Fira Code | JetBrains Mono | 13 px |

All four fonts are OFL.

#### 9.7 Geometry and surfaces

| Property | Value |
|---|---|
| Radius | 4 px windows and panels, 2 px controls |
| Border | 1 px neon gradient, magenta → cyan |
| Shadow | 18 px coloured glow, `#FF2BD6` at 0.40 alpha, no dark base |
| Gap | 6 px tiles, 10 px outer |
| Pad | 10 px |
| Opacity | 0.60 glass |
| Blur | size 12, passes 3, brightness 0.8, vibrancy 0.5 `[verify]` |
| Scanlines | 5 % |

#### 9.8 Shell components

- **Bar:** a floating dark-glass strip with a 1px neon outline. Active workspace: a lit cyan underline with glow. Modules in `fgDim`, values in `fg`. Clock in the display font with a faint magenta glow.
- **Dock:** floating dark glass. The running indicator is a short neon line. Hover raises a coloured glow behind the icon.
- **Launcher:** a centred dark panel with a neon top edge. The search text glows. The selected row has a left neon bar and a violet fill.
- **Notifications:** dark cards with a neon outline. A chromatic-aberration flicker for 120 ms on arrival (knob). Urgent ones glow red.
- **CONTROL:** dark tiles. On = neon outline plus fill glow. Sliders are thin lines with a bright knob.
- **OSD:** a thin neon bar with a glowing value.
- **Admin and floating panels:** neon-outlined windows, title in the display font.
- **Lock:** a dark blurred cityscape-style gradient, a glowing clock, a neon password underline.

#### 9.9 Motion and ambience

- Windows: open 120 ms, slide 12 px + fade, `cubic-bezier(0.2, 0.9, 0.2, 1)`.
- Glow pulse on focus: 200 ms.
- Notification glitch: a 120 ms horizontal offset on the red and cyan channels (knob).
- Scanlines 5 %, grain 2 %.
- Visualizer: **`wave`**, a glowing magenta-to-cyan line on the desktop layer.

#### 9.10 Native layer

| Token | Value |
|---|---|
| `border.width` | 1 |
| `border.active` | gradient `#FF2BD6` → `#00F0FF`, 45° (Hyprland). Others: `#FF2BD6` |
| `border.inactive` | `#5B2A9A` |
| `border.style` | `single` |
| `radius` | 4 |
| `gap.in` / `gap.out` | 6 / 10 |
| `shadow` | size 18, colour `#FF2BD666` |
| `blur` | size 12, passes 3, brightness 0.8, vibrancy 0.5 |
| `titlebar` | 26 px, bg `#14092A`, text `#EDE7FF`, active text `#00F0FF` |
| `buttons.layout` | right: minimise, maximise, close |
| `buttons.art` | small neon glyphs, 10 px |
| `anim` | 120 ms, sharp |
| `win.default` | floating on Wayfire, tiled on Hyprland |
| `win.placement` | `smart` |
| `focus.dim` | 0.10 |

**Exceptions:**

- **Hyprland:** gradient border and coloured glow shadow are native. Fidelity: ✓.
- **Wayfire (stock):** the violet glow needs `wayfire-shadows` with a coloured shadow `[verify]`. Real blur through `blur`. Single-colour violet frame. Fidelity: ~.
- **Wayfire + `revish-deco`:** gradient border. Fidelity: ✓.

#### 9.11 Toolkit and system

- **Scheme `ReviSH NEON NOIR`:** Window `#1A0D33`, Base `#14092A`, Text `#EDE7FF`, Highlight `#8A2BE2`, HighlightedText `#FFFFFF`, Link `#00F0FF`.
- **GTK / Qt:** dark, 3 px radius, 1px violet borders, cyan focus ring.
- **Icons:** a monochrome-with-accent set: `mono` strokes in `fg`, hover in magenta or cyan.
- **Cursor:** a white arrow with a cyan outline.
- **Terminal:** bg `#0B0614`, fg `#EDE7FF`, ANSI magenta and cyan set to the neon values.
- **fastfetch:** polish. Neon gradient art.
- **Login:** dark violet. Ly colours only.

#### 9.12 Settings knobs

*These knobs exist in Settings at all times, for every preset. This preset only sets their defaults (0.15).*

- `neon.glow`
- `neon.hue` (`magenta+cyan`, `cyan+green`, `amber+red`)
- `glitch.on`, `glitch.strength`
- `scan.strength`
- `visualizer.wave.height`

#### 9.13 Acceptance

- [ ] Real blur, darkened, on glass surfaces (Hyprland).
- [ ] A coloured glow appears only on active or focused things.
- [ ] Switching `neon.hue` recolours shell, toolkit scheme, terminal and fastfetch.
- [ ] Contrast of `fgDim` on `surface` is at least 3 : 1.
- [ ] The wave visualizer runs without dropping frames.

#### 9.14 Pitfalls

- Glow everywhere turns the screen to mush. Glow is a signal for "active".
- Large light areas break the mood. Keep all content surfaces dark.
- Glitch effects can bother some users. Respect reduced-motion.

---

## Preset 10 — GRAPHITE FLOW

**Id:** `graphite-flow` · **Public name:** GRAPHITE FLOW · **Work type:** polish + new native layer

#### 10.1 Identity

- **Intent:** A calm, solid, product-style desktop with one integrated task panel. Graphite surfaces, a teal accent, smooth short motion.
- **Must read as:** solid · calm · polished.

#### 10.2 Reference

Current mainstream desktop products: a single bottom shelf with centred app icons, a start button at one end, a system cluster at the other, and a quick-settings flyout.

- Surfaces are **opaque**, with subtle elevation, not glass.
- Active apps show a small pill indicator.
- Corners are medium and consistent.

#### 10.3 Rules

**Do:**

- Use a single integrated panel (`desktopLayout = panel`).
- Use elevation (a lighter surface and a soft shadow) to separate layers.
- Keep one accent colour.
- Keep spacing on a 4 px grid.

**Don't:**

- No glass, gradients, glow, or decorative borders.
- No monospace in the chrome.
- No more than two surface levels visible at once.

#### 10.4 Axes

| Axis | Value | Note |
|---|---|---|
| `surfaceStyle` | `flat` | |
| `barStyle` | `taskbar` | centred items `[new knob]` |
| `dockStyle` | `none` | the panel is the dock |
| `launcherStyle` | `plasma` | start-menu-like |
| `notificationStyle` | `toast` | |
| `controlStyle` | `dashboard` | quick-settings grid |
| `motionStyle` | `snappy` | |
| `meterStyle` | `blocks` | target: `smooth` `[new]` |
| `iconStyle` | `theme` | |
| `desktopLayout` | `panel` | |
| `barPosition` | `bottom` | |

#### 10.5 Palette

| Role | Hex | Use |
|---|---|---|
| `bg` | `#17181A` | Desktop fallback |
| `panel` | `#1E2023` | The panel |
| `surface` | `#25282C` | Windows, cards |
| `surfaceAlt` | `#2E3238` | Hover, raised |
| `border` | `#3A3F46` | Hairlines |
| `fg` | `#ECEFF3` | Body text |
| `fgDim` | `#9AA3AE` | Secondary text |
| `accent` | `#2DD4BF` | Teal |
| `accent2` | `#60A5FA` | Blue, for links and info |
| `select` | `#2DD4BF` | Selection |
| `selectFg` | `#04201C` | Text on selection |
| `ok` | `#34D399` | |
| `warn` | `#FBBF24` | |
| `danger` | `#F87171` | |

#### 10.6 Type

| Role | Primary | Fallback | Size |
|---|---|---|---|
| UI | Inter | Noto Sans | 13 px |
| Display | Inter Display | Inter | 20–32 px |
| Terminal | JetBrains Mono | DejaVu Sans Mono | 13 px |

#### 10.7 Geometry and surfaces

| Property | Value |
|---|---|
| Radius | 12 px windows and panel items, 8 px controls |
| Border | 1 px `#FFFFFF14` |
| Shadow | 24 px blur, offset 0 / 8 px, `#00000066` |
| Gap | 6 px tiles, 10 px outer |
| Pad | 12 px |
| Opacity | 1.0 |
| Blur | none |
| Grid | 4 px |

#### 10.8 Shell components

- **Panel (bottom, full width, 48 px):** start button at the left. Centred app icons (32 px) with a small pill indicator under running apps. A system cluster at the right: tray, modules, a quick-settings button, the clock in two lines.
- **Launcher (`plasma`):** a card above the start button: a search field, a pinned grid, a recommended list, a footer with user and power buttons.
- **Notifications:** solid cards, 8 px radius, top right. A thin accent bar for the app colour.
- **CONTROL (`dashboard`):** a quick-settings card above the tray: toggle tiles in a 2-column grid, a brightness slider, a volume slider, and a media row.
- **OSD:** a solid rounded rectangle at bottom centre.
- **Admin and floating panels:** solid windows, 12 px radius.
- **Lock:** a darkened wallpaper, a centred clock, a solid password field.

#### 10.9 Motion and ambience

- Standard: 180 ms, `cubic-bezier(0.2, 0, 0, 1)`.
- Open: scale 96 % → 100 % + fade, 200 ms. Close: 140 ms.
- No ambience effects. No CRT, grain or glow.
- Visualizer: `bars`, solid teal.

#### 10.10 Native layer

| Token | Value |
|---|---|
| `border.width` | 1 |
| `border.active` | `#2DD4BF` at 0.70 alpha |
| `border.inactive` | `#3A3F46` |
| `border.style` | `single` |
| `radius` | 12 |
| `gap.in` / `gap.out` | 6 / 10 |
| `shadow` | size 24, offset 0 / 8, `#00000066` |
| `blur` | none |
| `titlebar` | 32 px solid `#1E2023`, text `#ECEFF3` |
| `buttons.layout` | right: minimise, maximise, close |
| `buttons.art` | glyph icons in a 28 px hit area, red tint on close hover |
| `anim` | 200 ms, ease-out |
| `win.default` | floating |
| `win.placement` | `center` |
| `focus.dim` | 0 |

**Exceptions:**

- Both compositors can do this look well. Fidelity: ✓ everywhere. It is the safest preset for the Wayfire proof.
- **Wayfire:** needs `rounded-corners` for the radius (square without it). Solid frame. `animate` set to a short fade.

#### 10.11 Toolkit and system

- **Scheme `ReviSH GRAPHITE FLOW`:** Window `#25282C`, Base `#1E2023`, Text `#ECEFF3`, Highlight `#2DD4BF`, HighlightedText `#04201C`, Link `#60A5FA`.
- **GTK:** dark, radius 8, 1px borders, teal focus ring.
- **Qt:** Kvantum, or Fusion with the palette.
- **Icons:** a flat, coloured set (Papirus-Dark or Tela, GPL).
- **Cursor:** a white arrow with a dark outline.
- **Terminal:** bg `#17181A`, fg `#ECEFF3`, accent `#2DD4BF`.
- **fastfetch:** polish. A clean rounded frame.
- **Login:** dark graphite, teal focus.

#### 10.12 Settings knobs

*These knobs exist in Settings at all times, for every preset. This preset only sets their defaults (0.15).*

- `panel.align` (`center`, `left`)
- `panel.pill` (indicator style)
- `accent.hue`
- `elevation` (shadow strength)
- `density` (`comfortable`, `compact`)

#### 10.13 Acceptance

- [ ] One panel only. No separate dock.
- [ ] Icons are centred, and the centre stays centred when apps open or close.
- [ ] No surface uses blur, glow or a gradient.
- [ ] The same preset looks right on Hyprland and Wayfire with only small, documented differences.
- [ ] Layout is on a 4 px grid in screenshots.

#### 10.14 Pitfalls

- Centred icons need the left and right clusters to be balanced, or the centre drifts. Centre on the screen, not on the free space.
- Too many elevation levels. Use at most two.

---

## Preset 11 — POLAR LIGHT

**Id:** `polar-light` · **Public name:** POLAR LIGHT · **Work type:** polish + new native layer

#### 11.1 Identity

- **Intent:** An airy arctic-white desktop with ice-blue accents, thin lines and soft long shadows. The only light preset besides the light PORCELAIN appearance.
- **Must read as:** white · cold · quiet.

#### 11.2 Reference

- Snow, ice and frosted glass in daylight.
- Swiss-style layout: lots of space, thin rules, restrained colour.

#### 11.3 Rules

**Do:**

- Use a light base. Surfaces are white on a pale blue-grey desktop.
- Use thin 1 px blue-grey lines to separate things.
- Use soft, low-opacity shadows, wide and offset downward.
- Use frosted blur on the bar and floating panels only. Windows stay opaque.
- Turn **off** every dark-theme effect: CRT, grain, glow.

**Don't:**

- No white text on light surfaces. No mono-white icons (they vanish).
- No dark surfaces except tooltips and the terminal profile.
- No saturated colour fills. Accent colour is for links, focus and small marks.

#### 11.4 Axes

| Axis | Value | Note |
|---|---|---|
| `surfaceStyle` | `flat` | with a frosted option on the bar |
| `barStyle` | `plasma` | floating |
| `dockStyle` | `shelf` | |
| `launcherStyle` | `compact` | |
| `notificationStyle` | `toast` | |
| `controlStyle` | `compact` | |
| `motionStyle` | `snappy` | |
| `meterStyle` | `blocks` | target: `smooth` `[new]` |
| `iconStyle` | `theme` | dark glyphs, never white |
| `desktopLayout` | `panel+dock` | |
| `barPosition` | `top` | |

#### 11.5 Palette

| Role | Hex | Use |
|---|---|---|
| `bg` | `#E8F0F6` | Desktop fallback |
| `panel` | `#F4F8FB` | Bar and dock, frosted at 0.70 alpha |
| `surface` | `#FFFFFF` | Windows, cards |
| `surfaceAlt` | `#EEF4F9` | Hover, inset, sidebar |
| `border` | `#D3E0EA` | Hairlines |
| `fg` | `#14232E` | Body text |
| `fgDim` | `#5A7184` | Secondary text |
| `accent` | `#1769C9` | Links, focus |
| `accent2` | `#3AB7D8` | Ice cyan, for marks and charts |
| `select` | `#D6E8FA` | Selection |
| `selectFg` | `#0B2A4A` | |
| `ok` | `#1E9E5A` | |
| `warn` | `#B7791F` | |
| `danger` | `#C93C3C` | |

#### 11.6 Type

| Role | Primary | Fallback | Size |
|---|---|---|---|
| UI | IBM Plex Sans | Inter, Noto Sans | 13 px |
| Display | IBM Plex Sans Light | Inter Light | 24–40 px |
| Terminal | IBM Plex Mono | JetBrains Mono | 13 px |

#### 11.7 Geometry and surfaces

| Property | Value |
|---|---|
| Radius | 10 px windows and panels, 6 px controls |
| Border | 1 px `#D3E0EA` |
| Shadow | 28 px blur, offset 0 / 10 px, `#14232E22` |
| Gap | 8 px tiles, 12 px outer |
| Pad | 12–16 px |
| Opacity | frosted panels 0.70, content 1.0 |
| Blur | size 14, passes 3 on frosted panels only |

#### 11.8 Shell components

- **Bar:** a floating frosted strip, 36 px. Dark text. A thin accent line under the active workspace. Modules as text and small dark glyphs.
- **Dock:** a low shelf with 36 px icons. A 3 px accent dot under running apps.
- **Launcher (`compact`):** a centred white card with a search field and a short list. A hairline between sections.
- **Notifications:** white cards with a hairline border and a soft shadow. A small accent mark for the app.
- **CONTROL (`compact`):** a white card with toggle rows, thin sliders, and a media row.
- **OSD:** a small white rounded rectangle with a thin bar.
- **Admin and floating panels:** white windows with hairline borders.
- **Lock:** a frosted pale wallpaper, a thin large clock in dark text, a white password field.

#### 11.9 Motion and ambience

- Standard: 180 ms ease-out. Open: fade + 8 px rise.
- No CRT, grain or glow.
- Visualizer: `bars`, ice cyan, thin.
- **Light-mode rule:** all shadows use a dark colour at low alpha. A white shadow is invisible on white.

#### 11.10 Native layer

| Token | Value |
|---|---|
| `border.width` | 1 |
| `border.active` | `#1769C9` at 0.60 alpha |
| `border.inactive` | `#D3E0EA` |
| `border.style` | `single` |
| `radius` | 10 |
| `gap.in` / `gap.out` | 8 / 12 |
| `shadow` | size 28, offset 0 / 10, `#14232E22` |
| `blur` | size 14, passes 3 (panels only) |
| `titlebar` | 32 px, `#F4F8FB`, text `#14232E` |
| `buttons.layout` | right: minimise, maximise, close |
| `buttons.art` | thin dark glyphs |
| `anim` | 180 ms, ease-out |
| `win.default` | floating |
| `win.placement` | `center` |
| `focus.dim` | 0 |

**Exceptions:**

- **Hyprland:** ✓. Use dark shadow colour with low alpha.
- **Wayfire:** ✓. Solid frame. `wayfire-shadows` with a dark low-alpha colour, `rounded-corners` for the radius.

#### 11.11 Toolkit and system

- **Scheme `ReviSH POLAR LIGHT`:** Window `#F4F8FB`, Base `#FFFFFF`, Text `#14232E`, Highlight `#D6E8FA`, HighlightedText `#0B2A4A`, Link `#1769C9`.
- **GTK:** light, 6 px radius, 1px borders, blue focus ring.
- **Qt:** Kvantum or Fusion with the light palette works well.
- **Icons:** a dark-glyph set. `iconStyle = mono` must produce **dark** glyphs here.
- **Cursor:** a black arrow with a white outline.
- **Terminal:** a light profile: bg `#F4F8FB`, fg `#14232E`, ANSI colours chosen for light backgrounds (no pale yellow text).
- **fastfetch:** polish. Dark text colours only.
- **Login:** pale background, dark text.

#### 11.12 Settings knobs

*These knobs exist in Settings at all times, for every preset. This preset only sets their defaults (0.15).*

- `frost.on`, `frost.strength`
- `shadow.strength`
- `accent.hue`
- `line.weight` (hairline width)

#### 11.13 Acceptance

- [ ] No white-on-white text or icon anywhere.
- [ ] Shadows are visible on every surface.
- [ ] Contrast passes for body text, dim text and selection.
- [ ] CRT, grain and glow are off.
- [ ] A light terminal profile has readable ANSI yellow and green.

#### 11.14 Pitfalls

- Components written for dark themes assume light text. Audit every `Txt` that sets a colour.
- Mono icons that default to white.
- Shadow colours copied from dark presets.
- Accent blue used as text colour below 4.5 : 1.

---

# Part 3 — Retro stacking and workstation presets

---

## Preset 12 — NEXTSTEP

**Id:** `nextstep` · **Public name (suggested):** SLAB WORKSPACE · **Work type:** polish + new native layer

#### 12.1 Identity

- **Intent:** A tidy four-grey desktop. A vertical dock of tiles at the screen's right edge, a vertical main menu, and a column-browser launcher.
- **Must read as:** grey · slab · ordered.

#### 12.2 Reference

The NeXTSTEP and OPENSTEP desktop (about 1989–1999).

- **Palette:** four levels of grey: white, light grey, dark grey, black. Everything is built from these.
- **Dock:** a vertical column of 64 × 64 px tiles at the top-right of the screen. The first tile is the file manager (Workspace Manager). The last is the Recycler. Running apps show three dots `…` at the lower-left of their tile. Small utility tiles (clock, load meter) sit in the dock too.
- **Windows:** a dark-grey title bar with white bold title text. A miniaturise button at the **left** and a close button at the **right**. A thin resize bar along the bottom with notched corners. Vertical scrollers on the **left** side, with their arrow buttons at the **bottom**.
- **Bevels:** every control is a slab with a 2 px bevel: white on the top and left, black on the bottom and right.
- **Menus:** the main menu is a **vertical** column at the top-left. Submenus open to the right as stacked columns. Menus can be torn off into windows.
- **Workspace Manager:** a **column browser**: each folder opens as a new column to the right. A shelf of favourite items sits above the browser.
- **Panels:** alert panels are grey slabs with an icon at the left, a bold title, a message, and bevelled buttons at the bottom right.

#### 12.3 Rules

**Do:**

- Use only four greys. Bevels and text carry all the structure.
- Make every surface a solid slab with a 2 px bevel.
- Keep the dock vertical, at the right edge.
- Keep the main menu vertical.
- Make the launcher a column browser.

**Don't:**

- No rounding, gradients, glass, blur, transparency or shadows.
- No horizontal taskbar. No centred floating docks.
- No colour except small state marks.

#### 12.4 Axes

| Axis | Value | Note |
|---|---|---|
| `surfaceStyle` | `slab` | |
| `barStyle` | `workbench` | target: **none** `[new]`. Modules move into dock tiles. The slim top strip shows only the app menu button |
| `dockStyle` | `nextstep` | vertical, right edge |
| `launcherStyle` | `nextstep` | column browser |
| `notificationStyle` | `dialog` | alert panels |
| `controlStyle` | `classic` | Preferences-style icon row + pane |
| `motionStyle` | `mechanical` | instant, with a 1 px press |
| `meterStyle` | `blocks` | |
| `iconStyle` | `native` | greyscale icons |
| `desktopLayout` | `panel+dock` | panel is the vertical menu |
| `barPosition` | `top` | |

#### 12.5 Palette

| Role | Hex | Use |
|---|---|---|
| `bg` | `#555555` | Desktop (solid or fine dither) |
| `panel` | `#555555` | Title bars, dock backing |
| `surface` | `#AAAAAA` | Slabs: windows, menus, panels |
| `surfaceAlt` | `#FFFFFF` | Text fields, list backgrounds |
| `border` | `#000000` | Outlines |
| `fg` | `#000000` | Text on `surface` |
| `fgDim` | `#555555` | Disabled text |
| `fgOnPanel` | `#FFFFFF` | Text on title bars |
| `accent` | `#000000` | Primary mark |
| `accent2` | `#FFFFFF` | Secondary mark |
| `select` | `#555555` | Selection |
| `selectFg` | `#FFFFFF` | |
| `ok` | `#1F5A1F` | Small marks only |
| `warn` | `#7A5A00` | Small marks only |
| `danger` | `#8A1C1C` | Small marks only |
| `bevelLight` | `#FFFFFF` | Top and left bevel |
| `bevelDark` | `#000000` | Bottom and right bevel |

#### 12.6 Type

| Role | Primary | Fallback | Size |
|---|---|---|---|
| UI | TeX Gyre Heros (a Helvetica clone, GUST licence) | Liberation Sans (OFL) | 12 px, bold for titles |
| Display | TeX Gyre Heros Bold | Liberation Sans Bold | 14 px |
| Terminal | TeX Gyre Cursor | Liberation Mono | 12 px |

#### 12.7 Geometry and surfaces

| Property | Value |
|---|---|
| Radius | 0 |
| Border | 2 px bevel, white top-left, black bottom-right |
| Shadow | none |
| Gap | 0 |
| Pad | 4–6 px |
| Opacity | 1.0 |
| Blur | none |
| Dock tile | 64 × 64 px (scaled), icon 48 px |
| Title bar | 20 px |
| Resize bar | 10 px at the bottom of each window |
| Scroller | 18 px wide, left side |

#### 12.8 Shell components

- **Dock (vertical, top-right):**
  - Tile 1: the file manager.
  - Middle: pinned and running apps. Running apps show `…` at the lower-left.
  - Utility tiles: **clock** (time and date), **load** (CPU bars), **mail**, **battery**. These replace the bar's modules.
  - A **tray** tile opens a vertical menu of tray items.
  - Last tile: Recycler (trash).
  - Tiles are raised slabs. A pressed tile is sunken by 1 px.
- **Main menu (launcher entry):** a vertical column at the top-left with entries such as `Info ▸`, `Applications ▸`, `Windows ▸`, `Files ▸`, `System ▸`.
- **Launcher (`nextstep`):** the column browser.
  - Columns are 160 px wide. Choosing a row opens the next column to the right.
  - First column: `Applications`, `Windows`, `Files`, `Commands`, `Clipboard`, `Panels`. The last three map to the prefixes `>`, `;` and `:`.
  - A shelf of favourites sits above the columns. A path line sits at the top.
  - Enter launches the selected item. Typing filters the active column.
- **Notifications:** alert panels placed to the left of the dock: icon, bold title, message, bevelled buttons. They stack and stay until dismissed. History lives in the file manager's "Recent" column.
- **CONTROL (`classic`):** a Preferences window: a row of icon buttons across the top chooses the pane below. Sliders are bevelled with a slab knob. Toggles are bevelled buttons that stay pressed.
- **OSD:** a small slab with a bevelled bar.
- **Admin and floating panels:** windows with the NeXT title bar, left scrollers, and a resize bar.
- **Lock:** a black screen with a small slab: `Name:` and `Password:` fields and a cube glyph (original art).

#### 12.9 Motion and ambience

- No animation. Windows and menus appear instantly.
- A pressed control moves 1 px and swaps its bevel.
- No CRT, grain or glow.
- Visualizer: `bars` in greys.

#### 12.10 Native layer

| Token | Value |
|---|---|
| `border.width` | 2 |
| `border.active` | `#000000` outer, `#FFFFFF` inner |
| `border.inactive` | `#000000` outer, `#AAAAAA` inner |
| `border.style` | `bevel` (approximated as double) |
| `radius` | 0 |
| `gap.in` / `gap.out` | 0 / 0 |
| `shadow` | none |
| `blur` | none |
| `titlebar` | 20 px, bg `#555555`, text `#FFFFFF`, bold, centred |
| `buttons.layout` | **left:** miniaturise. **Right:** close |
| `buttons.art` | 1-bit glyphs: a small window (miniaturise), an X (close) |
| `anim` | none |
| `win.default` | floating |
| `win.placement` | `cascade` |
| `focus.dim` | 0 |

**Exceptions:**

- **Wayfire (stock):** floating by default, which is what NEXTSTEP wants. `decoration` puts all buttons in one block `[verify]`, so the miniaturise-left, close-right split is lost. One-colour frame and flat title bar, so the bevel is approximated. Fidelity: ~.
- **Wayfire + `revish-deco`:** left and right button blocks, gradient-free graphite title bar, and a real bevel border (light top-left, dark bottom-right). Fidelity: ✓.
- **Hyprland:** `hyprbars` places buttons in **one** block (left or right), so the left/right split is lost. Put both on the right. `borders-plus-plus` draws the black-and-white double border `[verify]`. Fidelity: ~.

#### 12.11 Toolkit and system

- **Scheme `ReviSH NEXTSTEP`:** Window `#AAAAAA`, Base `#FFFFFF`, Text `#000000`, Highlight `#555555`, HighlightedText `#FFFFFF`, Light `#FFFFFF`, Dark `#000000`, Mid `#555555`.
- **GTK:** 2 px bevels made from inset box-shadow lines, no radius. Scrollers on the left `[verify]`.
- **Qt:** the classic "Windows" Qt style plus the palette gives bevels.
- **Icons:** an original greyscale set at 48 px, high contrast, built from the four greys.
- **Cursor:** a black arrow with a white outline.
- **Terminal:** bg `#000000`, fg `#FFFFFF`, greys for ANSI colours, minimal colour.
- **fish prompt:** `host:~> `.
- **fastfetch:** polish. A greyscale cube made of block glyphs. No vendor name.
- **Login (Ly):** grey slab.

#### 12.12 Settings knobs

*These knobs exist in Settings at all times, for every preset. This preset only sets their defaults (0.15).*

- `dock.position` (`top-right`, `bottom-right`, `left`)
- `dock.tileSize`
- `dock.tiles` (clock, load, mail, battery, tray)
- `menu.vertical`
- `bevel.depth` (1, 2, 3)
- `grey.levels` (4, 8)
- `browser.columnWidth`, `browser.shelf`

#### 12.13 Acceptance

- [ ] A screenshot histogram shows only the four greys (plus anti-aliased text edges and small state marks).
- [ ] The dock is vertical, at the right edge, with clock and load tiles.
- [ ] The launcher navigates by columns with the arrow keys, and Enter launches.
- [ ] On Wayfire with `revish-deco`, the miniaturise button is at the left and close at the right. On stock Wayfire both are on the right.
- [ ] The dock's reserved zone is respected by maximised windows (§9.1).

#### 12.14 Pitfalls

- A bevel must have a consistent light direction (top-left). Do not flip it for sunken parts by accident.
- A top-right dock collides with maximised windows unless the reserved zone is set.
- Dropping the bar means every module needs a tile or a home. Audit the module list.
- Using NeXT's artwork or cube logo. Draw originals.

---

## Preset 13 — WINDOWS 3.1

**Id:** `windows-3-1` · **Public name (suggested):** PROGMAN · **Work type:** polish + new native layer

#### 13.1 Identity

- **Intent:** A 16-colour early-90s desktop: a Program Manager with grouped icons, thick bevelled windows, no taskbar.
- **Must read as:** grey · navy · groups.

#### 13.2 Reference

Windows 3.1 and 3.11 (1992–1994).

- **Program Manager:** one window holding *group windows* (Main, Accessories, Games, StartUp, Applications). Each group shows 32 px icons with centred captions. A minimised group becomes an icon at the bottom of the Program Manager. Menus: `File Options Window Help`. Double-clicking an icon starts a program.
- **Windows:** a thick 4 px frame (a black outline plus grey with bevel). The title bar is navy `#000080` with white bold centred text when active, and white with black text when inactive `[verify]`. A **system menu box** at the left. **Minimise (▼)** and **maximise (▲)** buttons at the right as small bevelled squares.
- **Scroll bars:** bevelled arrow buttons, a **dithered** (checkerboard) track, a square thumb.
- **Dialogs:** a grey bevelled box. Buttons are bevelled. The default button has an extra thick black outline. Disabled text is grey with a white 1 px shadow ("engraved").
- **No taskbar.** Minimised programs become icons on the desktop's bottom edge. `Ctrl+Esc` opens the Task List: a dialog with `Switch To`, `End Task`, `Cancel`, `Cascade`, `Tile`, `Arrange Icons`.
- **Colours:** the standard 16 VGA-style colours, mainly grey `#C0C0C0`, navy, white and black.

#### 13.3 Rules

**Do:**

- Use the 16-colour set only.
- Use a 2-level bevel: raised = white top-left, `#808080` and black bottom-right. Sunken is the reverse.
- Use a thick 4 px window frame.
- Render text without anti-aliasing where the font allows.
- Group applications by category into Program Manager groups.

**Don't:**

- No taskbar, start button, gradients, rounding, transparency or shadows.
- No later-Windows features (start menu, system tray, flat style).
- No Microsoft icons, sounds or wallpapers.

#### 13.4 Axes

| Axis | Value | Note |
|---|---|---|
| `surfaceStyle` | `bevel` | |
| `barStyle` | `workbench` | a white menu bar at the top with modules at the right |
| `dockStyle` | none | target: `iconrow` `[new]`, minimised windows as icons along the bottom |
| `launcherStyle` | `program-manager` | |
| `notificationStyle` | `dialog` | message boxes |
| `controlStyle` | `classic` | Control Panel icon window |
| `motionStyle` | `none` | |
| `meterStyle` | `blocks` | |
| `iconStyle` | `native` | original 16-colour pixel icons |
| `desktopLayout` | `panel+dock` | top menu bar + bottom icon row |
| `barPosition` | `top` | |

#### 13.5 Palette

| Role | Hex | Use |
|---|---|---|
| `bg` | `#C0C0C0` | Desktop `[verify]`. Some screenshots show `#808080` |
| `panel` | `#FFFFFF` | Menu bar |
| `surface` | `#FFFFFF` | Window client areas |
| `surfaceAlt` | `#C0C0C0` | Button face, dialog body |
| `border` | `#000000` | Frame outline |
| `fg` | `#000000` | Text |
| `fgDim` | `#808080` | Disabled text (with a white 1 px shadow) |
| `accent` | `#000080` | Active title bar |
| `accent2` | `#008080` | Teal accent |
| `select` | `#000080` | Selection |
| `selectFg` | `#FFFFFF` | |
| `ok` | `#008000` | |
| `warn` | `#808000` | |
| `danger` | `#800000` | |
| `bevelLight` | `#FFFFFF` | |
| `bevelDark` | `#808080` | |
| `bevelDarkest` | `#000000` | |

**Variants:** `default`, `mono` (black and white), `high-contrast`, and `stand` (red, yellow and black, a nod to a famous joke scheme).

#### 13.6 Type

| Role | Primary | Fallback | Size |
|---|---|---|---|
| UI | An original 8 px pixel sans in the style of the system font. Until it exists: Unscii | Liberation Sans 11 px | 8 px bitmap, bold for titles |
| Display | same, bold | | |
| Terminal | Fixedsys-style pixel font `[licence?]` | Unscii, Terminus | 16 px cell |

The faithful system font is the largest licence risk in this preset. Draw an original, or use Unscii.

#### 13.7 Geometry and surfaces

| Property | Value |
|---|---|
| Radius | 0 |
| Border | 4 px frame: 1 px black outline + 3 px grey with a bevel |
| Bevel | 1 px white / 1 px `#808080`, outer 1 px black |
| Shadow | none |
| Gap | 0 |
| Pad | 4 px |
| Opacity | 1.0 |
| Blur | none |
| Title bar | 20 px |
| Scroll bar | 16 px, dithered track |
| Icon | 32 px with centred two-line caption |

#### 13.8 Shell components

- **Top bar (menu bar):** white, black text. Left: a system menu box `[─]` and `File  Options  Window  Help` (mapped to ReviSH actions). Right: modules as text, plus a clock in a small sunken box.
- **Bottom icon row (`iconrow`):** minimised windows as 32 px icons with captions. Double-click restores. Right-click opens the system menu: Restore, Move, Size, Minimise, Maximise, Close.
- **Launcher (Program Manager):** a window with group windows **inside** it, clipped to its frame.
  - Groups come from application categories: Main, Accessories, Games, StartUp, Applications.
  - Double-click launches. A minimised group is an icon at the bottom of the Program Manager.
  - `File ▸ Run…` opens the Run dialog: `Command Line:` field, `OK`, `Cancel`, `Browse…`. This is where the prefixes `>` `;` `:` work.
- **Task List:** `Ctrl+Esc` (and the Alt-Tab switcher) shows the Task List dialog.
- **Notifications:** message boxes: a grey bevelled box with an original icon (stop, question, info, warning), the message, and `OK`. The default button has the thick outline.
- **CONTROL (`classic`):** a Control Panel window of icons. Each opens a dialog with `OK`, `Cancel`, `Help`. Checkboxes are sunken squares with an X. Radios are round. Sliders are scroll bars.
- **OSD:** a small message box with a block bar.
- **Admin:** a File-Manager look: a directory-tree pane at the left, a list at the right, a split bar between them. PTYs stay black.
- **Floating panels:** windows with system menu box, title, minimise and maximise.
- **Lock:** a black screen (as a classic screen saver) with a small dialog `Password:`.

#### 13.9 Motion and ambience

- No animation. Windows appear and vanish.
- Busy cursor: an hourglass (original art).
- No CRT, grain or glow. No sounds by default.
- Visualizer: `bars` in 16-colour hues.

#### 13.10 Native layer

| Token | Value |
|---|---|
| `border.width` | 4 |
| `border.active` | `#C0C0C0` with `#000000` outline |
| `border.inactive` | `#C0C0C0` with `#000000` outline |
| `border.style` | `double` (approximating bevel) |
| `radius` | 0 |
| `gap.in` / `gap.out` | 0 / 0 |
| `shadow` | none |
| `blur` | none |
| `titlebar` | 20 px. Active: bg `#000080`, text `#FFFFFF`, bold, centred. Inactive: bg `#FFFFFF`, text `#000000` |
| `buttons.layout` | **left:** system menu box. **Right:** minimise, maximise |
| `buttons.art` | 1-bit glyphs: `─` box, `▼`, `▲` |
| `anim` | none |
| `win.default` | floating |
| `win.placement` | `cascade` |
| `focus.dim` | 0 |

**Exceptions:**

- **Wayfire (stock):** one border colour, so use `border_size` 4 in `#C0C0C0` and `title_height` 20 with `active_color` `#0000A8` `[verify]`. No system-menu box (the shell's window strip carries it), and all buttons sit in one block. The black outline is lost. Fidelity: ~.
- **Wayfire + `revish-deco`:** system menu box at the left, triangle buttons at the right, 1 px black outline and bevel. Fidelity: ✓.
- **Hyprland:** `hyprbars` has `bar_text_align = center` and can set the bold font ✓. Buttons are one block, so the system menu box goes on the right with the others. `borders-plus-plus` can add the 1 px black outline `[verify]`. Fidelity: ~.

#### 13.11 Toolkit and system

- **Scheme `ReviSH WINDOWS 3.1`:** Window `#C0C0C0`, Base `#FFFFFF`, Text `#000000`, Highlight `#000080`, HighlightedText `#FFFFFF`, Button `#C0C0C0`, Light `#FFFFFF`, Mid `#808080`, Dark `#000000`.
- **GTK:** 2 px bevels from inset box-shadows, no radius. Scrollbar track dithered with a CSS pattern.
- **Qt:** the "Windows" Qt style with the palette gives real bevels.
- **Icons:** original 32 px, 16-colour pixel icons.
- **Cursor:** a white arrow with a black outline. Hourglass for busy.
- **Terminal:** bg `#000000`, fg `#C0C0C0`, the 16-colour palette.
- **fastfetch:** **replace** the current art (it reuses the AERO art, spec §9.5). New art: a chunky window with four group icons, in block glyphs. A navy title bar.
- **Login (Ly):** a grey dialog on a teal or grey field.

#### 13.12 Settings knobs

*These knobs exist in Settings at all times, for every preset. This preset only sets their defaults (0.15).*

- `palette.variant` (`default`, `mono`, `high-contrast`, `stand`)
- `bevel.depth`
- `groups.source` (`categories`, `manual`)
- `iconrow.show`
- `taskList.hotkey`
- `engraveDisabled`
- `frame.thickness` (4 px or 2 px)
- `dither.scrollTrack`

#### 13.13 Acceptance

- [ ] A screenshot histogram shows only the 16-colour set (plus text anti-aliasing where the font cannot avoid it).
- [ ] Program Manager groups are built from categories. Double-click launches.
- [ ] The Run dialog accepts commands and the prefixes.
- [ ] `Ctrl+Esc` opens the Task List.
- [ ] Minimised windows appear in the icon row.
- [ ] On Wayfire with `revish-deco` the system menu box is at the left and min/max at the right. On stock Wayfire the menu box is in the shell's window strip.
- [ ] fastfetch no longer uses the AERO art.

#### 13.14 Pitfalls

- The inner group windows are not real windows. They live inside the Program Manager window and must be clipped to it.
- A dithered track looks wrong at fractional scale. Offer 1× and 2× only.
- Adding a taskbar "for convenience" breaks the preset.
- Mapping app categories to groups needs a fallback group for uncategorised apps.
- Copying Microsoft icons or sounds.

---

## Preset 14 — AMIGA WORKBENCH

**Id:** `amiga-workbench` · **Public name (suggested):** DRAWERS · **Work type:** polish + new native layer

#### 14.1 Identity

- **Intent:** A four-colour screen with a title bar that holds the menus, disk icons on the right, drawers that open as windows, bevelled gadgets and orange selection.
- **Must read as:** screen · drawers · bevel.

#### 14.2 Reference

The Amiga Workbench (versions 1.3 to 3.x).

- **Screen model:** one screen with a **screen title bar** at the top. It shows a title and memory figures, for example `Workbench screen   1.3M graphics mem, 3.1M other mem`. Holding the **right mouse button** replaces the title with the menu bar (`Workbench  Window  Icons  Tools`). A **depth gadget** at the right edge sends the screen to the back. Screens can be **dragged down** to reveal the screen behind.
- **Windows:** a **close gadget** at the top left, the title, then **zoom** and **depth** gadgets at the top right. A resize gadget at the bottom-right corner. Scroll bars on the right and bottom with arrow gadgets at the ends. In 2.x and 3.x the gadgets and frames are 3D bevels.
- **Icons:** **disk icons** (volumes such as `Workbench`, `RAM Disk`) sit on the right side of the desktop. A **drawer** is a folder that opens in its own window. Icons have a normal and a **selected** image. Disabled items are **ghosted** with a checkerboard pattern.
- **Palette:** 1.3: blue `#0055AA`, white, black, orange `#FF8800`. 2.x and 3.x: grey `#AAAAAA`, black, white, blue `#6688BB`.
- **Font:** Topaz 8, an 8 × 8 px bitmap font.
- **Requesters:** a bevelled box with a message and buttons (`OK`, `Cancel`). An urgent one can flash the whole screen (`DisplayBeep`).

#### 14.3 Rules

**Do:**

- Keep a single full-width screen title bar. Put the live readouts there.
- Show mounted volumes as disk icons on the right.
- Open categories as drawers (windows with icon views).
- Use 3D bevels and the small gadget set (close, zoom, depth).
- Show selection with the alternate icon image or orange.
- Use ghosting for disabled items.

**Don't:**

- No dock, taskbar, gradients, rounding, shadows or transparency.
- No more than four colours plus orange for selection.
- No Commodore, Amiga or Hyperion artwork, Kickstart or Workbench sounds, or Topaz ROM data.

#### 14.4 Axes

| Axis | Value | Note |
|---|---|---|
| `surfaceStyle` | `bevel` | |
| `barStyle` | `workbench` | the screen title bar |
| `dockStyle` | `none` | volumes and drawers live on the desktop |
| `launcherStyle` | `workbench` | the "Workbench" disk window with drawers |
| `notificationStyle` | `workbench` | requesters |
| `controlStyle` | `classic` | a Prefs drawer of small editors |
| `motionStyle` | `none` | except the screen pull-down |
| `meterStyle` | `blocks` | |
| `iconStyle` | `native` | original 4-colour icons |
| `desktopLayout` | `bar` | |
| `barPosition` | `top` | |

#### 14.5 Palette (default: 3.x grey with orange selection)

| Role | Hex | Use |
|---|---|---|
| `bg` | `#AAAAAA` | Desktop |
| `panel` | `#AAAAAA` | Screen title bar |
| `surface` | `#AAAAAA` | Window bodies |
| `surfaceAlt` | `#FFFFFF` | Text fields |
| `border` | `#000000` | Outlines |
| `fg` | `#000000` | Text |
| `fgDim` | `#555555` | Disabled text (plus ghost pattern) |
| `accent` | `#6688BB` | Blue: active title, gadgets |
| `accent2` | `#FF8800` | Orange |
| `select` | `#FF8800` | Selection (per spec) |
| `selectFg` | `#000000` | |
| `ok` | `#008800` | |
| `warn` | `#FF8800` | |
| `danger` | `#CC0000` | |
| `bevelLight` | `#FFFFFF` | |
| `bevelDark` | `#000000` | |

**Variant `1.3`:** `bg`, `surface` `#0055AA`, `fg` `#FFFFFF`, `select` `#FF8800`, `selectFg` `#000000`, `border` `#000000`. Window title bars are white with black text.

Active title: fill `accent`, text `#000000` `[verify against screenshots]`.

#### 14.6 Type

| Role | Primary | Fallback | Size |
|---|---|---|---|
| UI | A Topaz-style 8 px bitmap font. The AROS replacement font is a candidate `[licence?]` | Unscii, Terminus | 8 px cell, integer scale |
| Display | same | | |
| Terminal | same, 8 × 16 variant | Unscii | |

Do not use the original Topaz data.

#### 14.7 Geometry and surfaces

| Property | Value |
|---|---|
| Radius | 0 |
| Border | 2 px bevel |
| Shadow | none |
| Gap | 0 |
| Pad | 4 px |
| Opacity | 1.0 |
| Blur | none |
| Screen title bar | 20 px |
| Window title bar | 18 px |
| Gadget | 18 × 18 px |
| Scroll bar | 16 px |

#### 14.8 Shell components

- **Screen title bar (top, full width):**
  - Left: `ReviSH Workbench` and live readouts in the memory style: `3.1G free   CPU 12%   14:05`.
  - Right: a **depth gadget**. It shows the desktop.
  - **Menus:** a `menu.trigger` knob chooses `click` (default) or `rmb-hold`. In `rmb-hold`, holding the right mouse button over the bar replaces the title with menus.
  - Tray items and the remaining modules appear as small text and glyphs.
- **Desktop icons (right edge):** disk icons for the home folder, root, trash and mounted volumes (from `udisks`). Labels below, black on grey. Selected icons switch to the alternate (orange) image.
- **Launcher (`workbench`):** a "Workbench" window of drawers: `Utilities`, `Tools`, `Prefs`, `Games`, … from application categories. Each drawer opens a window with an icon view. The Window menu offers `by Icon`, `by Name`, `by Date`, `by Size`. Prefixes `>` `;` `:` work in a `Execute Command…` requester.
- **Notifications:** **requesters**: a bevelled box with a message and `OK`/`Cancel`. Minor messages replace the screen title for 4 s. Urgent ones can flash the screen (`titlebar.flash`, default off).
- **CONTROL (`classic`):** a `Prefs` drawer of small editors (Palette, Input, Sound, Network, …). Sliders are proportional gadgets: a bevelled track with a slab knob.
- **OSD:** a small requester with a gauge.
- **Admin:** windows with scroll bars at the right and bottom. The right bar's arrows sit at its **bottom**. The bottom bar's arrows sit at its **right**. PTYs stay black.
- **Floating panels:** windows with close at the left, and zoom and depth at the right.
- **Lock:** a blank screen with one requester: `Password:`.

#### 14.9 Motion and ambience

- No animation except the **screen pull-down** on workspace change: the current screen slides down to reveal the next, 250 ms. This is the one signature motion. Off under reduced motion.
- Busy cursor: a small "sleeping cloud" (original art).
- No CRT, grain or glow. No sounds.
- Visualizer: `bars`, four colours.

#### 14.10 Native layer

| Token | Value |
|---|---|
| `border.width` | 2 |
| `border.active` | `#FFFFFF` inner, `#000000` outer |
| `border.inactive` | `#AAAAAA` inner, `#000000` outer |
| `border.style` | `bevel` (approximated as double) |
| `radius` | 0 |
| `gap.in` / `gap.out` | 0 / 0 |
| `shadow` | none |
| `blur` | none |
| `titlebar` | 18 px. Active: bg `#6688BB`, text `#000000`. Inactive: bg `#AAAAAA`, text `#000000` |
| `buttons.layout` | **left:** close. **Right:** zoom, depth |
| `buttons.art` | 1-bit gadget glyphs: a small square (close), a box in a box (zoom), two overlapped squares (depth) |
| `anim` | workspace: vertical pull-down. Windows: none |
| `win.default` | floating |
| `win.placement` | `cascade` |
| `focus.dim` | 0 |

**Exceptions:**

- **Hyprland:** the pull-down is the native `slidevert` workspace animation ✓. Buttons are one block (right), so close joins zoom and depth on the right. Fidelity: ~.
- **Wayfire (stock):** set the workspace grid to **one column** and use `vswitch` with the up and down bindings. The slide is vertical, which gives the **pull-down** (a screen sliding down to reveal another) ✓. Buttons are one block, so close joins zoom and depth on one side. Fidelity: ~.
- **Wayfire + `revish-deco`:** close at the left, zoom and depth gadgets at the right as SVG. The Amiga menu bar is still drawn by the shell. Fidelity: ~ (the pull-down screens are viewports, not separate screens).

#### 14.11 Toolkit and system

- **Scheme `ReviSH AMIGA`:** Window `#AAAAAA`, Base `#AAAAAA`, Text `#000000`, Highlight `#FF8800`, HighlightedText `#000000`, Light `#FFFFFF`, Dark `#000000`, Mid `#555555`.
- **GTK / Qt:** 2 px bevels, no radius. The Qt "Windows" style plus the palette.
- **Icons:** original four-colour icons with a normal and a selected image.
- **Cursor:** an original arrow with an orange fill and a black outline.
- **Terminal:** bg `#AAAAAA`, fg `#000000` (as an AmigaShell window) or inverted; four-colour ANSI.
- **fastfetch:** polish. A bevelled box, four colours, a stylised floppy-disk or drawer glyph.
- **Login (Ly):** grey, with a requester.

#### 14.12 Settings knobs

*These knobs exist in Settings at all times, for every preset. This preset only sets their defaults (0.15).*

- `palette.variant` (`3.x`, `1.3`, `mono`)
- `menu.trigger` (`click`, `rmb-hold`)
- `titlebar.flash`
- `icons.altImage` (`orange`, `invert`)
- `desktop.icons` (`volumes`, `all`)
- `screen.pulldown`
- `gadget.layout`
- `ghosting` (`pattern`, `dim`)

#### 14.13 Acceptance

- [ ] The screen title bar spans the full width and shows live readouts.
- [ ] Mounted volumes appear as disk icons on the right.
- [ ] Opening a drawer opens a window with an icon view.
- [ ] Selected icons use the alternate image.
- [ ] Disabled items are ghosted.
- [ ] Hyprland plays the pull-down on workspace change. Reduced motion turns it off.
- [ ] On Wayfire with `revish-deco`, close is at the left and zoom/depth at the right. On stock Wayfire the vertical `vswitch` pull-down plays.

#### 14.14 Pitfalls

- The right-mouse-hold menu conflicts with context menus. Limit it to the title bar, and default to click.
- The ghost pattern turns to noise at fractional scale. Offer 1× and 2× only.
- Authoring four-colour icons is real art work. Budget for it.
- Using the Amiga or Workbench names, or the original Topaz font, in the public release.

---

## Preset 15 — OCCULT (removed)

OCCULT was taken out on 2026-12-03 (D24), after a rebuild as the Grimoire (D23). Everything only it used went with it: the ledger and the book-page bar, the Index launcher, Vitals and the Cellar's register, tidings and banners, Strain, Insight (Meta+I), places and the dream-fade, sigil icons, the relic surface, hold-to-confirm, the vocabulary, the lock screen's Door, its cursor, wallpapers, prompts and Ly login.

## Preset 16 — BLACK/RED BSD

**Id:** `black-red-bsd` · **Public name (suggested):** BLACK/RED · **Work type:** polish + new native layer

#### 16.1 Identity

- **Intent:** A conventional Unix workstation desktop in black with one red accent. A top panel, a bottom launcher dock, a classic application menu, a settings icon grid.
- **Must read as:** workstation · black · red.

#### 16.2 Reference

- The XFCE desktop: a compact top panel with an application menu, workspace switcher, labelled task buttons, notification area and clock. A second panel at the bottom acts as a dock. A Settings Manager shows an icon grid.
- BSD heritage: black terminals, red as the signature colour (FreeBSD red is about `#AB2B28`), man-page typography, terminal-first administration.
- The look is **dense and practical**, with small radii and no effects.

#### 16.3 Rules

**Do:**

- Keep the classic structure: top panel, bottom dock, application menu, task buttons with labels.
- Keep density high (XFCE-like).
- Use red as the **only** accent, and sparingly: active marks, focus rings, selection.
- Keep surfaces black and near-black.

**Don't:**

- No glass, gradients, large radii, bounce, or glow.
- No second accent colour.
- No BSD mascot, FreeBSD logo or XFCE mouse in the public release.

#### 16.4 Axes

| Axis | Value | Note |
|---|---|---|
| `surfaceStyle` | `flat` | 1 px borders |
| `barStyle` | `taskbar` | top, with labelled task buttons |
| `dockStyle` | `shelf` | bottom launcher dock |
| `launcherStyle` | `plasma` | a two-pane application menu (rename to `start-menu`, Appendix A) |
| `notificationStyle` | `toast` | |
| `controlStyle` | `classic` | |
| `motionStyle` | `snappy` | |
| `meterStyle` | `blocks` | |
| `iconStyle` | `theme` | |
| `desktopLayout` | `panel+dock` | |
| `barPosition` | `top` | |

#### 16.5 Palette

| Role | Hex | Use |
|---|---|---|
| `bg` | `#0A0A0A` | Desktop fallback |
| `panel` | `#121212` | Top panel, dock |
| `surface` | `#181818` | Windows, menus |
| `surfaceAlt` | `#222222` | Hover, inset |
| `border` | `#2E2E2E` | Borders |
| `fg` | `#E6E6E6` | Body text |
| `fgDim` | `#8A8A8A` | Secondary text |
| `accent` | `#AB2B28` | Red for fills, borders, active marks |
| `accent2` | `#E0443E` | Red for text and focus rings (readable on black) |
| `select` | `#AB2B28` | Selection |
| `selectFg` | `#FFFFFF` | |
| `ok` | `#5FBF6A` | |
| `warn` | `#E0A030` | |
| `danger` | `#FF5A52` | |

`accent` is too dark for text on black (about 2.6 : 1). Use `accent2` for red text.

#### 16.6 Type

| Role | Primary | Fallback | Size |
|---|---|---|---|
| UI | IBM Plex Sans | Inter, Noto Sans | 12 px |
| Display | IBM Plex Sans SemiBold | Inter SemiBold | 16–24 px |
| Terminal | Terminus | IBM Plex Mono, DejaVu Sans Mono | 14 px |

#### 16.7 Geometry and surfaces

| Property | Value |
|---|---|
| Radius | 4 px windows, 3 px controls |
| Border | 1 px `#2E2E2E` |
| Shadow | 12 px blur, offset 0 / 3 px, `#00000099` |
| Gap | 0 (panels flush), 4 px between tiled windows |
| Pad | 6 px |
| Opacity | 1.0 |
| Blur | none |
| Top panel | 28 px |
| Dock | 44 px |

#### 16.8 Shell components

- **Top panel (28 px):** left to right:
  - an application-menu button with a small red mark (original art),
  - a workspace switcher (numbered buttons, or a small pager),
  - **task buttons** with icon and label. The active one has a 2 px red bottom border,
  - tray and modules,
  - the clock as `Thu 1 Oct 11:55`,
  - a show-desktop button and a session button.
- **Dock (bottom, 44 px):** centred launchers, 32 px icons, a red dot under running apps.
- **Launcher (application menu):** a popup from the menu button. Left: favourites, recent and categories. Right: the application list. Top: search (prefixes work). Bottom: lock, log out, shut down.
- **Notifications:** dark cards, 4 px radius, top right, a 3 px red bar on the left edge.
- **CONTROL (`classic`):** a popup from the tray: volume and brightness sliders, a plain list of toggles. The **settings manager** (TUNER) is an icon grid.
- **OSD:** a small rounded rectangle with an icon and a bar, centred.
- **Admin and floating panels:** standard windows. Section headers in red.
- **Lock:** black. A centred login box with a red focus ring. A server-console line below: `host — up 3 days`.

#### 16.9 Motion and ambience

- Snappy: 150 ms ease-out. Windows fade in over 120 ms.
- No ambience effects. Visualizer: `bars` in red.

#### 16.10 Native layer

| Token | Value |
|---|---|
| `border.width` | 1 |
| `border.active` | `#AB2B28` |
| `border.inactive` | `#2E2E2E` |
| `border.style` | `single` |
| `radius` | 4 |
| `gap.in` / `gap.out` | 4 / 8 |
| `shadow` | size 12, offset 0 / 3, `#00000099` |
| `blur` | none |
| `titlebar` | 26 px, bg `#121212`, text `#E6E6E6`, left-aligned |
| `buttons.layout` | right: minimise, maximise, close |
| `buttons.art` | 14 px flat glyphs. Close turns red on hover |
| `anim` | 120 ms, ease-out |
| `win.default` | floating |
| `win.placement` | `smart` |
| `focus.dim` | 0 |

**Exceptions:**

- **Hyprland:** use `hyprbars` for the title bar. Without it, windows are frameless and the title shows in the panel's task button. Fidelity: ✓ with the plugin.
- **Wayfire:** `decoration` gives the title bar natively (`title_height` 26, `font` set to the UI font). `rounded-corners` gives the 4 px radius and `wayfire-shadows` the shadow. The frame is one colour, so the title bar uses the dark `#121212` and the 1 px red accent line is drawn only with `revish-deco` `[verify]`. Fidelity: ✓.

#### 16.11 Toolkit and system

- **Scheme `ReviSH BLACK/RED`:** Window `#181818`, Base `#121212`, Text `#E6E6E6`, Highlight `#AB2B28`, HighlightedText `#FFFFFF`, Link `#E0443E`.
- **GTK:** dark, 4 px radius, 1 px borders, red focus ring.
- **Qt:** Kvantum or Fusion with the palette.
- **Icons:** Papirus-Dark (GPL) with red folders.
- **Cursor:** a black arrow with a white outline.
- **Terminal:** bg `#0A0A0A`, fg `#E6E6E6`, red cursor. ANSI red uses `#AB2B28` (bright `#E0443E`).
- **fish prompt:** `host:path $` with the host in red. `#` for root.
- **fastfetch (art currently missing):** Re-V0 supplies a logo for local use. The public repo ships original, generic art: a red-and-black block terminal glyph.
- **Login (Ly):** black and red.

#### 16.12 Settings knobs

*These knobs exist in Settings at all times, for every preset. This preset only sets their defaults (0.15).*

- `panel.density` (`compact`, `normal`)
- `taskbutton.labels` (`always`, `never`, `when-room`)
- `workspace.switcher` (`buttons`, `pager`)
- `dock.show`
- `accent.red` (`bsd`, `crimson`, `custom`)
- `menu.layout`
- `titlebar.align`
- `clock.format`
- `settings.grid`

#### 16.13 Acceptance

- [ ] The top panel shows the menu button, workspace switcher, labelled task buttons, tray and clock.
- [ ] The dock is at the bottom with a red dot for running apps.
- [ ] Red appears only as accent: active marks, focus rings, selection, a few headers.
- [ ] Red text uses `accent2` and passes 4.5 : 1.
- [ ] Title bars appear on Hyprland (with `hyprbars`) and on Wayfire.
- [ ] No light GTK or Qt dialog remains.

#### 16.14 Pitfalls

- It can turn into "a generic dark theme". The differences are the density, the panel structure and the restraint in red.
- Dark red text on black is unreadable. Use `accent2`.
- Third-party marks: the BSD mascot, FreeBSD logo, XFCE mouse.
- Default Adwaita or Breeze dialogs staying light.

---

## Preset 17 — NOIR (removed)

NOIR was taken out on 2026-12-03 (D24), after a rebuild as a night desk (D23). Its knobs went with it: the desk, the lamp, the blinds, the deco corners and double rule, the marquee. The centred clock with its fans stayed (MIDNIGHT uses it).

# Appendix A — Changes this file implies for `ReviSH SPEC.md`

### A.1 Platform: KWin and Plasma removed (D7)

| Spec section | Current text | Change |
|---|---|---|
| §1, §3 | Layered on top of KWin | Layered on **Hyprland** and **Wayfire**. ReviSH owns the session, and presents one desktop environment (0.14) |
| §3 Required | `kdotool` | Remove. Use `Quickshell.Hyprland` on Hyprland, and `Quickshell.Wayland.ToplevelManager` plus Wayfire IPC on Wayfire |
| §3 | `plasmashell` for wallpaper and desktop icons; `plasma-panels.py` | Remove. ReviSH draws wallpaper and desktop icons |
| §3 Recommended | `spectacle` | Replace with `grim` + `slurp` |
| §3 Known limits | "A layer-shell client cannot request KWin blur" | **Obsolete.** Use `BackgroundEffect` (0.5) |
| §3 Known limits | "A KWin script cannot start programs" | Obsolete |
| §4 Architecture | `kwin/gits-shortcuts` | Replace with `compositors/hyprland/` and `compositors/wayfire/` adapters, and `session/` start scripts |
| §4.1 | KDE input group (`kcminputrc`, `kxkbrc`, `kdeglobals`) | Replace with generated `input {}` (Hyprland) and the `[input]` and `[output:*]` sections of `wayfire.ini` (Wayfire) |
| §4.3 | Hotkeys pipeline (KWin script + D-Bus ping) | Replace with native `bind` (Hyprland) and the `command` plugin (Wayfire), both calling `qs ipc call` |
| §5.11 | Game mode: KWin effects off | Hyprland: batch-disable animation, blur, shadow, rounding. Wayfire: switch the `animate`, `blur` and shadow options off through IPC and restore them `[verify]` |
| §5.11 | Night light: KWin Night Color | `hyprsunset` or `wlsunset` |
| §5.12 | Lock screen | Own locker via `ext-session-lock` |
| §6.4 | Propagation targets (KDE colour scheme, alacritty, fish, fastfetch) | Replace the KDE scheme with Qt (`qt6ct`, Kvantum), GTK CSS, and an optional `kdeglobals` colour file |
| §8 | INPUT (KDE) | INPUT |
| §9.6 | Wallpaper → theme must restyle KDE apps | Becomes: must restyle running GTK and Qt apps. Define how running apps repaint (GTK settings reload, Qt restart or live palette) |
| §9.7 | Bare-Meta reliability, KWin script rename, `plasma-panels.py` | **Obsolete.** Close them |
| §9.7 | classic-unix (labwc) frozen | **Resolved:** the stacking compositor target is now **Wayfire** (D9). labwc is dropped |
| §10 | Installer, uninstaller | Installer for two compositors (Hyprland, Wayfire). The uninstaller removes session files, generated configs and the marked block in `wayfire.ini` |
| §11 | AERO blur question | **Answered:** reachable on Hyprland. See 0.5 |

### A.2 Presets

| Spec section | Change |
|---|---|
| §6.2 | 17 → **16** presets. Remove CDE. Update the OCCULT line to "archive of dread: places, scroll, Insight, Strain" |
| §9.1 | Remove the "CDE 86 px" example from the clock-scaling goal |
| §9.2 | Replace with Preset 15 (OCCULT) |
| §9.3 | Replace with Preset 6 (AERO). The blur risk is resolved |
| §9.4 | **Delete** (CDE) |
| §9.5 | Remove CDE from the fastfetch table. Add OCCULT, BLACK/RED BSD and PORCELAIN art requirements from their sections. WINDOWS 3.1 needs new art (Preset 13) |
| §5.1, §6.1 | Retire `cdeFrontPanel`, `barStyle: frontpanel`, `CdePanel.qml` |
| MAXIMALIST | Add the regression-guard rule (Preset 1) |

### A.3 New axis values

| Axis | New value | Used by | Closest existing |
|---|---|---|---|
| `surfaceStyle` | `cell` | MS-DOS | `flat` |
| `surfaceStyle` sub-mode | register: `chrome`, `menu`, `document` | OCCULT | `relic` |
| `barStyle` | `menubar` | PORCELAIN | `plasma` |
| `barStyle` | `ledger` | OCCULT | `hud` |
| `barStyle` | `none` | NEXTSTEP | `workbench` |
| `dockStyle` | `iconrow` | WINDOWS 3.1 | `none` |
| `launcherStyle` | `menu-numbered` | IBM 3270 | `compact` |
| `launcherStyle` | `menu-list` | OCCULT | `compact` |
| `notificationStyle` | `balloon` | AERO | `toast` |
| `notificationStyle` | `banner` (tiers) | OCCULT | `toast` |
| `controlStyle` | `status-screen` | OCCULT | `classic` |
| `meterStyle` | `smooth` | AERO, PORCELAIN, AURORA GLASS, GRAPHITE FLOW, POLAR LIGHT | `blocks` or `nerd` |
| `meterStyle` | `hairline` | OCCULT | `blocks` |
| `iconStyle` | `sigil` | OCCULT | `mono` |
| `windowLayout` | `scroll` | OCCULT | n/a |
| `vocabulary` | `ritual`, `mixed`, `plain` | OCCULT | n/a |

Also rename: bar style `plasma` → `floating-panel`, launcher style `plasma` → `start-menu`, `plasma-fullscreen` → `fullscreen-grid` (0.10).

### A.4 New components and services

| Item | Used by |
|---|---|
| Backend adapters (Hyprland, Wayfire) and session start scripts | all |
| Settings registry (`Settings.schema`), parts model, "My changes", Safe apply, first-run welcome, `selfcheck.sh`, keybinding cheat sheet (0.14, 0.15) | all |
| Wallpaper layer, desktop-icon layer, own locker, own polkit agent (or a standalone one) | all, especially NEXTSTEP, WINDOWS 3.1, AMIGA |
| `BackgroundEffect` wrapper with underlay fallback | glass presets |
| `GlassSurface`, `GlossButton`, `Orb`, `GlowIcon`, `Balloon` | AERO, then other glass presets |
| Bevel primitive (raised, sunken, depth) and a cell-grid layout helper | NEXTSTEP, WINDOWS 3.1, AMIGA, MS-DOS, IBM 3270 |
| Register-aware `relic` surface, `VignetteLayer`, `GritLayer`, `FogLayer`, `ParchmentPane`, `Banner`, `HoldButton`, `MenuList`, `Sigil` generator | OCCULT |
| Insight service, Strain service, dream-fade overlay | OCCULT |
| One popup placement helper (§9.1) | all |

### A.5 New optional dependencies

All must degrade gracefully (P10).

| Dependency | For | If missing |
|---|---|---|
| `hyprbars`, `borders-plus-plus` (Hyprland plugins, via `hyprpm`) | Title bars and double borders in retro presets | Plain border, title in the shell |
| `rounded-corners`, `wayfire-shadows` (third-party Wayfire plugins) | Radius and shadow on Wayfire | Square, no shadow |
| `revish-deco` (optional custom Wayfire plugin, Appendix B #16) | Gradient title bars, button art, double and bevel borders, dim-inactive on Wayfire | Stock `decoration`: one-colour frame, stock buttons |
| `simple-tile` (stock Wayfire plugin) | Optional tiling on Wayfire | Floating only |
| `qt6ct`, Kvantum | Qt theming | Fusion with a palette |
| `hypridle` or `swayidle`, `hyprsunset` or `wlsunset`, `kanshi` | Idle, night light, monitors | The feature dims and says what is missing |
| `grim`, `slurp`, `wl-clipboard` | Screenshots | Capture disabled |
| Fonts (OFL unless noted): Inter, Selawik, Open Sans, Manrope, Rajdhani, Orbitron, Fira Code, IBM Plex, EB Garamond, Cormorant, IM Fell, Grenze Gotisch, Departure Mono, Terminus, JetBrains Mono, Inconsolata, TeX Gyre (GUST), Unscii (public domain), Px437 (CC BY-SA), IBM 3270 font `[licence?]` | Presets | Fallback fonts named in each preset |

### A.6 One desktop environment and Settings (D10, D11)

| Spec section | Change |
|---|---|
| §2 (principles) | Add **P11 One desktop.** ReviSH presents one environment with the contract in 0.14. Add a note to **P2** that a preset is built from eight swappable parts (0.15) and to **P3** that a theme pack is the *Palette* part only. Reinforce **P4**: every knob of every preset is always present in Settings; a preset only sets defaults |
| §5 | Add components the contract needs: system menu (CONTROL), settings app (TUNER), first-run welcome, keybinding cheat sheet, Safe apply countdown, "My changes" page |
| §8 (TUNER) | Rename the group list: LOOK · BAR · DOCK · THEMES · WORKSPACES · WALLPAPER · COLORS · TYPE · AMBIENCE · BEHAVIOUR · CONTROL · LOCK · CAPTURE · **INPUT** · **MONITORS** · **KEYS** · **APPS** · PATHS · GLOAM · PRESETS · **PARTS** · **MY CHANGES**. SHORTCUTS becomes KEYS. Add a search box |
| §8 | Add the schema fields from 0.15 to `Settings.schema` (id, group, label, type, default per preset, range, slot, appliesTo, requires, restart, risky, expert, introducedBy) |
| §9 (all) | Every preset knob added by a rework is registered in the same change as its code (rule 6 in 0.9). No component may read the preset name (rule 12 in 0.9) |
| §10 | The installer runs `selfcheck.sh` and the first-run welcome lists what is missing |

---

# Appendix B — Open questions

Each question has a recommended default so work can continue.

| # | Question | Recommended default |
|---|---|---|
| 1 | Does "KDE is off the table" allow KDE apps (Dolphin, Kate) as ordinary Qt apps? | Yes. No Plasma, no KWin |
| 2 | Public display names for trademarked presets (Windows, MS-DOS, IBM, NeXTSTEP, Amiga, Aero, BSD)? | **Decided (D17b):** FRUTIGER, VGA BLUE, MAINFRAME GREEN, SLAB WORKSPACE, PROGMAN, DRAWERS, BLACK/RED |
| 3 | The current MAXIMALIST look exists only in the KWin session. | **Dropped (D18):** the KWin look is irrelevant |
| 4 | Minimum Hyprland version? | The newest stable. It must have `ext-background-effect-v1` (≥ 0.52.1). The scrolling layout is native in recent releases `[verify]` |
| 5 | Is a plugin dependency acceptable (`hyprbars`, `borders-plus-plus` on Hyprland; `rounded-corners`, `wayfire-shadows` on Wayfire)? | Optional, with fallbacks. Pin with `hyprpm` and with a pinned Wayfire build |
| 6 | How should Wayfire blur shell surfaces? Installed 0.11.0 does not advertise `ext-background-effect-v1`, and a tested `blur_by_default` layer-shell matcher had no effect. | Find and verify another compositor method; otherwise use an underlay fallback. Keep real window blur through the stock plugin separate from this question |
| 7 | Do you want a graphical login (greetd + quickshell) for the glass presets? | Later, optional. Ly stays the default |
| 8 | AMIGA default palette: 3.x grey with orange selection (this file), or 1.3 blue and orange? | 3.x grey with orange selection, and 1.3 as a variant |
| 9 | WINDOWS 3.1 desktop colour: `#C0C0C0` or `#808080`? | `#C0C0C0`, check against a real screenshot |
| 10 | OCCULT: is `mixed` the right default vocabulary? Is hold `Meta+I` the right Insight key? Keep the body sigil in Vitals? | `mixed`, `Meta+I`, yes |
| 11 | OCCULT: scroll layout on by default on Hyprland? | Yes, with `scroll.layout.on` to turn it off |
| 12 | Desktop-icon layer: how much of a file manager is it? | Volumes, home, trash, pinned launchers, drag to arrange. Nothing more |
| 13 | Do the shell apps DRAGNET, GLOAM, GRINDER need per-preset theming beyond the palette? | Palette only, until the presets are stable |
| 14 | Should the internal codename `gits-unix` become `revish` before release (spec §11)? | Yes, before the first public commit |
| 15 | Minimum Wayfire version? | **0.11** (IPC view properties, ext-foreign-toplevel-list). It is described as the last release before 1.0, so pin it and expect an ABI change at 1.0 |
| 16 | Build the custom `revish-deco` Wayfire plugin (C++)? It adds gradient title bars, SVG buttons, double and bevel borders and dim-inactive. | **Go, after the token pipeline works on stock Wayfire.** Stock presets must still work without it. The 0.12 index shows both outcomes |
| 17 | Build a `revish-scroll` Wayfire plugin so OCCULT's Scroll works on Wayfire? | **No-go for now.** Use the fallback ladder in 15.8. Revisit after OCCULT is done on Hyprland |
| 18 | Wayfire workspaces are an unnamed viewport grid. Is it fine that the shell keeps the names (OCCULT places, bar labels) and maps them to viewports? | Yes. Names live in `settings.json`. Grid default 3 × 3 |
| 19 | Wayfire has no include mechanism for `wayfire.ini` `[verify]`. May the adapter own a **marked block** inside the file? | Yes. Never touch lines outside the block. Back up the file on first run |
| 20 | Settings (0.15): should the eight "parts" slots be exposed in the TUNER as a PARTS page? | Yes. Presets stay the front door; PARTS and "My changes" are one click away |
| 21 | Settings: should "Show expert options" be off by default? | Yes. Expert knobs are collapsed, never absent |

---

*End of file.*
