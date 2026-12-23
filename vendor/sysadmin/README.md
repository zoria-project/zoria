# SYSADMIN

The whole machine in one window: what runs and what it costs, the services, disks, containers, the network, packages and
heat, with every command shown as it is given. (A working name.)

- **Processes as tasks.** A program with its windows and all it started is one line, with a name you know and its
  processor, memory, disk and graphics use, and the last minute. Open it to see its processes. What your session stands
  on is marked and cannot be ended here.
- **Nine sections**, each with what it says right now: overview, system, processes, storage, compute, network, users,
  packages, hardware. Forty-odd tables with what can be done to the picked line on F1 to F12.
- **The left column** is never empty: cores, heat and fans, what programs wait for, what is broken, open ports, the
  journal as it is written.
- **LOG and SHELL.** Every action runs in the LOG, in sight: the command, its answer, how it ended. `sudo` asks for the
  password there. The SHELL is yours.

What takes something away asks once more, and the question belongs to the thing it was asked about, not to its line.

## Keys

`1`-`9` section, `Tab` and `Shift+Tab` view, arrows select, `→` opens a group, `F1`-`F12` do something to the picked line,
`Alt+1`-`Alt+9` to the whole view, `Alt+L` LOG, `Alt+S` SHELL, `Alt+P` back to the panel, `Ctrl+F` or `/` filter, `Ctrl+R`
read again (with your password where root is needed), `Esc` puts the window away.

Put away, it goes on: a command in the LOG is not cut short, and the last hour is counted once a minute.
`sysadmin --quit` ends it, `sysadmin --run COMMAND` types a command into your SHELL (never into a program that runs there).

## What it cannot know

- How much a single program sends over the network: that needs root. It shows the number of open connections.
- That a window has stopped answering: Wayland compositors do not tell. "What hangs?" lists what is paused, stuck on a
  disk or ended and never collected.
- Which window belongs to which program, outside Wayfire and Hyprland: there the programs are told apart by name.

## Build

    ./build.sh          # needs Qt 6 (base, svg) and libvterm
    ./install.sh        # for one user, without root
    sh tests/test_sysadmin.sh
    python3 tests/windows.py bin/sysadmin        # among real windows, in a headless Wayfire of its own

MPL-2.0.
