# SHELLAC

**Songs, History, Equaliser, Library, Lists, Albums, Cues.** A music player for Linux in Qt 6: your library by genre,
artist and album read from the tags, playlists (plain M3U) and automatic ones, a queue that plays without gaps,
ratings and play counts, radio stations and podcasts by their address, tag editing, and a ten-band equaliser with
profiles you drag into shape while the music plays. libmpv plays; ffmpeg reads and writes the tags. Everything it
keeps is a file of your own, and nothing is sent anywhere (a podcast's feed is asked for only when you add it or ask
for new episodes; ten lossless stations come along, two of them jazz, and can be removed; no feed is built in).

It began inside the ReviSH desktop shell and is a project of its own since 2026-12-10. It runs on any desktop:

- **On its own** it wears its own look (a dark slate with an amber accent, the system's font).
- **Inside a ReviSH session** it wears the shell's look and changes with it while it runs (it reads
  `$XDG_STATE_HOME/revish/app-theme.json`, which the shell writes). ReviSH ships it as one of its applications, built
  from this project.
- Any desktop's media keys and panels reach it over MPRIS (`org.mpris.MediaPlayer2.shellac`); a second start hands
  its files to the one that runs.

## Build and install

Needs Qt 6 (Widgets, D-Bus, Network), mpv (libmpv) and ffmpeg. On Arch: `pacman -S --needed qt6-base mpv ffmpeg`.

    ./build.sh                 # bin/shellac
    ./install.sh               # for you alone, no root: ~/.local/bin/shellac, the menu entry and the icon
    ./install.sh --uninstall   # takes those three away; your library, playlists and settings stay

## Where things are kept

    library cache    ~/.cache/shellac/library.json
    ratings, plays   ~/.local/state/shellac/stats.json, session.json (the queue, where you were)
    playlists        ~/.local/share/shellac/playlists/NAME.m3u8
    settings         ~/.config/shellac/ (config.json, eq.json, auto.json, stations.json, podcasts.json)

What it kept under `revish-music` while it lived inside ReviSH moves over once, at the first start.

## From a terminal

`shellac --scan DIR`, `--tracks DIR`, `--eq list|af NAME|use NAME|save NAME G×10|forget NAME`, `--rate FILE N`,
`--playlist list|show|add|remove`, `--auto list|show`, `--station list|shipped|add|remove`, `--stream-check URL`, `--retag FILE KEY=VALUE…`.
The header of `src/shellac.cpp` lists them all.

## Tests

    python3 -m unittest discover -s tests

They make their own sound files with ffmpeg, play into no sound card (`SHELLAC_AO=null`), draw the window offscreen
and talk to it on a session bus of their own. `SHELLAC_BIN=/path/to/program` tests another build of it.

## Not there

Crossfade (libmpv has none), downloading podcast episodes (they play from where the feed has them), lyrics,
scrobbling.

Licence: MPL-2.0, as ReviSH.
