# STRATA

*Stacked Timeline of Recorded Activity, Through the Ages*: a day journal. One window shows what a day was made of: which
applications were in front and for how long, what played, what the calendar held, what there was to do, and your own
words for it. The month beside it is shaded by the time you spent at the computer.

STRATA shows a record; it does not make one. A desktop keeps it ([ZORIA](https://github.com/zoria-project/zoria) does)
in the files below, and any program may write them. Without a desktop the checklist, the habits and your words still
work; the hours stay empty. Nothing leaves the computer.

## Build

Qt 6 (Widgets, DBus), a C++20 compiler, `pkg-config`.

```sh
./build.sh              # bin/strata
./install.sh            # for one user: ~/.local/bin, the menu entry, the icon
```

## Use

```sh
strata                  # today
strata 2026-12-21       # that day
strata --toggle         # for a shortcut or a button (--show, --hide)
strata --state          # the day it shows, as JSON
```

A time at the end of a task sets its reminder: `call the bank 14:30`. The bell takes a time or `+15`. Drop a file on a task
to tie the two together. The reminders are announced by the desktop that keeps the record.

Alt+← and Alt+→ turn the pages, Esc closes. In the checklist: Space ticks, R sets a reminder, O opens the file, Del
takes the row off.

## The files

`$XDG_STATE_HOME/zoria/strata/YYYY-MM-DD.json`: `apps` (`a` the application, `s` and `e` the seconds since midnight), `music` (`t`, `s`,
`e`), `notes` (`n`, `s`). `duties.json` beside them has the tasks and the habits. Your words are plain Markdown, one file a day, in
`~/Documents/Journal` (or `$ZORIA_JOURNAL_DIR`). A file STRATA cannot read is never written over.

Tests: `python3 tests/test_strata.py`. Licence: MPL-2.0.
