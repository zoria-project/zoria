# LACQUER

<img src="packaging/lacquer.svg" width="96" alt="LACQUER's icon">

A music player for Linux in Qt 6: your library by genre, artist and album read from the tags, playlists (plain M3U)
and automatic ones, a queue that plays without gaps, ratings and play counts, radio stations and podcasts by their
address, tag editing, and a ten-band equaliser with profiles you drag into shape while the music plays. libmpv plays;
ffmpeg reads and writes the tags. Everything it keeps is a file of your own, and nothing is sent anywhere (a podcast's
feed is asked for only when you add it or ask for new episodes; ten lossless stations come along, two of them jazz,
and can be removed; no feed is built in).

LACQUER started as the music player of [ZORIA](https://github.com/zoria-project/zoria), a desktop shell. It runs on
any desktop:

- **On its own** it wears its own look: a dark slate with an amber accent, in the system's font.
- **Inside a ZORIA session** it wears the shell's look and changes with it while it runs (it reads
  `$XDG_STATE_HOME/zoria/app-theme.json`, which the shell writes).
- Any desktop's media keys and panels reach it over MPRIS (`org.mpris.MediaPlayer2.lacquer`); a second start hands
  its files to the one already running.

## Build and install

Needs Qt 6 (Widgets, D-Bus, Network), mpv (libmpv) and ffmpeg. On Arch:

```sh
sudo pacman -S --needed qt6-base mpv ffmpeg
./build.sh                 # bin/lacquer
./install.sh               # for you alone, no root: ~/.local/bin/lacquer, the menu entry and the icon
./install.sh --uninstall   # takes those three away; your library, playlists and settings stay
```

Or as a package: `packaging/PKGBUILD` (`makepkg -si` in `packaging/`).

## Where things are kept

| What | Where |
| --- | --- |
| Library cache | `~/.cache/lacquer/library.json` |
| Ratings, plays | `~/.local/state/lacquer/stats.json`; `session.json` holds the queue and where you were |
| Playlists | `~/.local/share/lacquer/playlists/NAME.m3u8` |
| Settings | `~/.config/lacquer/` (`config.json`, `eq.json`, `auto.json`, `stations.json`, `podcasts.json`) |

Its name until 2026-12-19 was SHELLAC: what it kept under `shellac` (or `revish-music`, from before that) moves over
once, at the first start, and only where nothing is under the new name yet.

## From a terminal

```sh
lacquer [FILE...]                         # the window; files given are played
lacquer --scan DIR                        # read the library, say how much there is
lacquer --tracks DIR                      # every track as JSON
lacquer --eq list|use NAME|save NAME G×10|forget NAME
lacquer --rate FILE 0..5
lacquer --playlist list|show NAME|add NAME FILE...|remove NAME
lacquer --station list|add NAME URL|remove URL
lacquer --retag FILE KEY=VALUE...         # title, artist, album_artist, album, genre, track, disc, date
```

The header of `src/lacquer.cpp` lists every switch.

## Tests

```sh
LACQUER_AO=null python3 -m unittest discover -s tests
```

They make their own sound files with ffmpeg, play into no sound card, draw the window offscreen and talk to it on a
session bus of their own. `LACQUER_BIN=/path/to/program` tests another build of it.

## Not there

Crossfade (libmpv has none), downloading podcast episodes (they play from where the feed has them), lyrics,
scrobbling.

## Licence

MPL-2.0 (`LICENSE`).
