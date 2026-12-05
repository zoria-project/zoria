# ReviSH wallpapers

Original artwork, drawn procedurally by `bin/revish-assets wallpapers` (tools/assets, 1920×1080). Nothing is copied from
any game, vendor or stock library. Rebuild with `sh scripts/build-assets.sh && bin/revish-assets wallpapers` (a picture
whose pixels did not change is left alone; `--check` only compares).

| File | Preset | Brief |
|---|---|---|
| `sky-glass.png` | SKY GLASS | Optimistic glassy daylight: saturated blue sky, soft white clouds, a warm lens-flare sun at upper right, three layers of green hills with lit crests, scattered water bubbles with a highlight and a rim. Calm, no text, nothing near the bottom 12% (the taskbar covers it). |
| `porcelain-light.png` | PORCELAIN | Pale cool paper with a few large soft pastel lights (blue, pink, peach). No objects. |
| `aurora-night.png` | AURORA GLASS | Deep indigo night, faint stars, two curtains of green and violet light. |
| `neon-city.png` | NEON NOIR | Dark violet skyline with lit edges, a magenta and cyan horizon, a receding grid, rain. |
| `polar-frost.png` | POLAR LIGHT | A pale arctic morning: haze, three soft ridges in blue-grey, a faint low sun. |
| `black-red-void.png` | BLACK/RED | Near-black with one thin red rule low on the screen. |
| `standard-dusk.png` | STANDARD | A quiet dusk in deep blue-grey, one soft blue light high on the right, a dim violet one low on the left. |
| `maximalist-deck.png` | MAXIMALIST | Monochrome: black, a fine grid, an off-centre reticle of thin rings, ticks and arcs, a column of short data bars. |
| `progman-weave.png` | PROGMAN | A small over-under weave in slate greys, tiled crisp to the pixel. |
| `slab-graphite.png` | SLAB WORKSPACE | Graphite: three large faint slabs with light and dark bevel edges on a grey field. |
| `vesper-nave.png` | VESPER | Night stone: a cool near-black, a lancet window drawn in hairlines like a mason's elevation (three orders, a mullion, two lights), a dim moon in its head, fog along the floor, one small garnet mark. Quiet enough for your own gothic pictures to take its place. |
| `lantern-nave.png` | LANTERN | The same nave before dawn: a colder, brighter moon, a blue-grey halo, a silver-blue mark. |
| `ashen-nave.png` | ASHEN | The same nave at the last hour: ash greys, the moon barely there, a bone-grey mark. |

Each preset names its picture (`config.presetWallpaper`) and the desktop shows it until you choose your own wallpaper (Settings → Wallpaper → Desktop picture brings it back). The lock screen adapter
(`revish-helper's lock screen`) uses the same files for SKY GLASS and NEON NOIR.

Briefs for artists who want to replace them: keep the colour roles of the preset palette, keep the focal point
off the centre (the clock sits there on the lock screen), and keep a quiet band along the bottom edge.
