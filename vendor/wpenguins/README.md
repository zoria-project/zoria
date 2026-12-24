# WPenguins

Penguins on the windows of a Wayland desktop, for project ZORIA and for any Wayfire. C++ and Qt 6.

![Penguins on a window, in ZORIA's GHOST](docs/wpenguins.png)

They come down under umbrellas, walk along your title bars, climb the sides, sit on the edge, slide on their bellies, and
tumble when you carry their window away. Clicks go through them. Behind a full screen nothing is drawn; on battery and
with reduced motion they sit down and nothing runs.

```sh
./install.sh                             # for one user; ./build.sh only builds
wpenguins -n 12 --colours ghost          # again, with other options, tells the ones that are out
wpenguins --stop                         # or --toggle
```

`wpenguins --help` has the rest: size, colours by hand, what to do on battery.

In [ZORIA](https://github.com/zoria-project/zoria) they are a switch in Settings, Effects, and wear the preset's colours.

Wayfire needs its `ipc` and `ipc-rules` plugins. On other compositors with layer-shell the penguins do not know the windows
yet and keep to the bottom of the screen.

On Arch: `qt6-base qt6-wayland layer-shell-qt`.

## Tests

`g++ -std=c++20 -fsanitize=address,undefined tests/flock.cpp -o bin/flock && bin/flock` (how they behave, no screen);
`python3 tests/desktop.py` (a private headless Wayfire; needs alacritty and grim).

## Thanks

To XPenguins by Robin Hogan, whose idea this is; no code or picture of it is here. The penguins are drawn anew after Tux
by Larry Ewing (1996). MPL-2.0.
