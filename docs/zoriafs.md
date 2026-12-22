# ZORIA · the desktop filesystem and the `zoria` command

*Moved out of the README. Back to [the README](../README.md).*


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

## STYX ports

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

## The menu and your rules

The menu for a file, a link or a text (notifications, the launcher, the clipboard's history) asks these rules what each verb
would do. A rule with a verb of your own is one more entry; `-> none` takes one away:

```
kind=text  match=.*   verb=translate  -> port:words
kind=url   match=.*   verb=download   -> none
```

Verbs added on 2026-12-22, and what they do: `show` (`index:show`, the file in its folder), `task` (`strata:task`), `note`
(`scribe:note`), `remind` (`hourglass:remind`), `search` (`trawl:search`) and `clip` for a file's path. A rules file that does
not name them has ZORIA's own rules for them. They work from a script too; `--extra` says when to remind:

```sh
zoria styx --verb task "return the keys friday 14:30"
zoria styx --verb remind --extra 25m "the tea"
```

The menu itself reads the text through `zoria-helper styx`, on its standard input: nothing is written to the mount or to
`styx.log` until an entry that goes to a port is chosen.

## Reads that wait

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

## Audio, timers and downloads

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

## Clipboard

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

## In rc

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

## Updating the CLI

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

## Desktop filesystem over 9P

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


## Desktop shortcuts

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
So does **Download with SIPHON** in the launcher: paste a link and press Enter.
For a file, a magnet link or a film's page it is the first row; for any other
page the browser is first and SIPHON second. To choose a mode or a fragment
before anything starts, use SIPHON's own window or INDEX: there, copy one HTTP(S)
link and press Ctrl+Shift+V, or right-click empty space in a folder and choose
**Open in SIPHON…**. You can also paste the link in the path bar (Ctrl+L)
and press Enter. INDEX's commands prefill the form without starting a download.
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

## WIRES

**PATCHBAY** (`:patchbay` in the launcher) is WIRES with cables instead of JSON: pull one from what happens to what is
to be done. Its cables are kept in `~/.config/zoria/cables.json` and work after every login, beside the session rules
below. `wires/status` lists the session rules only.

Session rules also know `job` and `download` (`done`, `failed`), `build` (`ended`) and `shot` (`text`), and `focus`
with a `key`, the application in front. The shell reports those moments only while a patchbay cable listens to them.
Their actions may be `ctl` (`notify TEXT`, `preset NAME`, `lock`) and `nox/ask`; these are refused by `run` and `test`,
which go over 9P.

[Example rules](../examples/wires.json) open SCRIBE on entering workspace 2 and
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
