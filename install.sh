#!/bin/sh
# ReviSH installer for Hyprland, Wayfire and labwc.
#
#   ./install.sh               ask what you want, show the plan, then do it
#   ./install.sh --plan        ask, show the plan, and stop there (nothing is changed)
#   ./install.sh --yes         no questions: what is installed already, the default preset, no extras
#   ./install.sh --check       only report what is installed and what is missing
#   ./install.sh --uninstall   remove the ReviSH parts again
#   ./install.sh --help        every option of the setup itself (--preset, --labwc, --sddm, --greeter, --system ...)
#
# It asks five things, each with what is on this computer already marked:
#   1. the compositors (at least one, at most the three ReviSH runs on: Hyprland, Wayfire, labwc)
#   2. the look to start on (the preset families; every one can be changed later in Settings)
#   3. optional software, by kind: terminals, file managers, browsers, media, virtual machines, containers, local AI
#   4. what ReviSH's own features use and is missing here
#   5. the author's other programs, as they are on GitHub today (github.com/Re-V0: asked when you get there)
# Then it shows one plan: the packages, the downloads, the setup. Nothing is installed before you say yes to it. The
# commands that need root are run with sudo only if you say so; otherwise they are printed for you to run.
#
# The setup itself is part of ReviSH's own program (tools/helper, C++): a checkout builds it first (c++ and nothing else).
set -u
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
helper="$here/bin/revish-helper"
if [ ! -x "$helper" ] || [ -w "$here" ]; then
    command -v c++ >/dev/null 2>&1 || [ -x "$helper" ] || { echo "a C++ compiler is required to build ReviSH (sudo pacman -S --needed gcc)" >&2; exit 1; }
    sh "$here/scripts/build-helper.sh" --if-stale >&2 || { [ -x "$helper" ] || exit 1; }
fi

# ---- the old one-shot forms go straight to the setup, as before
plan_only=""; yes=""; pass=""; preset=""
for a in "$@"; do
    case "$a" in
        --plan) plan_only=1 ;;
        --yes|-y) yes=1 ;;
        --check|--uninstall|--deps-json|--deps-tsv|--github-repos|--github-packages|-h|--help) exec "$helper" install "$@" ;;
        --preset=*) preset=${a#--preset=} ;;
        *) pass="$pass $a" ;;
    esac
done
# `--preset NAME` (two words) is taken out of what is passed on: the answer below decides
prev=""; rest=""
for a in $pass; do
    if [ "$prev" = "--preset" ]; then preset=$a; prev=""; continue; fi
    [ "$a" = "--preset" ] && { prev=$a; continue; }
    rest="$rest $a"; prev=""
done
pass=$rest
# No one to ask (a script, a pipe) and no questions wanted: the setup alone, exactly as before the questions existed
if [ ! -t 0 ] && [ -z "$yes" ] && [ -z "$plan_only" ] && [ -z "${REVISH_INSTALL_ANSWERS:-}" ]; then
    # shellcheck disable=SC2086
    exec "$helper" install ${preset:+--preset "$preset"} $pass
fi

# ---- how it looks
if [ -t 1 ] && [ -z "${NO_COLOR:-}" ]; then B=$(printf '\033[1m'); D=$(printf '\033[2m'); G=$(printf '\033[32m'); Y=$(printf '\033[33m'); R=$(printf '\033[31m'); N=$(printf '\033[0m')
else B=""; D=""; G=""; Y=""; R=""; N=""; fi
say() { printf '%s\n' "$*"; }
title() { printf '\n%s%s%s\n' "$B" "$1" "$N"; [ -n "${2:-}" ] && printf '%s%s%s\n' "$D" "$2" "$N"; return 0; }
# an answer: from the keyboard, or the next line of REVISH_INSTALL_ANSWERS (a file: tests, unattended installs)
answers=${REVISH_INSTALL_ANSWERS:-}
[ -n "$answers" ] && exec 3<"$answers"
ask() {             # ask PROMPT -> $reply
    printf '%s ' "$1"
    if [ -n "$yes" ]; then reply=""; say ""
    elif [ -n "$answers" ]; then IFS= read -r reply <&3 || reply=""; say "$reply"
    else IFS= read -r reply || reply=""; fi
}
have() {            # is this package on the computer
    if [ -n "${REVISH_INSTALL_INSTALLED+x}" ]; then case " $REVISH_INSTALL_INSTALLED " in *" $1 "*) return 0 ;; *) return 1 ;; esac; fi
    pacman -Qq "$1" >/dev/null 2>&1
}
command -v pacman >/dev/null 2>&1 || [ -n "${REVISH_INSTALL_INSTALLED+x}" ] || {
    say "${Y}This installer proposes packages by their Arch names (pacman). On another system it only sets ReviSH up:${N}"
    exec "$helper" install ${preset:+--preset "$preset"} $pass
}

# choose NAME... : numbers picked from a list -> $picked (the names); "a" all, Enter none
choose() {
    ask "${D}numbers (1 3), a = all, Enter = none:${N}"
    picked=""
    [ "$reply" = a ] || [ "$reply" = A ] && { picked="$*"; return; }
    for n in $reply; do
        case "$n" in *[!0-9]*|"") continue ;; esac
        i=0
        for name in "$@"; do i=$((i + 1)); [ "$i" = "$n" ] && picked="$picked $name"; done
    done
}
# list NAME:WORDS... : a numbered list, what is installed marked
list() {
    i=0
    for item in "$@"; do
        i=$((i + 1)); name=${item%%:*}; words=${item#*:}
        if have "$name"; then mark="${G}installed${N}"; else mark=""; fi
        printf '  %s%2d%s  %-18s %s%s%s  %s\n' "$B" "$i" "$N" "$name" "$D" "$words" "$N" "$mark"
    done
}
names() { for item in "$@"; do printf '%s ' "${item%%:*}"; done; }
missing() { out=""; for p in "$@"; do have "$p" || out="$out $p"; done; printf '%s' "$out"; }

say "${B}ReviSH${N}  a desktop shell for Hyprland, Wayfire and labwc"
say "${D}Nothing is installed or changed until you have seen the plan and said yes.${N}"

# ---------------------------------------------------------------------------------------------- 1. the compositors
title "1. Compositors" "ReviSH runs on these three. At least one, as many as all three; you pick one at login."
set -- "hyprland:tiling and floating, the most effects" "wayfire:floating, plugins, the 3D desktop" "labwc:light, classic stacking windows"
list "$@"
there=""; for c in hyprland wayfire labwc; do have "$c" && there="$there $c"; done
if [ -n "$there" ]; then say "${D}Here already:$there. Add more?${N}"; else say "${Y}None is installed yet: pick at least one.${N}"; fi
compositors=""
while :; do
    choose hyprland wayfire labwc
    compositors=$picked
    [ -n "$there$compositors" ] && break
    [ -n "$yes" ] && { compositors=" labwc"; say "${D}(none here and no one to ask: labwc, the lightest)${N}"; break; }
    say "${R}ReviSH needs one of them.${N}"
done
# labwc newly chosen gets ReviSH's configuration written; one that is here already keeps yours (--labwc asks for it)
want_labwc=""; case " $compositors " in *" labwc "*) case " $there " in *" labwc "*) ;; *) want_labwc=1 ;; esac ;; esac

# ---------------------------------------------------------------------------------------------- 2. the look
title "2. The look to start on" "A preset is a whole desktop: colours, shapes, the bar, the launcher. Settings → Presets changes it any time."
tab=$(printf '\t')
machine=$(cat /sys/class/dmi/id/product_family /sys/class/dmi/id/product_version 2>/dev/null | tr 'A-Z\n' 'a-z ')
[ -n "${REVISH_DMI:-}" ] && machine=$(printf '%s' "$REVISH_DMI" | tr 'A-Z' 'a-z')
presets=$("$helper" adapter presets table 2>/dev/null)
i=0; preset_names=""
old_ifs=$IFS; IFS='
'
for row in $presets; do
    f() { printf '%s' "$row" | cut -f"$1"; }          # by position: an empty field stays a field
    name=$(f 1); family=$(f 2); only=$(f 4); about=$(f 5)
    case "$only" in dmi:*) case "$machine" in *"${only#dmi:}"*) ;; *) continue ;; esac ;; esac       # a look for one kind of machine only
    i=$((i + 1)); preset_names="$preset_names|$name"
    if [ -z "$family" ]; then printf '  %s%2d  %s%s\n' "$B" "$i" "$name" "$N"; else printf '  %s%2d%s    %s %s(of %s)%s\n' "$B" "$i" "$N" "$name" "$D" "$family" "$N"; fi
    printf '        %s%s%s\n' "$D" "$(printf '%s' "$about" | cut -c1-110)" "$N"
done
IFS=$old_ifs
if [ -z "$preset" ]; then
    ask "${D}a number, Enter = STANDARD:${N}"
    case "$reply" in
        ''|*[!0-9]*) preset=STANDARD ;;
        *) preset=$(printf '%s' "$preset_names" | cut -d'|' -f$((reply + 1))); [ -n "$preset" ] || preset=STANDARD ;;
    esac
else say "${D}given on the command line: $preset${N}"; fi

# ---------------------------------------------------------------------------------------------- 3. optional software
title "3. Optional software" "None of it is needed. Pick what you want on this desktop; what is here already is marked."
extras=""
group() {           # group TITLE NAME:WORDS...
    title=$1; shift
    printf '\n %s%s%s\n' "$B" "$title" "$N"
    list "$@"
    # shellcheck disable=SC2046
    choose $(names "$@")
    extras="$extras$picked"
}
group "Terminals" "alacritty:the one ReviSH's keys open by default" "foot:small and fast" "kitty:tabs, images, ligatures"
group "File managers" "nemo:the one ReviSH's right-click actions are made for" "dolphin:KDE's" "thunar:light" "pcmanfm-qt:the lightest"
group "Browsers" "firefox:" "chromium:"
group "Media" "mpv:video and music (GLOAM uses it)" "yt-dlp:links and downloads (SIPHON, GLOAM)" "imv:a picture viewer"
group "Virtual machines" "qemu-full:QEMU, every architecture" "libvirt:the service SYSADMIN's COMPUTE talks to" "virt-manager:a window for them" "dnsmasq:their network" "edk2-ovmf:UEFI for them"
group "Containers" "podman:rootless containers (COMPUTE)" "docker:" "distrobox:other distributions in a container"
group "Local AI" "llama-cpp:the server NOX and COMPUTE start models with"
group "Login screen" "sddm:the graphical login ReviSH has a theme for" "greetd:the small one ReviSH's own greeter uses"

# ---------------------------------------------------------------------------------------------- 4. what ReviSH's features use
title "4. What ReviSH's own features use" "Missing on this computer. Each feature works without its program, it just is not there."
deps=$("$helper" install --deps-tsv 2>/dev/null)
i=0; dep_names=""
old_ifs=$IFS; IFS='
'
for row in $deps; do
    f() { printf '%s' "$row" | cut -f"$1"; }
    grp=$(f 1); pkg=$(f 3); why=$(f 4); ok=$(f 5)
    [ "$grp" = recommended ] || [ "$grp" = optional ] || continue
    case "$pkg" in "("*) continue ;; esac                    # built as your user by a script of ReviSH's: not a package
    case " labwc hyprland wayfire alacritty nemo mpv sddm $extras " in *" $pkg "*) continue ;; esac     # asked about above
    if [ -n "${REVISH_INSTALL_INSTALLED+x}" ]; then have "$pkg" && continue; else [ "$ok" = 1 ] && continue; fi
    case " $dep_names " in *" $pkg "*) continue ;; esac
    i=$((i + 1)); dep_names="$dep_names $pkg"
    printf '  %s%2d%s  %-22s %s%s%s%s\n' "$B" "$i" "$N" "$pkg" "$D" "$why" "$N" "$([ "$grp" = recommended ] && printf '  %srecommended%s' "$Y" "$N")"
done
IFS=$old_ifs
features=""
if [ -z "$dep_names" ]; then say "  ${G}nothing is missing${N}"
else
    # shellcheck disable=SC2086
    choose $dep_names
    features=$picked
fi

# ---------------------------------------------------------------------------------------------- 5. the author's other programs
title "5. More from the same author" "github.com/Re-V0, as it is today. Arch packages from each program's latest release."
apps=""; app_urls=""; app_list=""
github=${REVISH_INSTALL_GITHUB:-}                  # tests: a folder with repos.json and <name>.json instead of the network
fetch() {           # fetch WHAT -> stdout (the GitHub API's answer)
    if [ -n "$github" ]; then cat "$github/$1.json" 2>/dev/null; return; fi
    case "$1" in
        repos) curl -fsSL --max-time 20 "https://api.github.com/users/Re-V0/repos?per_page=100" 2>/dev/null ;;
        *) curl -fsSL --max-time 20 "https://api.github.com/repos/Re-V0/$1/releases/latest" 2>/dev/null ;;
    esac
}
if [ -n "$yes" ]; then reply=n; say "${D}(no questions: GitHub is not asked)${N}"; else ask "${D}look at GitHub now? [Y/n]${N}"; fi
case "$reply" in n|N|no|No) say "${D}  skipped${N}" ;; *)
    repos=$(fetch repos | "$helper" install --github-repos 2>/dev/null)
    if [ -z "$repos" ]; then say "  ${Y}GitHub did not answer (or curl is missing): skipped. Run the installer again any time.${N}"
    else
        i=0
        old_ifs=$IFS; IFS='
'
        for row in $repos; do
            repo=$(printf '%s' "$row" | cut -f1); about=$(printf '%s' "$row" | cut -f2)
            pk=$(fetch "$repo" | "$helper" install --github-packages 2>/dev/null | sed -n 1p)
            [ -n "$pk" ] || continue                              # no Arch package in its latest release
            tag=$(printf '%s' "$pk" | cut -f1); file=$(printf '%s' "$pk" | cut -f2); url=$(printf '%s' "$pk" | cut -f3)
            pkgname=${file%%-[0-9]*}
            i=$((i + 1)); app_list="$app_list $repo"; app_urls="$app_urls
$repo$tab$file$tab$url"
            printf '  %s%2d%s  %-12s %s%s%s  %s  %s\n' "$B" "$i" "$N" "$repo" "$D" "$tag" "$N" "$(printf '%s' "$about" | cut -c1-70)" "$(have "$pkgname" && printf '%sinstalled%s' "$G" "$N")"
        done
        IFS=$old_ifs
        if [ -z "$app_list" ]; then say "  ${D}no packages there right now${N}"
        else
            # shellcheck disable=SC2086
            choose $app_list
            apps=$picked
        fi
    fi ;;
esac

# ---------------------------------------------------------------------------------------------- the plan
# shellcheck disable=SC2086
packages=$(missing $compositors $extras $features | tr ' ' '\n' | awk 'NF && !seen[$0]++' | tr '\n' ' ')
cache="${XDG_CACHE_HOME:-$HOME/.cache}/revish/install"
downloads=""; files=""
for a in $apps; do
    line=$(printf '%s\n' "$app_urls" | awk -F"$tab" -v r="$a" '$1 == r { print; exit }')
    [ -n "$line" ] || continue
    file=$(printf '%s' "$line" | cut -f2); url=$(printf '%s' "$line" | cut -f3)
    downloads="$downloads
$url$tab$cache/$file"; files="$files $cache/$file"
done
setup="$helper install --preset \"$preset\"${want_labwc:+ --labwc}$pass"

title "The plan"
[ -n "$packages" ] && say "  ${B}packages${N}      sudo pacman -S --needed $packages" || say "  ${B}packages${N}      ${D}nothing to add${N}"
if [ -n "$files" ]; then
    printf '%s\n' "$downloads" | while IFS=$tab read -r url dest; do [ -n "$url" ] && say "  ${B}download${N}      $url"; done
    say "                ${D}into $cache${N}"
    say "  ${B}programs${N}      sudo pacman -U$files"
    say "                ${Y}not verified by a signature: you trust what github.com/Re-V0 serves over HTTPS${N}"
fi
say "  ${B}ReviSH${N}        the look: $preset$([ -n "$want_labwc" ] && printf ' · labwc gets its configuration (yours is backed up first)')"
say "                ${D}$setup${N}"
[ -n "$plan_only" ] && { say ""; say "${D}--plan: nothing was changed.${N}"; exit 0; }

ask "
${B}Go on?${N} [y/N]"
case "$reply" in y|Y|yes|Yes) ;; *) [ -n "$yes" ] || { say "Nothing was changed."; exit 0; } ;; esac

# ---- the root part: run with sudo only on your word, else printed
root_cmds=""
[ -n "$packages" ] && root_cmds="sudo pacman -S --needed $packages"
if [ -n "$files" ]; then
    mkdir -p "$cache"
    printf '%s\n' "$downloads" | while IFS=$tab read -r url dest; do
        [ -n "$url" ] || continue
        say "${D}downloading $(basename "$dest")${N}"
        curl -fL --retry 2 -o "$dest.part" "$url" && mv -f "$dest.part" "$dest" || { say "${R}could not download $url${N}"; rm -f "$dest.part"; }
    done
    got=""; for f in $files; do [ -s "$f" ] && got="$got $f"; done
    [ -n "$got" ] && root_cmds="$root_cmds${root_cmds:+
}sudo pacman -U$got"
fi
if [ -n "$root_cmds" ]; then
    say ""
    say "${B}These need root:${N}"
    printf '%s\n' "$root_cmds" | sed 's/^/  /'
    if [ -n "$yes" ]; then reply=n; say "${D}(no one to ask: not run; run them yourself, then this installer again)${N}"
    else ask "Run them now with sudo? [y/N]"; fi
    case "$reply" in
        y|Y|yes|Yes)
            printf '%s\n' "$root_cmds" | while IFS= read -r c; do
                [ -n "$c" ] || continue
                # shellcheck disable=SC2086
                $c </dev/tty || say "${R}that did not finish: $c${N}"
            done ;;
        *) say "${D}Run them yourself when you like; the setup below goes on with what is here.${N}" ;;
    esac
fi

# ---- the setup itself
say ""
# shellcheck disable=SC2086
exec "$helper" install --preset "$preset" ${want_labwc:+--labwc} $pass
