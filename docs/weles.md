# Weles · native code editor

*Weles inside ZORIA. Weles is a project of its own since 2026-12-19,
[zoria-project/weles](https://github.com/zoria-project/weles), kept in `vendor/weles` (`scripts/vendor-weles.sh`);
its own README describes the editor on any desktop. Back to [the README](../README.md).*


Weles was called MIN until December 2026. Run `weles [FILE ...]` for the GUI or
`weles --tui` for the terminal dashboard; `min` still starts the same program.
The installer and live update link `~/.local/bin/weles` and `~/.local/bin/min`
to the editor without overwriting existing commands there. Keep that directory in
PATH. From a checkout, run `sh scripts/build-apps.sh --only weles` (it builds from `~/Projects/weles` when that is
there, else from `vendor/weles`), then
`bin/weles --help`. `zoria weles`, `zoria edit` and `zoria min` all open it.
Settings live in `~/.config/zoria/weles.conf`. On its first start Weles copies
what MIN saved (theme, session, tasks), the assistant key and keyring entries. Use `--` before
a filename starting with a dash.
Weles keeps a copy of unsaved changes in `~/.local/state/zoria/weles-recovery`
(readable by you alone) and removes it on save or close. After a crash or a power
cut the next start offers to restore them, review them against the disk, or wait.
Restored files open as unsaved. File → Recover Unsaved Changes… asks again.
Settings can turn the copies off. `weles --tui` keeps them too, and says when some
are waiting. Restore them in the window.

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
[Preview six Weles themes](min-themes.png).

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
switch automatically. When you switch providers during a conversation, Weles asks
whether to take it along (all of it, files included) or start a new chat.

When an answer does not come (declined, empty, an error, a silent server, Stop),
the conversation goes on. The question returns to the box, ready to send again.
If part of the answer had arrived, both stay, and you can ask it to go on. A
declined answer is dropped. Weles gives up after 10 minutes without a byte, 30
for a local model.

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

**Changes light up.** What an undo, a redo, a replace, a paste, a format
or an applied fix changed is lit for 0.6 s; a thin red line marks where lines went
away. Typing never lights anything. A thick bar beside a line number means the line
is not saved yet, and the count stands beside the path above the text. A thin
mark shows what differs from Git's last commit.

**Commit** without leaving the editor. In the Commits tab (Ctrl+Shift+G) write what
changed, tick the files, press Commit or Ctrl+Enter. Ticking a file stages it, as
`git add` does, so a terminal shows the same. Click the thin mark beside a changed
line to see what was there. From that card you can put the old lines back, or take
just that place into the commit or out of it. Weles never pushes. Your hooks and commit
signing run as usual, and when Git refuses, its reason is shown and your message
stays. If a ticked file has unsaved text, Weles asks first.

**Replace in Folder** (Ctrl+Shift+H) lists every place with its old and new text.
Untick a place, or a whole file. Nothing changes until you press Replace. Files that
are not open are written at once; open ones change in their tabs and wait for you
to save. A file that no longer matches the list is left alone and named. Take it back undoes the
whole replace, except in files changed since; it is kept until the next replace or
until Weles closes. Binary files, files over 4 MiB, links, hidden folders and build
folders are not searched. The list stops at 5,000 places.

**Run** (Ctrl+F5, or Run at the top) saves the file and runs it in the panel below:
Python, C, C++, shell, JavaScript, Go, Rust, Lua, Perl, Ruby, PHP, Java, Zig, R, fish, and any
script whose first line names its program. C and C++ files are built on their own,
with warnings on, in a temporary folder; nothing is written beside the source. In a
Cargo project `cargo run` runs instead. The program runs with your rights, as from a
terminal. Shift+F5 stops it. This needs the build with libvterm.

**Errors in plain words.** For Python, C and C++, common errors from a run or from
the language server come with a sentence on what is wrong, a short reason, the
original message, and a button when the fix is certain (a missing colon, semicolon,
import). The words are built in: no network, no model. An error Weles has no words
for is shown as it came.

**Hints and first steps.** The status bar can name the shortcut for what you have
just done, one at a time. A hint is gone for good after you use its shortcut three
times, or after it was shown twelve times. Help → First Steps opens a small practice
file with a mistake in it and five steps: run, fix, change many lines, undo, save. The
file is kept in `~/.local/share/zoria/weles/practice`; starting over renames an
edited one. One switch in Settings → Editor & Formatting turns both off.

**Many cursors.** Ctrl+D selects the word, then adds its next place each time you press
it; Ctrl+Shift+L takes every place in the file. Ctrl+Alt+Down and Ctrl+Alt+Up add a
cursor on the next line, Alt+click anywhere. What you type, delete or paste goes to all
of them, and one Ctrl+Z takes a typed word back everywhere. When you paste as many lines
as there are cursors, each gets one. The first cursor is bright, the others have the
accent colour; Esc keeps the first. Suggestions do not open while there are more, and Vi
mode has one cursor. There can be 2,000.

**Two files side by side.** Ctrl+\, or the icon at the end of the tabs, shows the file
on the other side too; a tab pulled down into the other half of the editor moves there.
Each side has its own tabs, and the blue line on top of a tab marks the side you type
in. Drag the border to change the widths, double-click it for halves. There are two
sides at most. The same file on both is one text: a change shows at once in both, Undo
and saving are shared, the cursor and the place are not. The × at the end of the right
side's tabs moves them all to the left. The sides come back with the session.

**Folding.** The arrow beside a line number folds the block that begins there to one
line, `{ ⋯ 6 lines }`; it shows when the pointer is over the margin. Ctrl+Shift+[ folds
the block the cursor is in, pressed again the one around it, and Ctrl+Shift+] opens it.
Ctrl+K, Ctrl+0 folds every block, Ctrl+K, Ctrl+9 opens them all. The brackets say where
a block is, in Python, YAML and plain text the indentation; no language server is
needed. A change, an unsaved line or an error inside is marked on the folded line.
Searching, a jump or an edit that reaches into a block opens it. Folds come back with
the file unless it changed meanwhile, and each side has its own. In Vi mode: za, zc, zo,
zM and zR.

**The whole file on the scroll bar.** When a file is longer than the window, its scroll
bar shows where things are: on the left what changed since the last commit (blue), what
is new (green) and what is not saved (yellow), on the right what a search found, right
across errors and warnings, and a thin line for the cursor. Click a mark to go there,
drag the handle to scroll; what is in a folded block is marked at the line left of it.
View → Marks on the Scroll Bar turns them off.

**The function at the top.** View → Function at the Top, off to begin with: once the
line a block begins with has gone out of sight, it stays at the top with its number,
three of them at most (the function and the two nearest blocks). Click one to go
there, Back returns. A low or narrow window has none.

**Who wrote the line.** Ctrl+K, Ctrl+B says after the line the cursor is on who last
changed it, when, and with what commit message; the same keys turn it off. Click the
note, or choose View → Commit of This Line…, for the date, the size of the commit, its
changes and its hash. A line that differs from the last commit is "Not committed yet".
Weles asks the Git repository on this computer, one line at a time.

**A project's own rules.** Weles reads the `.editorconfig` files above a file
([editorconfig.org](https://editorconfig.org)); there is nothing to turn on. They set
the indentation, the width of a tab, the ruler (`max_line_length`) and, when you save,
the line ends, the UTF-8 mark, trailing spaces and the last newline. Opening a file
changes nothing in it. Point at the indentation or the line end in the status bar to see
which file set it. A project's rules come before your settings and before a writing convention: a
convention that indents another way is not used in that file. Three things differ from
the standard: with tabs, one step is always one tab; `insert_final_newline = false` adds
no newline but removes none; and Weles writes only UTF-8, with LF or CRLF. If the
project asks for `latin1` or UTF-16, it tells you when you save.

**Writing conventions** help you learn to write a language the way a project does.
Choose one under Edit → Writing Convention…, or per language in Settings:

| Language | Convention | Format Document uses |
| --- | --- | --- |
| C | OpenBSD style(9), Linux kernel coding style, GNU Coding Standards | clang-format |
| C++ | LLVM Coding Standards | clang-format |
| Python | PEP 8 | black |
| Shell | Google Shell Style Guide | shfmt |
| Go | gofmt and Go Code Review Comments | gofmt |
| Rust | Rust Style Guide | rustfmt |
| JavaScript | Google JavaScript Style Guide | clang-format |

Indentation and the ruler follow the convention. What it does otherwise is
underlined with dots and listed under Problems, with the reason. Where the change is
mechanical, a button makes it there or everywhere in the file. The status bar shows how many
places are left. A `.h` file follows C's convention unless C++ has one. Weles checks
the rules that can be read off the text, not the whole guide, and leaves files
over 20,000 lines alone. Without the formatter the notes still work.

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
auto-loading and debuginfod for these sessions. The debugger does not build
the target for you.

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
| Ctrl+F5, Shift+F5 | Run this file, stop it |
| Ctrl+Shift+P, Ctrl+P | Command palette, project file finder |
| Ctrl+B, Ctrl+J | Toggle sidebar, toggle bottom panel |
| Ctrl+Shift+O | Jump to a symbol in this file |
| Ctrl+D, Ctrl+Shift+L | Add the next place of the word or selection, add all of them |
| Ctrl+Alt+Down, Ctrl+Alt+Up, Alt+click | Add a cursor below, above, anywhere |
| Ctrl+\ | Show the file on the other side too |
| Ctrl+K, Ctrl+W | Work on the other side |
| Ctrl+Shift+[, Ctrl+Shift+] | Fold the block, open it |
| Ctrl+K, Ctrl+0 and Ctrl+K, Ctrl+9 | Fold every block, open them all |
| Ctrl+K, Ctrl+B | Say who wrote the line, or stop |
| Ctrl+Alt+C | Copy the absolute file path and line |
| Ctrl+backtick, Ctrl+Alt+T | Toggle the terminal below the code |
| Ctrl+Shift+T | Write a project task or browse TODO, FIXME and HACK comments |
| Ctrl+Shift+F, Ctrl+Shift+H | Find in the folder, replace in the folder |
| Ctrl+Shift+G | Commit, and browse local changes and the latest 100 commits. Enter opens a diff or a new file. Enter or double-click on a diff line jumps to that line in the working tree |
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

## Two builds

`scripts/build-apps.sh --only weles` builds two programs from the same source:

- `bin/zoria-weles` (`weles`) is the desktop's editor, built with
  `WELES_ZORIA`. It has STYX, the ZORIA menu and panel, and windows as files.
  It needs `fuse3`.
- `bin/weles-plain` is the editor alone, for any desktop. It has no STYX, no
  ZORIA menu and no file server. Ctrl+Enter opens a selected file or link and
  sends nothing anywhere. The rest of the editor is the same: language
  servers, Vi mode, the assistant, the terminal and git.

## Windows as files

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
