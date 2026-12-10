# ZAIAC

<img src="assets/app-icons/revish.svg" width="96" alt="ZAIAC: a hare leaning on a pocket watch">

**Zeitgeist of Artistic Interfaces and Computing**
*zając: the hare. Formerly ReviSH; the folders, programs and settings still carry that name while the change is made in stages.*

A desktop shell for Hyprland and Wayfire (labwc: experimental), built on Quickshell. Eight families of presets (modern, gothic,
light, glass, cyberpunk, workstation, surreal, and one for a kind of laptop; twenty-four looks with their variants), each a whole desktop: bar, dock, launcher, window
frames, colours, cursor, lock screen and login screen. Switch the whole look, or mix parts of several.

Not released yet.

## Install (Arch Linux)

As a package:

```sh
packaging/arch/build.sh
sudo pacman -U packaging/arch/revish-*.pkg.tar.zst
revish-setup              # as your user: cursors, your first preset, the ReviSH part of your own compositor config
```

From a checkout:

```sh
git clone <this repository> ~/.config/quickshell/revish
~/.config/quickshell/revish/install.sh     # asks what you want, shows the plan, then sets up your user
~/.config/quickshell/revish/install.sh --plan   # the same questions and the plan, nothing changed
```

Then log out and pick **ZAIAC (Hyprland)** or **ZAIAC (Wayfire)**. labwc is experimental: the installer offers it marked so (`install.sh --labwc`).
The first start opens a short welcome: a look, what is missing, default apps, the keys. `Meta+/` shows every key.

Login screens: `--sddm` stages an SDDM theme, `--greeter` a greetd greeter of ReviSH's own. Both print their root commands;
nothing is switched for you.

## Bugs

`Meta+Shift+B` (or `bug what happened` in the launcher) saves the screen, the logs, the versions and the settings to
`~/revish-bugs/<date-time>/`. Nothing is sent anywhere.

## Remove

`revish-setup --uninstall` or `install.sh --uninstall`.

## Licence

MPL-2.0 (`LICENSE`). The icon themes in `assets/icon-themes` keep their own licences (`assets/icon-themes/README.md`).
Preset names describe a look; they do not name, and are not affiliated with, any product.
