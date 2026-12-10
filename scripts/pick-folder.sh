#!/bin/sh
# pick-folder.sh [START] [TITLE] — INDEX's chooser, else the desktop's folder dialog; prints the folder chosen (Settings: a folder is picked,
# not typed). Exit 1: nothing chosen. Exit 2: no dialog to ask with (the one line on stderr says so).
start=${1:-$HOME}
case "$start" in "~"/*) start="$HOME/${start#\~/}" ;; "~"|"") start=$HOME ;; /*) ;; *) start="$HOME/$start" ;; esac
[ -d "$start" ] || start=$HOME
title=${2:-Choose a folder}
# INDEX, the shell's own file manager, chooses when it is built (its --choose mode: the path on stdout, exit 1 on Cancel);
# the desktop's dialogs only without it
index="$(dirname "$0")/../bin/revish-files"
if [ -x "$index" ] && [ -z "${REVISH_NO_INDEX_PICKER:-}" ]; then
    "$index" "$start" --choose folder --title "$title" 2>/dev/null
    exit $?
fi
if command -v kdialog >/dev/null 2>&1; then
    kdialog --title "$title" --getexistingdirectory "$start" 2>/dev/null
elif command -v zenity >/dev/null 2>&1; then
    zenity --file-selection --directory --title="$title" --filename="$start/" 2>/dev/null
else
    echo "no file dialog: install kdialog or zenity, or type the folder" >&2
    exit 2
fi
