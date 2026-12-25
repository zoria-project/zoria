# SYSADMIN

The whole machine in one window: what runs and what it costs, the services, disks, containers, the network, packages and
heat, with every command shown as it is given.

- **Processes as tasks.** A program with its windows and all it started is one line, with a name you know and its
  processor, memory, disk and graphics use, and the last minute. Open it to see its processes. What your session stands
  on is marked and cannot be ended here.
- **Nine sections**, each with what it says right now: overview, system, processes, storage, compute, network, users,
  packages, hardware. Forty-odd tables with what can be done to the picked line on F1 to F12.
- **The left column** is never empty: cores, heat and fans, what programs wait for, what is broken, open ports, the
  journal (or the system logger's file) as it is written.
- **AI models and how they run.** The models on the disk, with what each needs. For the picked one: how much it keeps in mind
  and what that costs in memory, the backend, which card or how it is shared between two, how many layers go to the cards,
  the port, whether it starts with the session and lets the memory go when at rest. The command is shown as it will be given.
  It sets up `llama-server` itself, so every program that speaks to one (NOX, Hermeticus, any other) finds the model there.
  A file you wrote by hand is copied aside before the first change.
- **LLAMA SETUP** installs llama.cpp and its backends, or takes a build of your own, and shows its cards, service and log.
- **LOG and SHELL.** Every action runs in the LOG, in sight: the command, its answer, how it ended. `sudo` asks for the
  password there. The SHELL is yours.

What takes something away asks once more, and the question belongs to the thing it was asked about, not to its line.

## Keys

`1`-`9` section, `Tab` and `Shift+Tab` view, arrows select, `→` opens a group, `F1`-`F12` do something to the picked line,
`Alt+1`-`Alt+9` to the whole view, `Alt+L` LOG, `Alt+S` SHELL, `Alt+P` back to the panel, `Ctrl+F` or `/` filter, `Ctrl+R`
read again (with your password where root is needed), `Esc` puts the window away.

Put away, it goes on: a command in the LOG is not cut short, and the last hour is counted once a minute.
`sysadmin --quit` ends it, `sysadmin --run COMMAND` types a command into your SHELL (never into a program that runs there).

## systemd or OpenRC

Both. With OpenRC, services come with their runlevels and cron takes the place of timers, power goes through elogind, logs
are the logger's file, and `llama-server` is a user service of OpenRC (0.60 or newer), or a plain background program where
user services are missing. Tested against OpenRC 0.64's own tools, not yet on a machine that starts with it.

## What it cannot know

- How much a single program sends over the network: that needs root. It shows the number of open connections.
- That a window has stopped answering: Wayland compositors do not tell. "What hangs?" lists what is paused, stuck on a
  disk or ended and never collected.
- Which window belongs to which program, outside Wayfire and Hyprland: there the programs are told apart by name.

## Build

    ./build.sh          # needs Qt 6 (base, svg; network for the tests) and libvterm
    ./install.sh        # for one user, without root
    sh tests/test_sysadmin.sh
    sh tests/test_models.sh     # the models' settings, on stand-ins
    sh tests/test_openrc.sh     # without systemd; RC=<an installed OpenRC> asks the real one
    python3 tests/windows.py bin/sysadmin        # among real windows, in a headless Wayfire of its own

MPL-2.0.
