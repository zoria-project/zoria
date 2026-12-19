# INDEX

<img src="packaging/index.svg" width="96" alt="INDEX: the hare with a folder, a sheet sticking out of it">

**Inventory, Navigation, Deletion, EXtraction.** A file manager for Linux in Qt 6, built around one promise: every
copy, move, deletion, restore, unpack and pack goes through a queue that shows its progress, can be cancelled, and
never writes over anything without asking.

Places, devices (with their fill and an eject button, mounted on a click), network servers through GVFS, the Trash,
recent files; list, icon and compact views; two panes; search below a folder; breadcrumbs; rename (several at once
too); archives unpacked and packed as jobs; thumbnails for pictures and films; Properties; "Open With" and "Always
Open With"; a right-click menu you choose the entries of.

INDEX started as the file manager of [ZORIA](https://github.com/zoria-project/zoria), a desktop shell, where it follows
the desktop's preset and sends files to ZORIA's own programs. On its own it takes the classic dark look; where ZORIA is
installed beside it, it finds those actions by itself.

## Build and install

Needs Qt 6 Widgets. On Arch:

```sh
sudo pacman -S --needed qt6-base
./build.sh                 # bin/index
./install.sh               # ~/.local/bin/index, its menu entry and icon; --uninstall takes them away
```

Or as a package: `packaging/PKGBUILD` (`makepkg -si` in `packaging/`; the package is `index-fm`, the program `index`).
Useful beside it: `libarchive` (bsdtar) and `7zip` for archives, `gvfs` for servers, `udisks2` for drives,
`ffmpegthumbnailer` for film thumbnails.

## Use

```sh
index [FOLDER | trash:///] [--select FILE]
index FOLDER --split [OTHER]          # two panes
index FOLDER --search TEXT            # names with the text, in the folder and below it
index [FOLDER] --view list|icons|compact
```

It remembers pinned folders, the view, hidden files and what was opened where in `~/.config/index/index.json`.

For scripts and tests it also works without a window:

```sh
index --run-ops FILE.json             # the queue alone: {"ops": [{"kind": "copy", "sources": [...], "dest": "...",
                                      #   "policy": "skip|keep-both|replace"}]}; prints the jobs
index [FOLDER] --list-actions [FILE...]   # what the right click offers for these files, as JSON
index [FOLDER] --action ID [FILE...]      # do one of them, wait, print what became of it
index --properties PATH                   # what Properties says, as JSON
index [FOLDER] --shot PICTURE.png         # a picture of the window (offscreen)
```

## Tests

```sh
cd tests && python3 -m unittest test_files_queue test_files_safety test_files_fuzz
```

Every test runs the real queue or the real window offscreen, in temporary folders: nothing of yours is touched.

## Licence

MPL-2.0 (`LICENSE`).
