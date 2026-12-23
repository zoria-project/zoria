# ZORIA wallpapers

Original artwork, drawn procedurally by `bin/zoria-assets wallpapers` (tools/assets, 1920×1080). Nothing is copied from
any game, vendor or stock library. Rebuild with `sh scripts/build-assets.sh && bin/zoria-assets wallpapers` (a picture
whose pixels did not change is left alone; `--check` only compares).

| File | Preset | Brief |
|---|---|---|
| `sky-glass.png` | CIRRUS | Optimistic glassy daylight: saturated blue sky, soft white clouds, a warm lens-flare sun at upper right, three layers of green hills with lit crests, scattered water bubbles with a highlight and a rim. Calm, no text, nothing near the bottom 12% (the taskbar covers it). |
| `porcelain-light.png` | PORCELAIN | Pale cool paper with a few large soft pastel lights (blue, pink, peach). No objects. |
| `aurora-night.png` | AURORA GLASS | Deep indigo night, faint stars, two curtains of green and violet light. |
| `neon-city.png` | NEON NOIR | Dark violet skyline with lit edges, a magenta and cyan horizon, a receding grid, rain. |
| `polar-frost.png` | POLAR LIGHT | A pale arctic morning: haze, three soft ridges in blue-grey, a faint low sun. |
| `black-red-void.png` | BLACK/RED | Near-black with one thin red rule low on the screen. |
| `standard-dusk.png` | STANDARD | A quiet dusk in deep blue-grey, one soft blue light high on the right, a dim violet one low on the left. |
| `maximalist-deck.png` | MAXIMALIST | Monochrome: black, a fine grid, an off-centre reticle of thin rings, ticks and arcs, a column of short data bars. |
| `slab-graphite.png` | SLAB WORKSPACE | Graphite: three large faint slabs with light and dark bevel edges on a grey field. |
| `vesper-nave.png` | VESPER | Night stone: a cool near-black, a lancet window drawn in hairlines like a mason's elevation (three orders, a mullion, two lights), a dim moon in its head, fog along the floor, one small garnet mark. Quiet enough for your own gothic pictures to take its place. |
| `lantern-nave.png` | LANTERN | The same nave before dawn: a colder, brighter moon, a blue-grey halo, a silver-blue mark. |
| `ashen-nave.png` | ASHEN | The same nave at the last hour: ash greys, the moon barely there, a bone-grey mark. |

## The pixel-art scenes (ROADMAP 20)

Drawn at 320×180 and scaled ×6 to the nearest pixel (tools/assets/scenes.hpp), one place per family in each preset's own
four colours. `<preset>-<scene>.png` is the playful one, with someone in it, that the login screen (SDDM) shows;
`<preset>-<scene>-quiet.png` is the same place with no one in it, the preset's desktop picture. The middle stays free
for the login panel. Signs are made-up strokes: no words, no one else's names or characters.

| Scene | Presets | The login screen | The desktop (`-quiet`) |
|---|---|---|---|
| `supper` | VESPER, LANTERN, ASHEN | The count at the middle of a long candlelit table with twelve guests: one holds out garlic, two doze, one counts a purse; a moon with bats in the right window. | The empty hall: the chairs, his tall one, one bat left hanging. |
| `servers` | STANDARD, WARDEN, CARBON | A server room after hours: the cat asleep on a warm rack, a robot vacuum dragging out a cable (one server blinks red), a rubber duck on the crash cart. | The aisle humming on its own. |
| `teahouse` | PORCELAIN, LICHEN, RAKU | A tea house of cats: the ginger one whisks, the grey one sleeps, the calico stares, the black one has just pawed the raku cup off the table. | The cup back on the table's end. |
| `ridges` | CIRRUS, LAGOON, STARGLASS | Ridge after ridge in the Appalachians, mist in the valleys, a fire lookout and a cabin: a bear off with a picnic basket, the cat in a balloon, a hiker with the map upside down (fireflies at night). | The ridges, the lookout, the cabin's smoke. |
| `neon` | GHOST, ABYSSAL, TUNGSTEN | A neon city in the rain: the cat's noodle stall, a robot slurping at the counter, someone under a lit umbrella, a drone with a take-away, a koi airship. | The stall, the signs and the rain. |
| `workshop` | SLAB WORKSPACE, OXIDE, BRASS | The robots' coffee break: one oils another's knee, a third waits at the machine, a small one charges on the bench, the cat in a crate of spare parts. | A mug left under the spout. |
| `office` | ATTACHE | An office after hours: the matte black laptop open under the desk lamp, red pointing stick and blue Enter key, the tabby on the folders with a paw on the keys and its chart going up, steam off the mug, paper that missed the basket; the blinds and the city at night, the clock at a minute to twelve. | The same office with the screen asleep. |
| `train` | BENTO | A train's table at dusk: the titanium grey laptop charging (its amber light), a map on its screen, the tabby on the table watching a bird keep pace in the window, steam off a paper cup; the land going by, a seat back with its tray. | The carriage empty, the laptop asleep and charging. |
| `cubicle` | MEMO | A cubicle by day: the laptop in its putty docking station beside a big beige monitor, a putty keyboard, a desk phone, a pinboard of papers; the tabby asleep on top of the warm monitor, a paper aeroplane over the partition. | Lunch time: no one there, the laptop's screen gone to its saver. |
| `lab` | HALCYON | A workstation room of the early nineties, by day: a deep monitor on a beige desk with its flat base unit, a keyboard and a three-button mouse, manuals in ring binders on the shelf, a cabinet with a tape drive and a row of lights, a line printer with its fanfold paper; the cat sits on the warm monitor with its tail down over the screen, a pair of eyes on the screen watches it, a real mouse has come to look at the other one. | The room alone, the screen showing its clock. |
| `rooftop` | REDLINE, DAWNWATCH, MIASMA | A rooftop at night in the rain under a big red sign of made-up strokes (a bolt, a heart, a moon) on a lattice of girders, the city's lights below: a robot sits on the parapet holding its umbrella over the ginger cat beside it and gets rained on itself, a kitten looks out of a box by the warm air conditioner, a pigeon sits on the sign; a stairwell hut with a warm door, a water tank on stilts, an antenna with its red light, a line of washing, puddles that mirror the sign. DAWNWATCH: the same roof at sunrise, the rain over, the signs switched off, the robot folding its umbrella while the cat watches the sun. MIASMA: the roof in a fog only the signs' colour reaches through, the robot and the cat as silhouettes. | The roof alone, the umbrella left leaning on the parapet. |

## Living ones

The scenes that move are SCRIM's, in `vendor/scrim/scenes`: a description, a shader, layers and a still picture each.
`ghost-lowtown` (GHOST), `redline-matrices` (REDLINE) and `saccharin-marionette` (SACCHARIN, which has no pixel scene).
A preset names its own in `config.presetScene`; assets/locks.json names the still as `scene:NAME`.

## Which picture goes where

Each preset names its desktop picture (`config.presetWallpaper`, the scene's quiet one) and the desktop shows it until you
choose your own wallpaper (Settings → Wallpaper → Desktop picture brings it back); every picture above stays there to be
chosen by hand. The login screen shows the look's `greeter` (assets/locks.json), else its lock `background`. The lock
screen adapter (`zoria-helper's lock screen`) keeps its `background` (CIRRUS's liquid sky, the naves, …).

Briefs for artists who want to replace them: keep the colour roles of the preset palette, keep the focal point
off the centre (the clock sits there on the lock screen), and keep a quiet band along the bottom edge.
