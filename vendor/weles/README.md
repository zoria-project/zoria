# Weles

<img src="packaging/weles.svg" width="96" alt="Weles: a hooded figure between two serpent braces">

A native text and code editor for Linux, in Qt 6: language servers, git, a debugger, Vi mode, a terminal beneath the
code, an assistant that can run on local models, and a terminal dashboard (`weles --tui`) that shares the same
document, Vi engine and diagnostics. Fast to start, no Electron, no telemetry.

![Weles: a short C file typed out](docs/weles.gif)

Weles started as the editor of [ZORIA](https://github.com/zoria-project/zoria), a desktop shell, and works on any
desktop. Inside ZORIA it gains the desktop's live palette, STYX (a selection routed to the desktop's programs) and its
windows served as files; on its own it is the editor alone and sends nothing anywhere.

## Build and install

Needs Qt 6 (Widgets, Network) and ncurses. Optional at build time: libvterm 0.3 (a real terminal panel) and KDE's
syntax-highlighting (KF6 definitions). On Arch:

```sh
sudo pacman -S --needed qt6-base ncurses libvterm syntax-highlighting
./build.sh                 # bin/weles
./install.sh               # ~/.local/bin/weles, its menu entry and icon; --uninstall takes them away
```

Or as a package: `packaging/PKGBUILD` (`makepkg -si` in `packaging/`).

At run time, install what you want it to use: `clangd` (C/C++ diagnostics, definitions, completion) or any other
language server, `gdb` (debugging), `git`, `secret-tool` (saved keys and sign-ins), Alacritty (TUI apps and the external
terminal).

## Use

`weles [FILE ...]` opens the editor, `weles --tui [--vi] [FILE | DIRECTORY]` the terminal dashboard. Use `--` before
a file name that starts with a dash. A new path becomes a file only on save. Weles opens local UTF-8 files up to
16 MiB.

Settings live in `~/.config/weles/weles.conf`, JSON themes in `~/.config/weles/themes`, scriptable shortcuts in
`~/.config/weles/keys.json`.

**Themes.** Ctrl+K then Ctrl+T (Settings → Theme) picks one of 13 built-in themes or follows the desktop. Each row
previews the background, text and accent. Settings → Syntax Theme chooses the highlighting on its own.
[Six of them](docs/themes.png).

**Preferences** (Ctrl+,) are six searchable pages: Editor & Formatting, Appearance, Workspace, Assistant, Accounts &
TUI Apps, and Keyboard Shortcuts. The welcome nickname and the GitHub username for the commit calendar live under
Workspace; the nickname changes only the greeting.

**Language servers.** Opening C/C++ starts clangd with background indexing and project configuration off; a project's
compilation database still supplies the flags. The editor works without any language server.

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
| Ctrl+Shift+G | Local changes and the latest 100 commits; Enter opens a diff, Enter on a diff line jumps there |
| Ctrl+Space, F12 | Complete, or follow a definition |
| Shift+F12 | Find references; type a path or line number to filter |
| F2 | Rename a symbol and review the changes in the affected tabs |
| Ctrl+Shift+Space | Call signature, with the active parameter underlined |
| Ctrl+. | A text-only code action for the cursor or selection |
| Ctrl+Enter on a selection | Open a selected file (`path:line` too) or link |
| F5 | Debug with GDB |
| Ctrl+K, Ctrl+V | Weles's own Vi mode |

For edits across files Weles asks first, opens the affected files in tabs and leaves them unsaved, to review and save
or undo in each.

**The sidebar** (on the right) holds Files, TODO and Commits. In TODO, type a task and press Enter; check it off,
double-click to edit, Delete removes it. The list is kept per project. Click the path below the tabs to reveal the
file, or the symbol to jump within the document. F10 opens the main menu.

**The terminal.** Built with libvterm 0.3 or newer, a terminal sits beneath the code: the first toggle starts `$SHELL`
in the project folder; hiding it keeps the session. Ctrl+Shift+C copies, Ctrl+Shift+V pastes. Without libvterm the
button starts an external terminal.

**Debugging** uses GDB. Build your program with debug symbols, press F5, pick the executable and its arguments. With
libvterm the debugger has its own tab. From a terminal, `weles --debug ./program arg` opens the GDB console and
`weles --tui --debug ./program arg` its source view. GDB init files, auto-loading and debuginfod are off for these
sessions; Weles never builds or runs the target by itself.

**Terminal mode** (`weles --tui`): with no file, a dashboard with the greeting, the contribution calendar, streaks and
recent projects. 1–9 opens a recent item, N or O a path, D browses a folder, P searches the project, T cycles themes,
V toggles Vi. F1 is the dashboard, Esc resumes editing, Ctrl+P finds a file, Ctrl+S writes, Ctrl+F searches, F2
toggles Vi, F3 cycles palettes, Ctrl+Q exits (twice to discard edits). Vi knows `:w`, `:q`, `:q!`, `:wq` and line
numbers. Saving refuses conflicting changes on disk.

**The assistant** (Ctrl+K then Ctrl+A): Ollama, Claude, Codex CLI, OpenAI or Gemini, picked in the model picker. Check
the provider and the file context before you send code. For local inference choose Ollama; Weles refuses HTTP
redirects on Ollama requests. Keys are kept with `secret-tool` (or come from `OPENAI_API_KEY`, `WELES_GEMINI_FREE_KEY`,
`WELES_GEMINI_PAID_KEY`; the environment wins). At the end of a line, Ctrl+K then Ctrl+J previews a completion in grey
(Tab accepts, Esc discards); select code and press Ctrl+K then Ctrl+I to rewrite it, compared side by side before
anything is replaced. Nothing is sent while you type.

**Accounts** (GitHub.com, GitLab.com) use device authorization: register a public OAuth app with device authorization
and enter its client ID, or set `WELES_GITHUB_CLIENT_ID` / `WELES_GITLAB_CLIENT_ID`. Only profile access is asked
for. Git push and pull keep your own Git setup.

**TUI apps** open in their own Alacritty windows with their own app IDs: Settings → Accounts & TUI Apps, or

```sh
weles --tui-app weles
weles --tui-app add "System monitor" --icon utilities-system-monitor btop
weles --tui-app list
weles --tui-app remove "System monitor"
```

Entries go to `~/.local/share/applications`; arguments go straight to the program, with no shell.

**JSON themes.** Settings → New JSON Theme copies your palette into `~/.config/weles/themes` and opens it; pause
typing for 250 ms to preview it, save to keep it.

```json
{
  "name": "Moss",
  "extends": "graphite",
  "bg": "#18211e",
  "accent": "#9de2b6",
  "diagnostics": {"error": "#ff807b", "warning": "#ffd589"}
}
```

Only `name` is required. `extends` names a built-in theme; `dark` (boolean), `syntax` (a KF6 theme name) and any of
`bg`, `chrome`, `raised`, `fg`, `dim`, `faint`, `line`, `rule`, `accent`, `onAccent`, `critical`, `amber` (six-digit
hex) may follow; `diagnostics` takes `error`, `warning`, `info` and `hint`. Up to 64 KiB. An invalid draft keeps the
previous preview.

**Scriptable shortcuts.** Settings → Edit Shortcuts creates `~/.config/weles/keys.json` with examples; each save
applies at once.

```json
{ "bindings": [
  { "key": "Ctrl+Alt+T", "command": "Toggle Terminal" },
  { "key": "", "command": "Duplicate Line" },
  { "key": "Ctrl+K, Ctrl+S", "name": "Save and Close", "commands": ["Save", "Close Tab"] },
  { "key": "Ctrl+Alt+S", "name": "Unique Lines", "run": ["sort", "-u"], "input": "selection", "output": "replace" },
  { "key": "Ctrl+Alt+M", "name": "Make", "run": "make -C {root}" }
] }
```

`command` gives a key to any command by its palette name (an empty key takes its own away); `commands` runs a
sequence; `run` starts a program (a list, or one string split like a command line; no shell, so use
`["sh", "-c", "…"]` for one). Arguments may hold `{file}`, `{dir}`, `{root}`, `{line}`, `{column}`, `{selection}`
and `{language}`, also in `WELES_FILE`, `WELES_DIR` and so on. `input`: `none`, `selection` or `file`. `output`:
`message`, `replace`, `insert`, `new`, `commands` or `none`. A program runs in the project folder and is stopped after
`timeout` seconds (60). A replacement is one undo step.

## Tests

```sh
sh tests/test_weles.sh        # the editor, against a real clangd, offscreen
sh tests/test_weles_vi.sh     # the Vi engine
python3 tests/test_weles_tui.py
```

They run offscreen with a home of their own: nothing opens on your desktop and nothing of yours is read.

## Licence

MPL-2.0 (`LICENSE`).
