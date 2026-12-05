# The applications the screenshot tests see

`tests/shots.py` (and the private sessions it uses) put this folder first on `XDG_DATA_DIRS` and leave the machine's own
`applications` folders out, so the launcher, the dock's pinned applications and the favourites show the same 18
applications on every machine, with these icons, whatever is installed. `nemo`, `firefox` and `Alacritty` keep their
real desktop ids: they are the default pins. Nothing here is ever installed.
