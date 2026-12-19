# Weles

<img src="packaging/weles.svg" width="96" alt="">

Code editor for project [ZORIA](https://github.com/zoria-project/zoria). Runs on any desktop on its own.

```sh
sudo pacman -S --needed qt6-base ncurses libvterm syntax-highlighting
./build.sh        # bin/weles
./install.sh      # ~/.local/bin, menu entry, icon; --uninstall removes them
```

Or `makepkg -si` in `packaging/`.

MPL-2.0.
