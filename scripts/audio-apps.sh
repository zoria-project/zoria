#!/bin/sh
# audio-apps.sh — what services/Audio.qml needs to tell which applications are running: a "P <name>" line for each
# process of yours (the kernel's name, cut at 15 characters; an Electron application by its folder too), then "C" and
# PipeWire's clients as JSON (the applications that hold a connection to the sound server now).
uid=$(id -u)
ps -u "$uid" -o comm= | sort -u | sed 's/^/P /'
ps -u "$uid" -ww -o args= | sed -n 's|.*/\([^/ ]*\)/\(resources/\)\{0,1\}app[^/ ]*\.asar.*|P \1|p' | sort -u
echo C
pw-dump Client 2>/dev/null
