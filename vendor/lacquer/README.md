# LACQUER

<img src="packaging/lacquer.svg" width="96" alt="">

Music player for project [ZORIA](https://github.com/zoria-project/zoria). Runs on any desktop on its own.

```sh
sudo pacman -S --needed qt6-base mpv ffmpeg
./build.sh        # bin/lacquer
./install.sh      # ~/.local/bin, menu entry, icon; --uninstall removes them
```

Or `makepkg -si` in `packaging/`.

MPL-2.0.
