# TRAWL

<img src="packaging/trawl.svg" width="96" alt="">

Web browser for project [ZORIA](https://github.com/zoria-project/zoria). Runs on any desktop on its own.

Tabs at the side, as a tree, in groups. One field for addresses, tabs, history and commands (Ctrl+L). Ads and trackers
stopped by the usual lists. Two pages side by side (Ctrl+Shift+E), reading mode (Ctrl+Alt+R). Private windows,
permissions by site, downloads, PDF, developer tools.
A start page with the moon as it stands today and your bookmarks as 88×31 buttons. A trawler that hauls while a page
loads, a line at the foot with what is really happening, and a dial of years (Ctrl+Alt+Y): the same page in 2003, from the
Internet Archive's copies.
Bookmarks and history can be brought over from Firefox, Chromium and their kin (settings, Ctrl+,), bookmarks also from and
to a `bookmarks.html`.

Sites can be followed by their feeds (RSS, Atom, JSON Feed): "follow this site" among the commands, or a switch in the
page's panel. What came since yesterday stands on the start page. Only followed feeds are asked, once an hour at most,
without cookies; `feeds.txt` in the config folder has one a line.
Sign-in passwords are asked of the desktop's keyring (LOCKET, or another) and filled when you pick a name.
One typed by hand is offered to the keyring after the sign-in.
Also opens `gemini://` and `gopher://`.

```sh
sudo pacman -S --needed qt6-webengine
./build.sh        # bin/trawl
./install.sh      # ~/.local/bin, menu entry, icon; --uninstall removes them
```

Or `makepkg -si` in `packaging/`.

On its first start TRAWL fetches the two filter lists of [EasyList](https://easylist.to), and looks for newer ones every
four days; the settings (Ctrl+,) change the lists or turn this off. It asks nobody else for anything
by itself; the dial of years tells web.archive.org the page's address, when you open it.

Tests: `tests/test_window.sh`, `tests/test_trawl.sh`.

MPL-2.0.
