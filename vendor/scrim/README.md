# SCRIM

**Scenes, Curated Records & Images in Motion.** Wallpapers, still and living, for project ZORIA and for any Wayland
desktop with layer-shell. C++ and Qt 6.

- **Living scenes**: a shader and a few drawings, not a video. *Low town* (rain, neon, flying cars), *Matrices, counted*
  (a real 8×8 product, cell by cell), *Marionette*. On a laptop's own graphics each took at most 1% of one core and 6% of
  the card at 1920×1080. They rest on battery, behind a fullscreen window, while locked and with reduced motion.
- **The [ZORIA set](https://github.com/zoria-project/zoria-set)**: over a hundred drawn pictures, there when it is installed.
- **Your folders**, and what you keep. Another one every hour or every day, if you like.
- **Sources on the net**, off until you turn them on, asked only when you search: Wallhaven (its SFW part), Wikimedia
  Commons, NASA, The Met, Wellcome Collection. The author and the licence stand beside every picture and are remembered.
- **An address**: paste one, https only.

Not here, on purpose: Unsplash and Pexels forbid wallpaper programs.

## Build

```sh
./install.sh        # for one user; ./build.sh only builds
```

On Arch: `qt6-base qt6-svg libglvnd layer-shell-qt`. Resting on its own (battery, fullscreen, lock) is told by the
desktop: ZORIA does that. Elsewhere `scrim --draw` in your compositor's autostart draws what you put up.

## A scene of your own

A folder in `~/.local/share/scrim/scenes/` with `scene.json`, a fragment shader and `still.png`:

```json
{"name": "Mine", "author": "You", "licence": "CC0", "size": [640, 360], "pixel": true, "fps": 12,
 "shader": "scene.frag", "still": "still.png", "layers": [{"file": "moon.svg", "at": [400, 40, 80, 80]}]}
```

The shader has `p` (where, y down), `t` (seconds), `size`, `screen`, up to eight `layerN` with `rectN`, and
`at(layerN, rectN, p)`; it writes `color`. `scrim --check FOLDER` says what is wrong, `scrim --shot FOLDER out.png 3`
draws one moment.

## Tests

`python3 tests/test_scrim.py` (off the screen, with a stand-in for the net); `python3 tests/desktop.py` (a private headless
Wayfire).

MPL-2.0. The pictures you fetch belong to their authors.
