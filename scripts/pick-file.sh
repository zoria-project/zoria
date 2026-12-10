#!/bin/sh
# pick-file.sh [START] [TITLE] — the desktop's file dialog; prints the file chosen (Settings: a file is picked, not
# typed). Exit 1: nothing chosen. Exit 2: no dialog to ask with (the one line on stderr says so).
start=${1:-$HOME}
case "$start" in "~"/*) start="$HOME/${start#\~/}" ;; "~"|"") start=$HOME ;; /*) ;; *) start="$HOME/$start" ;; esac
[ -d "$start" ] || start=$HOME
title=${2:-Choose a file}
if command -v kdialog >/dev/null 2>&1; then
    kdialog --title "$title" --getopenfilename "$start" 2>/dev/null
elif command -v zenity >/dev/null 2>&1; then
    zenity --file-selection --title="$title" --filename="$start/" 2>/dev/null
else
    echo "no file dialog: install kdialog or zenity, or type the path" >&2
    exit 2
fi
