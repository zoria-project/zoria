# ReviSH pixel icons

Original 16 x 16 icons in the 16 VGA colours, drawn as text grids in `tools/assets/assets.cpp` (nothing is copied from any
vendor or stock set). Rebuild with `sh scripts/build-assets.sh && bin/revish-assets pixel-icons`.

Used by `iconStyle = pixel` (WINDOWS 3.1, AMIGA WORKBENCH): `components/pixelicons.js` picks one by words in an application's name
or icon name; an app that matches nothing keeps the icon theme's picture at 16 px, scaled up without smoothing.

app, calculator, disk, document, folder, gamepad, gear, globe, mail, monitor, note, palette, terminal, trash.
