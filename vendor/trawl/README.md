# TRAWL

<img src="packaging/trawl.svg" width="96" alt="">

Web browser for project [ZORIA](https://github.com/zoria-project/zoria). Runs on any desktop on its own.

Tabs at the side, as a tree, in groups. One field for addresses, tabs, history and commands (Ctrl+L). Ads and trackers
stopped by the usual lists. Two pages side by side (Ctrl+Shift+E), reading mode (Ctrl+Alt+R). Private windows,
permissions by site, downloads, PDF, developer tools.
Bookmarks can be brought over from Firefox (settings, Ctrl+,).

```sh
sudo pacman -S --needed qt6-webengine
./build.sh        # bin/trawl
./install.sh      # ~/.local/bin, menu entry, icon; --uninstall removes them
```

Or `makepkg -si` in `packaging/`.

On its first start TRAWL fetches the two filter lists of [EasyList](https://easylist.to), and looks for newer ones every
four days; the settings (Ctrl+,) change the lists or turn this off. It asks nobody else for anything.

Tests: `tests/test_window.sh`, `tests/test_trawl.sh`.

MPL-2.0.
