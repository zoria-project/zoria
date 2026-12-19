# TRAWL

<img src="packaging/trawl.svg" width="96" alt="TRAWL: a fisherman cat in a sou'wester, hauling in the net">

A light web browser for Linux in Qt WebEngine: tabs, bookmarks, history with address completion, find in page, zoom
remembered per site, and a dark mode that works on any page. One instance: a second `trawl --open URL` hands the page
to the one already running. No account, no sync, no telemetry; search goes to DuckDuckGo.

TRAWL started as the browser of [ZORIA](https://github.com/zoria-project/zoria), a desktop shell, where it follows the
desktop's colours and reports downloads to the shell's list. On its own it takes the classic dark look and keeps
everything to itself.

## Build and install

Needs Qt 6 WebEngine. On Arch:

```sh
sudo pacman -S --needed qt6-webengine
./build.sh                 # bin/trawl
./install.sh               # ~/.local/bin/trawl, its menu entry and icon; --uninstall takes them away
```

Or as a package: `packaging/PKGBUILD` (`makepkg -si` in `packaging/`).

## Use

```sh
trawl                      # start, or show the running one
trawl --open URL|TEXT      # a page, or a search, in a new tab
trawl --toggle             # show / hide
trawl --show | --hide
```

| Key | Action |
| --- | --- |
| Ctrl+L | Address bar |
| Ctrl+T, Ctrl+W, Ctrl+Tab | New tab, close tab, next tab |
| Ctrl+R, F5 | Reload |
| Alt+Left, Alt+Right | Back, forward |
| Ctrl+F | Find in page |
| Ctrl+D | Bookmark |
| Ctrl++, Ctrl+-, Ctrl+0 | Zoom (kept per site) |
| F11 | Full screen |
| Esc | Stop, close find, hide |

It keeps its bookmarks (`bookmarks.txt`) and open tabs (`state.json`) in `~/.config/trawl`, cookies, cache and
history in `~/.local/share/trawl`.

## Tests

```sh
sh tests/test_trawl.sh     # offscreen, with a home of its own
```

## Licence

MPL-2.0 (`LICENSE`).
