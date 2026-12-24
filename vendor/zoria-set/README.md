# ZORIA set

The wallpapers of project ZORIA: 112 pictures, 1920×1080, all drawn by programs. No photographs, no stock, nobody else's
pictures.

![The set](docs/set.jpg)

- **abstract/** (19): a knot cut like wood, beams that each lie over the next, a hyperbolic disc, waves, silk, moiré,
  coral, a gyroid; mountains in wireframe;
  a penguin in pixel art and its colony.
- **outside/** (10): the far end. A decimal labyrinth after the CCRU's numogram, meltdown, geotrauma, a time leak,
  a cathedral of spheres.
- **presets/** (10): one each for VESPER, REDLINE, SACCHARIN, STANDARD, CARBON, CIRRUS, PORCELAIN, ABYSSAL, BENTO and
  TUNGSTEN, in their own colours.
- **desktops/** (73): what ZORIA's presets and its login screen wear.

`moire`, `swell` and `automaton` flicker when you look at them for long.

## Use

In [ZORIA](https://github.com/zoria-project/zoria) they are in SCRIM, under *ZORIA set*. Elsewhere they are plain files:

```sh
./install.sh        # copies them to ~/.local/share/zoria-set, where SCRIM finds them too
```

## Draw them again

`python3 source/abstract.py knot` (also `outside.py`, `presets.py`, `wireframe.py`; no name draws all) needs numpy, scipy and Pillow, and
writes a PNG; most are kept here as JPEG. `colony` takes its penguin from
[WPenguins](https://github.com/zoria-project/wpenguins) beside this folder. `desktops/` is drawn by ZORIA (`tools/assets`).

MPL-2.0.
