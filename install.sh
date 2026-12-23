#!/bin/sh
# ZORIA installer for Hyprland and Wayfire (labwc was dropped on 2026-12-16; ROADMAP 184).
#
#   ./install.sh               ask what you want, show the plan, then do it (in a terminal: full-screen pages, the keys
#                              at the foot of each; --plain asks in plain lines instead)
#   ./install.sh --plan        ask, show the plan, and stop there (nothing is changed)
#   ./install.sh --yes         no questions: what is installed already, the default preset, no extras
#   ./install.sh --sddm        include the ZORIA theme for SDDM in the full setup
#   ./install.sh --sddm-only   apply just the login theme for the active preset (or --preset NAME)
#   ./install.sh --parts       only the parts of ZORIA: full, minimal or part by part, added or taken away later
#   ./install.sh --system-quickshell   leave Quickshell to the system's package. By default the setup builds it at
#                              ZORIA's pin (packaging/quickshell.pin) for this system's Qt, as you, into
#                              ~/.local/share/zoria/quickshell; the plan lists that download before anything happens
#   ./install.sh --check       only report what is installed and what is missing
#   ./install.sh --uninstall   remove the ZORIA parts again
#   ./install.sh --no-fish-profile   with any of the above that install: leave out the profile for interactive fish
#                              (and take away one that was installed); without it the profile goes in beside your
#                              config.fish, which is never touched: ls, ll and la through eza, and the usual shortcuts
#   ./install.sh --pad-wake    with the setup: let a USB gamepad wake the computer (a udev rule in /etc/udev/rules.d,
#                              integrations/udev/70-zoria-pad-wake.rules; root). CART first (--interface cart) adds it
#   ./install.sh --help        every option of the setup itself (--preset, --sddm, --greeter, --system ...)
#
# It asks these things, each with what is on this computer already marked:
#   1. the compositors (at least one: Hyprland or Wayfire)
#   2. the look to start on (the preset families; every one can be changed later in Settings)
#   3. how the session starts: the desktop, or CART first (the couch screen, for a gamepad; --interface desktop|cart)
#   4. optional software, by kind: terminals, file managers, browsers, media, virtual machines, containers, local AI
#   5. what ZORIA's own features use and is missing here
#   6. the parts of ZORIA itself
#   7. the author's other programs, as they are on GitHub today (github.com/Voyd0Molnar: asked when you get there)
# Then it shows one plan: the packages, the downloads, the setup. Nothing is installed before you say yes to it. The
# commands that need root are run with sudo only if you say so; otherwise they are printed for you to run. When a
# package transaction fails the installer stops there: the setup is not run on half an installation.
#
# Inside, every list (what was picked, the packages, the files) is one entry a line, never words glued together, and a
# command is run from its separate words: a name can not run into its neighbour.
#
# The setup itself is part of ZORIA's own program (tools/helper, C++): a checkout builds it first (c++ and nothing else).
set -u
# a session started under the shell's earlier names carries REVISH_* or ZAIAC_* (ROADMAP 75); never read in a test,
# and a folder only inside $HOME
[ -n "${ZORIA_BASE_CONFIG_HOME:-}${ZORIA_TEST:-}" ] || for _w in "${REVISH_BASE_CONFIG_HOME:-}" "${ZAIAC_BASE_CONFIG_HOME:-}"; do case "$_w" in "${HOME:-/-}"|"${HOME:-/-}"/*) ZORIA_BASE_CONFIG_HOME=$_w; break ;; esac; done
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
helper="$here/bin/zoria-helper"
nl='
'
tab=$(printf '\t')

# ---- how it looks
if [ -t 1 ] && [ "${TERM:-dumb}" != dumb ] && [ -z "${NO_COLOR:-}" ]; then A=$(printf '\033[1;38;2;242;140;40m'); B=$(printf '\033[1m'); D=$(printf '\033[2m'); G=$(printf '\033[32m'); Y=$(printf '\033[33m'); R=$(printf '\033[31m'); N=$(printf '\033[0m')
else A=""; B=""; D=""; G=""; Y=""; R=""; N=""; fi
say() { printf '%s\n' "$*"; }
ui=""               # set further down: the questions as full-screen pages
title() {
    [ -n "$ui" ] && return 0
    printf '\n%s%s%s\n' "$A" "$1" "$N"
    [ -z "${2:-}" ] || printf '%s%s%s\n' "$D" "$2" "$N"
}

# ---- ZORIA's own program, built here when it is missing or older than its source; what it compiles is shown
if [ ! -x "$helper" ] || [ -w "$here" ]; then
    command -v c++ >/dev/null 2>&1 || [ -x "$helper" ] || { echo "a C++ compiler is required to build ZORIA (sudo pacman -S --needed gcc)" >&2; exit 1; }
    stale=""
    [ -x "$helper" ] || stale=1
    [ -n "$stale" ] || [ -n "$(find "$here/tools/helper" -newer "$helper" \( -name '*.cpp' -o -name '*.hpp' \) 2>/dev/null | sed -n 1p)" ] && stale=1
    if [ -n "$stale" ]; then
        say "${B}Building ZORIA's own program${N} ${D}(tools/helper; the first time takes about a minute)${N}" >&2
        if ZORIA_BUILD_PROGRESS=1 sh "$here/scripts/build-helper.sh" --if-stale >&2; then
            say "${G}Helper ready${N}" >&2
        elif [ -x "$helper" ]; then
            say "${Y}Build failed. Using the previous helper.${N}" >&2
        else
            say "${R}Build failed. Check the compiler output above.${N}" >&2
            exit 1
        fi
    fi
fi

# ---- the old one-shot forms go straight to the setup, as before
sddm_theme=""; theme_only=""; system=""
plan_only=""; yes=""; preset=""; pass=""; want_next=""; plain=""; interface=""; pad_wake=""; parts_mode=""; qs_pin=1
for a in "$@"; do
    if [ "$want_next" = interface ]; then interface=$a; want_next=""; continue; fi
    if [ -n "$want_next" ]; then preset=$a; want_next=""; continue; fi
    case "$a" in
        --sddm) sddm_theme=1 ;;
        --sddm-only) theme_only=1 ;;
        --system) system=1 ;;
        --pad-wake) pad_wake=1; pass="$pass$a$nl" ;;              # the setup installs the rule (with root if allowed)
        -h|--help)
            say "  --sddm-only      apply only the SDDM theme for the active preset (or --preset NAME)"
            say "                   add --plan to preview the change without applying it"
            exec "$helper" install --help ;;
        --plan) plan_only=1 ;;
        --parts) parts_mode=1 ;;
        --quickshell-pin) qs_pin=1 ;;                     # the default since 2026-12-19; kept so the old word still works
        --system-quickshell) qs_pin="" ;;
        --plain) plain=1 ;;
        --yes|-y) yes=1 ;;
        --check|--uninstall|--deps-json|--deps-tsv|--github-repos|--github-packages) exec "$helper" install "$@" ;;
        --preset=*) preset=${a#--preset=} ;;
        --preset) want_next=1 ;;
        --interface=*) interface=${a#--interface=} ;;
        --interface) want_next=interface ;;
        *) pass="$pass$a$nl" ;;                              # one option a line: passed on as they came
    esac
done
[ -z "$want_next" ] || { say "--$([ "$want_next" = interface ] && printf 'interface requires desktop or cart' || printf 'preset requires a name')" >&2; exit 2; }
case "$interface" in ""|desktop|cart) ;; *) say "--interface is desktop or cart, not $interface" >&2; exit 2 ;; esac
if [ -n "$theme_only" ]; then
    [ -z "$pass" ] || { say "--sddm-only cannot run other setup actions" >&2; exit 2; }
    cfg="${ZORIA_BASE_CONFIG_HOME:-${XDG_CONFIG_HOME:-$HOME/.config}}"
    [ -n "$preset" ] || preset=$(cat "$cfg/zoria/preset" 2>/dev/null || echo standard)
    "$helper" adapter sddm "$preset" >/dev/null || exit 1
    say "${A}ZORIA  ·  SDDM${N}  $preset"
    say "  Login theme for all users at next login. The desktop and display manager stay running."
    if [ -n "$plan_only" ]; then say "--plan: nothing was changed."; exit 0; fi
    if [ -n "$yes" ]; then
        say "No sudo in --yes mode. Run --sddm-only without --yes to apply the theme."
        exit 0
    fi
    exec sh "$here/scripts/install-sddm.sh" --apply "$preset"
fi
# run the setup with what was passed on, each option its own word:  setup [MORE...]
setup() {
    [ -z "$sddm_theme" ] || set -- "$@" --sddm
    old_ifs=$IFS; IFS=$nl
    # shellcheck disable=SC2086
    set -- "$@" $pass
    IFS=$old_ifs
    exec "$helper" install "$@"
}
# No one to ask (a script, a pipe) and no questions wanted: the setup alone, exactly as before the questions existed
if [ ! -t 0 ] && [ -z "$yes" ] && [ -z "$plan_only" ] && [ -z "$parts_mode" ] && [ -z "${ZORIA_INSTALL_ANSWERS:-}" ]; then
    # Without a wizard there is no final sudo choice. Honour the explicit flag.
    [ -z "$system" ] || pass="$pass--system$nl"
    [ -z "$interface" ] || pass="$pass--interface$nl$interface$nl"
    if [ -n "$preset" ]; then setup --preset "$preset"; else setup; fi
fi

# an answer: from the keyboard, or the next line of ZORIA_INSTALL_ANSWERS (a file: tests, unattended installs)
answers=${ZORIA_INSTALL_ANSWERS:-}
[ -n "$answers" ] && exec 3<"$answers"
ask() {             # ask PROMPT -> $reply
    printf '%s ' "$1"
    if [ -n "$yes" ]; then reply=""; say ""
    elif [ -n "$answers" ]; then IFS= read -r reply <&3 || reply=""; say "$reply"
    else IFS= read -r reply || reply=""; fi
}
have() {            # is this package on the computer
    if [ -n "${ZORIA_INSTALL_INSTALLED+x}" ]; then case " $ZORIA_INSTALL_INSTALLED " in *" $1 "*) return 0 ;; *) return 1 ;; esac; fi
    pacman -Qq "$1" >/dev/null 2>&1
}
command -v pacman >/dev/null 2>&1 || [ -n "${ZORIA_INSTALL_INSTALLED+x}" ] || [ -n "$parts_mode" ] || {
    if [ -n "$plan_only" ]; then
        say "Package planning requires pacman. --plan: nothing was changed."
        exit 0
    fi
    if [ -n "$system" ] && [ -z "$yes" ]; then pass="$pass--system$nl"; fi
    [ -z "$interface" ] || pass="$pass--interface$nl$interface$nl"
    say "${Y}This installer proposes packages by their Arch names (pacman). On another system it only sets ZORIA up:${N}"
    if [ -n "$preset" ]; then setup --preset "$preset"; else setup; fi
}

# ---- the pages (tools/helper/tui.cpp): in a terminal, with someone at it, each question is one full-screen page. Asked
# for plain lines (--plain), answered from a file, or with no terminal to draw on, the questions are plain lines as before.
[ -t 0 ] && [ -t 1 ] && [ -z "$yes" ] && [ -z "$answers" ] && [ -z "$plain" ] && [ "${TERM:-dumb}" != dumb ] && ui=1
steps="Compositors|Look|Interface|Software|Features|Parts|More|Plan"
spec=""
[ -n "$ui" ] && { spec=$(mktemp "${TMPDIR:-/tmp}/zoria-install.XXXXXX") || ui=""; }
[ -n "$spec" ] && trap 'rm -f "$spec"' EXIT
# page MODE STEP TITLE ABOUT -> $picked (what is in "$spec" is asked). Leaving the page (q) leaves the installer with
# nothing changed; a terminal that can not show it turns the pages off (the caller then asks in lines).
page() {
    picked=$("$helper" tui --mode "$1" --step "$2" --steps "$steps" --title "$3" --about "$4" --input "$spec"); code=$?
    case "$code" in
        0) [ -n "$picked" ] && picked="$picked$nl"; return 0 ;;
        1) say "Nothing was changed."; exit 0 ;;
        *) ui=""; return 1 ;;
    esac
}
# Both pickers display the theme as an action, never as a pacman package.
describe_entry() {
    label=$1
    all=1
    if [ "$1" = "@sddm" ]; then
        label="ZORIA SDDM theme"
        all=""
    else
        for p in $1; do have "$p" || all=""; done
    fi
}
# entries ITEMS [PICKED] -> lines for "$spec" from "name<TAB>words" lines: what is here marked, what is in PICKED ticked
entries() {
    printf '%s\n' "$1" | while IFS=$tab read -r name words; do
        [ -n "$name" ] || continue
        flags=""
        describe_entry "$name"
        [ -n "$all" ] && flags="installed"
        case "$nl${2:-}" in *"$nl$name$nl"*) flags="$flags on" ;; esac
        printf 'I\t%s\t%s\t%s\t%s\n' "$name" "$label" "$words" "$flags"
    done
}

# Empty columns matter (e.g. a preset with no parent). IFS would merge
# consecutive tabs. Split in the shell instead of spawning cut for each field.
fields() {
    rest="$1$tab$tab$tab$tab$tab"
    f1=${rest%%"$tab"*}; rest=${rest#*"$tab"}
    f2=${rest%%"$tab"*}; rest=${rest#*"$tab"}
    f3=${rest%%"$tab"*}; rest=${rest#*"$tab"}
    f4=${rest%%"$tab"*}; rest=${rest#*"$tab"}
    f5=${rest%%"$tab"*}
}

# ---- lists: one entry a line
count() { printf '%s' "$1" | grep -c . ; }                       # how many entries
nth() { printf '%s\n' "$1" | sed -n "${2}p"; }                   # entry number N
# choose OPTIONS -> $picked: the entries whose numbers were typed (one a line; an entry may be several packages).
# The hint names the real range; a number outside it is said to be so and the question is asked again.
choose() {
    opts=$1; total=$(count "$opts")
    picked=""
    [ "$total" -gt 0 ] || return 0
    while :; do
        if [ "$total" = 1 ]; then ask "${D}1 to take it, Enter = no:${N}"
        else ask "${D}numbers from 1 to $total (for example: 1 $total), a = all, Enter = none:${N}"; fi
        picked=""; bad=""
        case "$reply" in a|A) picked=$opts$nl; return 0 ;; esac
        set -f
        for n in $reply; do
            set +f
            case "$n" in *[!0-9]*|"") bad="$bad $n"; continue ;; esac
            if [ "$n" -ge 1 ] && [ "$n" -le "$total" ]; then picked="$picked$(nth "$opts" "$n")$nl"; else bad="$bad $n"; fi
        done
        [ -z "$bad" ] && return 0
        say "${R}not in the list:$bad${N} ${D}(there are $total)${N}"
        [ -n "$yes" ] && return 0
    done
}
# show ITEMS: a numbered list from "name<TAB>words" lines, what is installed marked
show() {
    i=0
    printf '%s\n' "$1" | while IFS=$tab read -r name words; do
        [ -n "$name" ] || continue
        i=$((i + 1))
        mark=""
        describe_entry "$name"
        [ -n "$all" ] && mark="${G}installed${N}"
        printf '  %s%2d%s  %-24s %s%s%s  %s\n' "$B" "$i" "$N" "$label" "$D" "$words" "$N" "$mark"
    done
}
first_column() { printf '%s\n' "$1" | cut -f1 | grep . ; }
# wrap TEXT: folded at the terminal's width with an indent, never cut
width=$( (stty size 2>/dev/null || echo "24 100") | cut -d' ' -f2); case "$width" in ''|*[!0-9]*) width=100 ;; esac
[ "$width" -gt 120 ] && width=120; [ "$width" -lt 50 ] && width=50
wrap() { printf '%s\n' "$1" | fold -s -w $((width - 9)) | sed 's/[[:space:]]*$//; s/^/        /'; }

say "${A}ZORIA${N}  ${B}SETUP${N}   ·   Hyprland / Wayfire"
say "${D}Nothing is installed or changed until you have seen the plan and said yes.${N}"

wanted=""                                   # every package asked for: one a line
want() {
    if [ "$1" = "@sddm" ]; then sddm_theme=1; return; fi
    for p in $1; do wanted="$wanted$p$nl"; done
}
want_all() { old=$IFS; IFS=$nl; for e in $1; do IFS=$old; want "$e"; IFS=$nl; done; IFS=$old; }
stop() { say ""; say "${R}$1${N}"; say "Nothing more was done: fix that and run the installer again (what was installed stays)."; exit 1; }

# ./install.sh --parts: only the Parts page, the packages its parts need, and the parts set up; nothing else is asked
if [ -z "$parts_mode" ]; then
# ---------------------------------------------------------------------------------------------- welcome
# Before the questions: what is safe to try. Every choice below can be undone, so the page invites trying things.
welcome="Pick what looks interesting, not what looks safe: nothing here is for good.
The look is a starting point. Settings → Presets swaps the whole desktop in one click, and you can switch back.
Left-click the desktop to move the bar, the dock and widgets around; Ctrl+Z takes back each step.
Your own compositor configs are backed up before ZORIA writes beside them, and your config.fish is never touched.
Leave out any part on the Parts page, and run the installer again later to add it.
./install.sh --uninstall takes ZORIA away again; the packages you add stay yours.
Try the zoria command in a terminal (zoria stat, zoria ls): the desktop is a filesystem you can read and write."
if [ -n "$ui" ]; then
    { printf '%s\n' "$welcome" | sed 's/^/T\t/'
      printf 'I\tgo\tStart\ton to the questions (still nothing is changed)\t\n'
      printf 'I\tleave\tLeave\tnothing is changed\t\n'; } > "$spec"
    if page confirm 0 "Welcome to ZORIA" "A desktop to play with. Here is why you can try anything:"; then
        case "$picked" in leave*) say "Nothing was changed."; exit 0 ;; esac
    fi
fi
if [ -z "$ui" ]; then
    title "Welcome" "A desktop to play with. Here is why you can try anything:"
    printf '%s\n' "$welcome" | while IFS= read -r line; do printf '%s  · %s%s\n' "$D" "$line" "$N"; done
fi


# ---------------------------------------------------------------------------------------------- 1. the compositors
title "1. Compositors" "Hyprland and Wayfire. At least one; you pick one at login."
comps_all="hyprland${tab}tiling and floating, the most effects
wayfire${tab}floating, plugins, the 3D desktop"
there=""; for c in hyprland wayfire; do have "$c" && there="$there $c"; done
if [ -z "$ui" ]; then
    show "$comps_all"
    if [ -n "$there" ]; then say "${D}Here already:$there. Add more?${N}"; else say "${Y}None is installed yet: pick at least one.${N}"; fi
fi
compositors=""; comp_note=""
while :; do
    if [ -n "$ui" ]; then
        entries "$comps_all" > "$spec"
        page multi 1 "Compositors" "Hyprland and Wayfire. You pick one at login.$([ -n "$there" ] && printf ' Here already:%s; add more if you like.' "$there" || printf ' None is installed yet: pick at least one.')$comp_note" \
            || { show "$comps_all"; choose "$(first_column "$comps_all")"; }
        comp_note=" ZORIA needs one of them."
    else choose "$(first_column "$comps_all")"; fi
    compositors=$picked
    [ -n "$there$compositors" ] && break
    [ -n "$yes" ] && { compositors="wayfire$nl"; say "${D}(none here and no one to ask: wayfire)${N}"; break; }
    say "${R}ZORIA needs one of them.${N}"
done
want_all "$compositors"
sessions=""; for c in hyprland wayfire; do case "$nl$compositors $there " in *"$nl$c$nl"*|*" $c "*) sessions="$sessions $c" ;; esac; done

# ---------------------------------------------------------------------------------------------- 2. the look
title "2. The look to start on" "A preset is a whole desktop: colours, shapes, the bar, the launcher. Settings → Presets changes it any time."
machine=$(cat /sys/class/dmi/id/product_family /sys/class/dmi/id/product_version 2>/dev/null | tr 'A-Z\n' 'a-z ')
[ -n "${ZORIA_DMI:-}" ] && machine=$(printf '%s' "$ZORIA_DMI" | tr 'A-Z' 'a-z')
presets=$("$helper" adapter presets table 2>/dev/null)
[ -n "$ui" ] && : > "$spec"
preset_names=""; i=0
old_ifs=$IFS; IFS=$nl
for row in $presets; do
    IFS=$old_ifs
    fields "$row"; name=$f1; family=$f2; only=$f4; about=$f5
    case "$only" in dmi:*) case "$machine" in *"${only#dmi:}"*) ;; *) IFS=$nl; continue ;; esac ;; esac       # a look for one kind of machine only
    i=$((i + 1)); preset_names="$preset_names$name$nl"
    if [ -n "$ui" ]; then
        # a family's own look is a heading with itself under it, its variants follow
        [ -z "$family" ] && printf 'H\t%s\n' "$name" >> "$spec"
        printf 'I\t%s\t%s\t%s\t%s\n' "$name" "$name" "$about" "$([ "$name" = "${preset:-STANDARD}" ] && printf on)" >> "$spec"
    elif [ -z "$family" ]; then printf '  %s%2d  %s%s\n' "$B" "$i" "$name" "$N"; else printf '  %s%2d%s    %s %s(of %s)%s\n' "$B" "$i" "$N" "$name" "$D" "$family" "$N"; fi
    [ -n "$ui" ] || { printf '%s' "$D"; wrap "$about"; printf '%s' "$N"; }
    IFS=$nl
done
IFS=$old_ifs
if [ -n "$ui" ] && [ -z "$preset" ] && page one 2 "The look to start on" "A preset is a whole desktop: colours, shapes, the bar, the launcher. Settings → Presets changes it any time."; then
    preset=$(printf '%s' "$picked" | sed -n 1p); [ -n "$preset" ] || preset=STANDARD
elif [ -z "$preset" ]; then
    total=$(count "$preset_names")
    while :; do
        ask "${D}a number from 1 to $total, Enter = STANDARD:${N}"
        case "$reply" in
            '') preset=STANDARD; break ;;
            *[!0-9]*) say "${R}a number, or Enter${N}" ;;
            *) if [ "$reply" -ge 1 ] && [ "$reply" -le "$total" ]; then preset=$(nth "$preset_names" "$reply"); break; else say "${R}not in the list: $reply${N} ${D}(there are $total)${N}"; fi ;;
        esac
        [ -n "$yes" ] && { preset=STANDARD; break; }
    done
else say "${D}given on the command line: $preset${N}"; fi

# ---------------------------------------------------------------------------------------------- 3. the interface
# The desktop, or CART first (services/Cart.qml): the couch screen for a gamepad and a television, for people coming from
# a Steam Deck or a Steam Machine (ROADMAP Open work 7.7). On a Valve machine CART is the suggestion; with no one to ask
# (--yes) it is the desktop. CART first sets config.cartAtStart and config.cartPadGuide; Settings → CART changes both.
iface_about="The desktop, or CART first: the couch screen for a gamepad and a television, as on a Steam Deck. Leaving CART reaches the desktop. Settings → CART changes it any time."
title "3. How the session starts" "$iface_about"
device=$(cat /sys/class/dmi/id/sys_vendor /sys/class/dmi/id/product_name /sys/class/dmi/id/product_family 2>/dev/null | tr 'A-Z\n' 'a-z ')
[ -n "${ZORIA_DMI:-}" ] && device=$(printf '%s' "$ZORIA_DMI" | tr 'A-Z' 'a-z')
suggest=desktop; suggest_note=""
case "$device" in *valve*|*jupiter*|*galileo*|*"steam deck"*|*"steam machine"*) suggest=cart; suggest_note=" This looks like a Steam Deck or a Steam Machine: CART is suggested." ;; esac
iface_desktop="the bar, the dock and your windows, as the look draws them"
iface_cart="the session opens on the couch screen: games, music, video and pictures, walked with a gamepad; leaving it reaches the desktop, and the pad's guide button opens it again"
if [ -n "$interface" ]; then say "${D}given on the command line: $interface${N}"
elif [ -n "$yes" ]; then interface=desktop; say "${D}(no questions: the desktop)${N}"
else
    if [ -n "$ui" ]; then
        { printf 'I\tdesktop\tThe desktop\t%s\t%s\n' "$iface_desktop" "$([ "$suggest" = desktop ] && printf on)"
          printf 'I\tcart\tCART first\t%s\t%s\n' "$iface_cart" "$([ "$suggest" = cart ] && printf on)"; } > "$spec"
        if page one 3 "How the session starts" "$iface_about$suggest_note"; then
            interface=$(printf '%s' "$picked" | sed -n 1p); [ -n "$interface" ] || interface=$suggest
        fi
    fi
    if [ -z "$interface" ]; then
        printf '  %s%2d  the desktop%s\n' "$B" 1 "$N"; printf '%s' "$D"; wrap "$iface_desktop"; printf '%s' "$N"
        printf '  %s%2d  CART first%s\n' "$B" 2 "$N"; printf '%s' "$D"; wrap "$iface_cart"; printf '%s' "$N"
        [ -z "$suggest_note" ] || say "${D}${suggest_note# }${N}"
        while :; do
            ask "${D}1 or 2, Enter = $([ "$suggest" = cart ] && printf 'CART first' || printf 'the desktop'):${N}"
            case "$reply" in
                '') interface=$suggest; break ;;
                1) interface=desktop; break ;;
                2) interface=cart; break ;;
                *) say "${R}not in the list: $reply${N} ${D}(there are 2)${N}" ;;
            esac
        done
    fi
fi
if [ "$interface" = cart ]; then iface_plan="CART first: the session opens on the couch screen, leaving it reaches the desktop; the pad's guide button opens it again"
else iface_plan="the desktop (Settings → CART can start in CART instead)"; fi
# Waking from the pad (ROADMAP 187): a root udev rule lets a USB gamepad's port wake the computer, never a mouse or a
# keyboard. CART first brings it; on the desktop only --pad-wake does. The setup installs it with the other root steps.
[ "$interface" = cart ] && pad_wake=1
wake_plan=""
[ -z "$pad_wake" ] || wake_plan="a USB gamepad may wake the computer: /etc/udev/rules.d/70-zoria-pad-wake.rules (needs root; gamepads only)"

# ---------------------------------------------------------------------------------------------- 4. optional software
title "4. Optional software" "None of it is needed. Pick what you want on this desktop; what is here already is marked."
asked=" hyprland wayfire "               # packages a question above already covered: not asked twice below
[ -n "$ui" ] && : > "$spec"
software=""         # every entry offered on the page, to tick the right ones off afterwards
group() {           # group TITLE ITEMS ("name<TAB>words" lines)
    if [ -n "$ui" ]; then
        printf 'H\t%s\n' "$1" >> "$spec"; entries "$2" >> "$spec"
        for p in $(first_column "$2"); do asked="$asked$p "; done
        return 0
    fi
    printf '\n %s%s%s\n' "$B" "$1" "$N"
    show "$2"
    choose "$(first_column "$2")"
    want_all "$picked"
    for p in $(first_column "$2"); do asked="$asked$p "; done
}
group "Terminals" "alacritty${tab}the one ZORIA's keys open by default
foot${tab}small and fast
kitty${tab}tabs, images, ligatures"
group "File managers" "nemo${tab}the one ZORIA's right-click actions are made for
dolphin${tab}KDE's
thunar${tab}light
pcmanfm-qt${tab}the lightest"
group "Browsers" "firefox${tab}
chromium${tab}"
group "Media" "mpv${tab}video and music (the music player plays through it)
yt-dlp${tab}links and downloads (SIPHON)
imv${tab}a picture viewer"
group "Virtual machines" "qemu-full${tab}QEMU, every architecture
libvirt${tab}the service SYSADMIN's COMPUTE talks to
virt-manager${tab}a window for them
dnsmasq${tab}their network
edk2-ovmf${tab}UEFI for them"
group "Containers" "podman${tab}rootless containers (COMPUTE)
docker${tab}
distrobox${tab}other distributions in a container"
group "Local AI" "llama-cpp${tab}the server NOX and COMPUTE start models with"
login_options="sddm${tab}install the display manager
greetd${tab}the display manager for ZORIA's standalone greeter"
if [ -z "$sddm_theme" ]; then
    login_options="$login_options${nl}@sddm${tab}use $preset at login for all users (includes SDDM, no service switch)"
fi
group "Login screen" "$login_options"
if [ -n "$ui" ]; then
    page multi 4 "Optional software" "None of it is needed. Pick what you want on this desktop; what is here already is marked." && want_all "$picked"
fi

# ---------------------------------------------------------------------------------------------- 5. what ZORIA's features use
title "5. What ZORIA's own features use" "Missing on this computer. Each feature works without its program, it just is not there."
deps=$("$helper" install --deps-tsv 2>/dev/null)
features=""                                    # "packages<TAB>what for" lines: an entry may be two packages, it is still one entry
old_ifs=$IFS; IFS=$nl
for row in $deps; do
    IFS=$old_ifs
    fields "$row"; grp=$f1; pkg=$f3; why=$f4; ok=$f5
    IFS=$nl
    [ "$grp" = recommended ] || [ "$grp" = optional ] || continue
    case "$pkg" in "("*|"") continue ;; esac                 # built as your user by a script of ZORIA's: not a package
    IFS=$old_ifs
    skip=""; all=1
    for p in $pkg; do
        case "$asked" in *" $p "*) skip=1 ;; esac            # asked about above
        [ -z "${ZORIA_INSTALL_INSTALLED+x}" ] || have "$p" || all=""
    done
    if [ -n "${ZORIA_INSTALL_INSTALLED+x}" ]; then [ -n "$all" ] && skip=1; else [ "$ok" = 1 ] && skip=1; fi
    case "$nl$features" in *"$nl$pkg$tab"*) skip=1 ;; esac     # listed once
    [ -n "$skip" ] || features="$features$pkg$tab$why$([ "$grp" = recommended ] && printf '  (recommended)')$nl"
    IFS=$nl
done
IFS=$old_ifs
if [ -z "$features" ]; then say "  ${G}nothing is missing${N}"
else
    if [ -n "$ui" ] && entries "$features" > "$spec" && page multi 5 "What ZORIA's own features use" "Missing on this computer. Each feature works without its program, it just is not there."; then :
    else show "$features"; choose "$(first_column "$features")"; fi
    want_all "$picked"
fi

fi      # not --parts
# ---------------------------------------------------------------------------------------------- 6. the parts of ZORIA itself
# Three ways (ROADMAP 10): full, everything; minimal, the shell with its presets and themes and no program that runs as
# an application of its own; pick and choose, part by part. --yes takes full. What was picked last time is kept
# (~/.config/zoria/parts-out), so a later run, or ./install.sh --parts on its own, starts from it.
title "6. Parts of ZORIA" "Full, minimal, or part by part; run the installer again (or ./install.sh --parts) to change it later."
parts=$("$helper" install --parts 2>/dev/null)          # name, what, in now, missing packages, in full, in minimal
part_names=$(first_column "$parts")
column_names() { printf '%s\n' "$parts" | awk -F'\t' -v c="$1" '$c == 1 { print $1 }'; }
on_parts=$(column_names 3); [ -z "$on_parts" ] || on_parts="$on_parts$nl"
full_parts=$(column_names 5); [ -z "$full_parts" ] || full_parts="$full_parts$nl"
minimal_parts=$(column_names 6); [ -z "$minimal_parts" ] || minimal_parts="$minimal_parts$nl"
parts_entries() {   # parts_entries NAMES -> "name<TAB>what" lines of those parts, with the packages each would add
    printf '%s\n' "$parts" | while IFS=$tab read -r name what now needs full minimal; do
        case "$nl$1$nl" in *"$nl$name$nl"*)
            adds=""; for p in $needs; do have "$p" || adds="$adds${adds:+ }$p"; done
            printf '%s\t%s%s%s\n' "$name" "$what" "$([ "$name" = rc ] && [ "$full" != 1 ] && printf ' (no rc here yet: 9base or plan9port)')" \
                "$([ -n "$adds" ] && printf ' · adds %s' "$adds")" ;; esac
    done
}
part_missing() { printf '%s\n' "$parts" | awk -F'\t' -v n="$1" '$1 == n { print $4 }'; }
shells="fish${nl}rc"
others=$(printf '%s\n' "$part_names" | grep -vx -e fish -e rc)
same_set() { [ "$(printf '%s' "$1" | sort)" = "$(printf '%s' "$2" | sort)" ]; }
if same_set "$on_parts" "$full_parts"; then how=full; elif same_set "$on_parts" "$minimal_parts"; then how=minimal; else how=pick; fi
[ -z "$yes" ] || how=full
picked_parts=$on_parts
if [ -n "$parts" ] && [ -z "$yes" ]; then
    if [ -n "$ui" ]; then
        { printf 'I\tfull\tZORIA full\tevery part: the shell and all its programs\t%s\n' "$([ "$how" = full ] && printf on)"
          printf 'I\tpick\tPick and choose\tpart by part, on the next page; each says what it adds\t%s\n' "$([ "$how" = pick ] && printf on)"
          printf 'I\tminimal\tZORIA minimal\tthe shell, its presets and their themes; no program of its own\t%s\n' "$([ "$how" = minimal ] && printf on)"
        } > "$spec"
        if page one 6 "How much of ZORIA" "All of it, the shell alone, or part by part. Run the installer again (or ./install.sh --parts) to change it."; then
            how=$(printf '%s' "$picked" | sed -n 1p)
        fi
    fi
    if [ -z "$ui" ]; then
        case "$how" in full) d=f ;; minimal) d=m ;; *) d=p ;; esac
        ask "${D}f = full (every part), m = minimal (the shell alone), p = pick part by part; Enter = $d:${N}"
        case "$reply" in f|F) how=full ;; m|M) how=minimal ;; p|P) how=pick ;; esac
    fi
fi
case "$how" in full) picked_parts=$full_parts ;; minimal) picked_parts=$minimal_parts ;; esac
if [ -n "$parts" ] && [ "$how" = pick ] && [ -z "$yes" ]; then
    if [ -n "$ui" ]; then
        { printf 'H\tYour shell: zoria and styx in it (one or both)\n'
          parts_entries "$shells" | while IFS=$tab read -r name what; do printf 'I\t%s\t%s\t%s\t%s\n' "$name" "$name" "$what" "$(case "$nl$picked_parts$nl" in *"$nl$name$nl"*) printf on ;; esac)"; done
          printf 'H\tThe rest of ZORIA\n'
          parts_entries "$others" | while IFS=$tab read -r name what; do printf 'I\t%s\t%s\t%s\t%s\n' "$name" "$name" "$what" "$(case "$nl$picked_parts$nl" in *"$nl$name$nl"*) printf on ;; esac)"; done
        } > "$spec"
        if page multi 6 "Parts of ZORIA" "Ticked parts are installed. Untick what you do not want; run the installer again any time to add it."; then picked_parts=$picked; fi
    fi
    if [ -z "$ui" ]; then
        all_parts=$(parts_entries "$part_names"); total=$(count "$all_parts")
        while :; do
            i=0
            printf '%s\n' "$all_parts" | while IFS=$tab read -r name what; do
                i=$((i + 1))
                case "$nl$picked_parts" in *"$nl$name$nl"*) mark="${G}in ${N}" ;; *) mark="${D}out${N}" ;; esac
                printf '  %s%2d%s  %s  %-8s %s%s%s\n' "$B" "$i" "$N" "$mark" "$name" "$D" "$what" "$N"
            done
            ask "${D}numbers from 1 to $total to switch in or out (for example: 6), Enter = as marked:${N}"
            [ -n "$reply" ] || break
            bad=""
            set -f
            for n in $reply; do
                set +f
                case "$n" in *[!0-9]*) bad="$bad $n"; continue ;; esac
                if [ "$n" -ge 1 ] && [ "$n" -le "$total" ]; then
                    name=$(nth "$all_parts" "$n" | cut -f1)
                    case "$nl$picked_parts" in
                        *"$nl$name$nl"*) picked_parts=$(printf '%s' "$picked_parts" | grep -vx "$name")$nl ;;
                        *) picked_parts="$picked_parts$name$nl" ;;
                    esac
                else bad="$bad $n"; fi
            done
            [ -z "$bad" ] || say "${R}not in the list:$bad${N} ${D}(there are $total)${N}"
            [ -n "$yes" ] && break
        done
    fi
fi
without=""; with=""
for p in $part_names; do
    case "$nl$picked_parts" in
        *"$nl$p$nl"*) case "$nl$on_parts$nl" in *"$nl$p$nl"*) ;; *) with="$with${with:+,}$p" ;; esac ;;
        *) case "$nl$full_parts$on_parts" in *"$nl$p$nl"*) without="$without${without:+,}$p" ;; esac ;;   # rc with no rc here: out by itself
    esac
done
for p in $picked_parts; do m=$(part_missing "$p"); [ -z "$m" ] || want "$m"; done     # what a part needs comes with it

oneline() { printf '%s' "$1" | tr '\n' ' ' | sed 's/ $//'; }
# ---------------------------------------------------------------------------------------------- --parts: its own short plan
if [ -n "$parts_mode" ]; then
    packages=$(printf '%s' "$wanted" | awk 'NF && !seen[$0]++' | while IFS= read -r p; do have "$p" || printf '%s\n' "$p"; done)
    title "The plan"
    if [ -n "$packages" ]; then say "  ${B}packages${N}      sudo pacman -S --needed $(oneline "$packages")"; else say "  ${B}packages${N}      ${D}nothing to add${N}"; fi
    if [ -z "$without$with" ]; then say "  ${B}parts${N}         as they are: $(oneline "$picked_parts" | sed 's/ /, /g')"
    else
        [ -z "$without" ] || say "  ${B}parts${N}         left out: $(printf '%s' "$without" | sed 's/,/, /g')"
        [ -z "$with" ] || say "  ${B}parts${N}         added: $(printf '%s' "$with" | sed 's/,/, /g')"
    fi
    [ -n "$plan_only" ] && { say ""; say "${D}--plan: nothing was changed.${N}"; exit 0; }
    ask "
${B}Go on?${N} [y/N]"
    case "$reply" in y|Y|yes|Yes) ;; *) [ -n "$yes" ] || { say "Nothing was changed."; exit 0; } ;; esac
    if [ -n "$packages" ]; then
        root_ok=""
        if [ -z "$yes" ]; then ask "Install the packages with sudo? [y/N]"; case "$reply" in y|Y|yes|Yes) root_ok=1 ;; esac; fi
        if [ -n "$root_ok" ]; then
            old_ifs=$IFS; IFS=$nl
            # shellcheck disable=SC2086
            set -- $packages
            IFS=$old_ifs
            sudo pacman -S --needed "$@" </dev/tty || stop "pacman did not install the packages."
        else say ""; say "${B}Run this as well:${N}"; say "  sudo pacman -S --needed $(oneline "$packages")"; fi
    fi
    say ""
    set -- --parts-only
    [ -n "$without" ] && set -- "$@" --without "$without"
    [ -n "$with" ] && set -- "$@" --with "$with"
    exec "$helper" install "$@"
fi

# ---------------------------------------------------------------------------------------------- 7. the author's other programs
title "7. More from the same author" "github.com/Voyd0Molnar, as it is today. Arch packages from each program's latest release."
apps=""                                        # "repo<TAB>file<TAB>url" lines, the ones picked
github=${ZORIA_INSTALL_GITHUB:-}                  # tests: a folder with repos.json and <name>.json instead of the network
fetch() {           # fetch WHAT -> stdout (the GitHub API's answer)
    if [ -n "$github" ]; then cat "$github/$1.json" 2>/dev/null; return; fi
    case "$1" in
        repos) curl -fsSL --max-time 20 "https://api.github.com/users/Voyd0Molnar/repos?per_page=100" 2>/dev/null ;;
        *) curl -fsSL --max-time 20 "https://api.github.com/repos/Voyd0Molnar/$1/releases/latest" 2>/dev/null ;;
    esac
}
if [ -n "$yes" ]; then reply=n; say "${D}(no questions: GitHub is not asked)${N}"
elif [ -n "$ui" ] && printf 'I\tlook\tLook at GitHub now\tAsk github.com/Voyd0Molnar which programs have an Arch package in their latest release\t\nI\tskip\tSkip\tNothing is asked of the network\t\n' > "$spec" \
        && page confirm 7 "More from the same author" "github.com/Voyd0Molnar, as it is today: the author's other programs, as Arch packages from each one's latest release."; then
    case "$picked" in skip*) reply=n ;; *) reply=y ;; esac
else ask "${D}look at GitHub now? [Y/n]${N}"; fi
case "$reply" in n|N|no|No) say "${D}  skipped${N}" ;; *)
    repos=$(fetch repos | "$helper" install --github-repos 2>/dev/null)
    if [ -z "$repos" ]; then say "  ${Y}GitHub did not answer (or curl is missing): skipped. Run the installer again any time.${N}"
    else
        offered=""; i=0
        [ -n "$ui" ] && : > "$spec"
        old_ifs=$IFS; IFS=$nl
        for row in $repos; do
            IFS=$old_ifs
            fields "$row"; repo=$f1; about=$f2
            pk=$(fetch "$repo" | "$helper" install --github-packages 2>/dev/null | sed -n 1p)
            IFS=$nl
            [ -n "$pk" ] || continue                              # no Arch package in its latest release
            fields "$pk"; tag=$f1; file=$f2; url=$f3
            i=$((i + 1)); offered="$offered$repo$tab$file$tab$url$nl"
            if [ -n "$ui" ]; then printf 'I\t%s\t%s  %s\t%s\t%s\n' "$repo$tab$file$tab$url" "$repo" "$tag" "$about" "$(have "${file%%-[0-9]*}" && printf installed)" | awk -F'\t' -v OFS='\t' '{ print $1, $2 "|" $3 "|" $4, $5, $6, $7 }' >> "$spec"
            else
                printf '  %s%2d%s  %-12s %s%s%s  %s\n' "$B" "$i" "$N" "$repo" "$D" "$tag" "$N" "$(have "${file%%-[0-9]*}" && printf '%sinstalled%s' "$G" "$N")"
                IFS=$old_ifs; wrap "$about"; IFS=$nl
            fi
        done
        IFS=$old_ifs
        if [ -z "$offered" ]; then say "  ${D}no packages there right now${N}"
        else
            if [ -n "$ui" ] && page multi 7 "More from the same author" "Arch packages from each program's latest release on github.com/Voyd0Molnar. Not verified by a signature: you trust what GitHub serves over HTTPS."; then
                apps=$(printf '%s' "$picked" | tr '|' "$tab")        # the page's ids carry repo|file|url
            else choose "$offered"; apps=$picked; fi
        fi
    fi ;;
esac

# ---------------------------------------------------------------------------------------------- the plan
sddm_plan=""
if [ -n "$sddm_theme" ]; then
    "$helper" adapter sddm "$preset" >/dev/null || exit 1
    want sddm
    sddm_plan="ZORIA · $preset for all users at next login (sudo). No display manager switch."
fi
# Quickshell at ZORIA's pin (ROADMAP 10; the default, the user 2026-12-19): the plan names the download, and the yes to
# the plan is the yes to it; already built at the pin for this Qt, nothing is downloaded. What building needs comes too.
pin_value() { sed -n "s/^$1=//p" "$here/packaging/quickshell.pin" 2>/dev/null | head -n 1; }
if [ -n "$qs_pin" ] && sh "$here/scripts/build-quickshell.sh" --check >/dev/null 2>&1; then
    qs_pin=""; qs_plan="ZORIA's pinned build, already built for this Qt (~/.local/share/zoria/quickshell)"
elif [ -n "$qs_pin" ]; then
    want "$(pin_value makedepends)"
    _c=$(pin_value commit)
    qs_plan="ZORIA's pinned build: download Quickshell $(pin_value version) (${_c%"${_c#????????????}"}) from $(pin_value repo), built as you into ~/.local/share/zoria/quickshell (--system-quickshell: the system's package instead)"
else qs_plan="the system's package (--system-quickshell)"; fi
# every package asked for, once, without what is here already: one a line
packages=$(printf '%s' "$wanted" | awk 'NF && !seen[$0]++' | while IFS= read -r p; do have "$p" || printf '%s\n' "$p"; done)
cache="${XDG_CACHE_HOME:-$HOME/.cache}/zoria/install"
files=""                                       # where each picked program's package will be: one a line
old_ifs=$IFS; IFS=$nl
for line in $apps; do fields "$line"; files="$files$cache/$f2$nl"; done
IFS=$old_ifs
# the profile for interactive fish: said in the plan where fish is (or is about to be) on this computer
fish_plan=""
case ",$without," in *,fish,*) ;; *)
if command -v fish >/dev/null 2>&1 || printf '%s\n' "$packages" | grep -qx fish; then
    case "$nl$pass" in
        *"$nl--no-fish-profile$nl"*) fish_plan="left out, and taken away if it was installed (--no-fish-profile)" ;;
        *) fish_plan="a profile for interactive shells beside your config.fish, which is not touched: ls, ll and la through eza, the usual shortcuts (leave out: --no-fish-profile)" ;;
    esac
fi
esac

parts_plan() {
    if [ -z "$without$with" ]; then printf 'all of them: %s' "$(oneline "$on_parts" | sed 's/ /, /g')"
    else
        [ -z "$without" ] || printf 'left out: %s' "$(printf '%s' "$without" | sed 's/,/, /g')"
        [ -z "$without" ] || [ -z "$with" ] || printf ' · '
        [ -z "$with" ] || printf 'added: %s' "$(printf '%s' "$with" | sed 's/,/, /g')"
    fi
}
# In pages, the plan is the last page and its buttons are the two questions below (go on? with sudo?) in one.
plan_choice=""
if [ -n "$ui" ] && [ -z "$plan_only" ]; then
    {
        if [ -n "$packages" ]; then printf 'T\tpackages      sudo pacman -S --needed %s\n' "$(oneline "$packages")"; else printf 'T\tpackages      nothing to add\n'; fi
        if [ -n "$apps" ]; then
            old_ifs=$IFS; IFS=$nl
            for line in $apps; do printf 'T\tdownload      %s\n' "${line##*"$tab"}"; done
            IFS=$old_ifs
            printf 'T\tprograms      sudo pacman -U (the downloads, from %s)\n' "$cache"
            printf 'T\t              not verified by a signature: you trust what github.com/Voyd0Molnar serves over HTTPS\n'
        fi
        printf 'T\tZORIA         the look: %s\n' "$preset"
        printf 'T\tinterface     %s\n' "$iface_plan"
        printf 'T\tparts         %s\n' "$(parts_plan)"
        printf 'T\tquickshell    %s\n' "$qs_plan"
        [ -n "$fish_plan" ] && printf 'T\tfish          %s\n' "$fish_plan"
        printf 'T\tlogin screen  a ZORIA entry for:%s (needs root: /usr/share/wayland-sessions)\n' "$sessions"
        [ -z "$sddm_plan" ] || printf 'T\tSDDM theme    %s\n' "$sddm_plan"
        [ -z "$wake_plan" ] || printf 'T\tpad wake      %s\n' "$wake_plan"
        printf 'I\tsudo\tInstall, with sudo\tapply the system changes listed above (asks for your password)\t\n'
        printf 'I\tprint\tInstall, no root\twhat needs root is printed for you to run yourself\t\n'
        printf 'I\tcancel\tCancel\tnothing is changed\t\n'
    } > "$spec"
    if page confirm 8 "The plan" "Nothing has been installed yet. This is everything that will be done:"; then
        plan_choice=$(printf '%s' "$picked" | sed -n 1p)
        [ "$plan_choice" = cancel ] && { say "Nothing was changed."; exit 0; }
    fi
fi
ui=""                                          # the pages are over: what follows is said in lines, and stays on the screen
title "The plan"
if [ -n "$packages" ]; then say "  ${B}packages${N}      sudo pacman -S --needed $(oneline "$packages")"; else say "  ${B}packages${N}      ${D}nothing to add${N}"; fi
if [ -n "$apps" ]; then
    old_ifs=$IFS; IFS=$nl
    for line in $apps; do say "  ${B}download${N}      ${line##*"$tab"}"; done
    IFS=$old_ifs
    say "                ${D}into $cache${N}"
    say "  ${B}programs${N}      sudo pacman -U $(oneline "$files")"
    say "                ${Y}not verified by a signature: you trust what github.com/Voyd0Molnar serves over HTTPS${N}"
fi
say "  ${B}ZORIA${N}         the look: $preset"
say "  ${B}interface${N}     $iface_plan"
say "  ${B}parts${N}         $(parts_plan)"
say "  ${B}quickshell${N}    $qs_plan"
case ",$without," in *,icons,*) ;; *) say "  ${B}icon themes${N}   Suru++ Asprómauros, Cawnonical Mono-Glyph (Black) into ~/.local/share/icons ${D}(upstream authors & licences kept)${N}" ;; esac
[ -n "$fish_plan" ] && say "  ${B}fish${N}          $fish_plan"
say "  ${B}login screen${N}  a ZORIA entry for:$sessions ${D}(needs root: /usr/share/wayland-sessions)${N}"
[ -z "$sddm_plan" ] || say "  ${B}SDDM theme${N}    $sddm_plan"
[ -z "$wake_plan" ] || say "  ${B}pad wake${N}      $wake_plan"
[ -n "$plan_only" ] && { say ""; say "${D}--plan: nothing was changed.${N}"; exit 0; }

if [ -z "$plan_choice" ]; then
    ask "
${B}Go on?${N} [y/N]"
    case "$reply" in y|Y|yes|Yes) ;; *) [ -n "$yes" ] || { say "Nothing was changed."; exit 0; } ;; esac
fi

# ---- the root part: with sudo only on your word; a transaction that fails stops everything here
root_ok=""
if [ -n "$yes" ]; then say "${D}(no one to ask: nothing is run with sudo; the commands are printed)${N}"
elif [ -n "$plan_choice" ]; then [ "$plan_choice" = sudo ] && root_ok=1
else
    if [ -n "$sddm_plan" ]; then
        ask "Run the system steps including the SDDM theme with sudo? [y/N]"
    elif [ -n "$wake_plan" ]; then
        ask "Run what needs root with sudo (packages, the login-screen entries, the gamepad wake rule)? [y/N]"
    else
        ask "Run what needs root with sudo (packages, the login-screen entries)? [y/N]"
    fi
    case "$reply" in y|Y|yes|Yes) root_ok=1 ;; esac
fi

if [ -n "$packages" ]; then
    if [ -n "$root_ok" ]; then
        old_ifs=$IFS; IFS=$nl
        # shellcheck disable=SC2086
        set -- $packages                               # one word a package
        IFS=$old_ifs
        say "${D}sudo pacman -S --needed $*${N}"
        sudo pacman -S --needed "$@" </dev/tty || stop "pacman did not install the packages."
    else
        say ""; say "${B}Run this, then the installer again:${N}"; say "  sudo pacman -S --needed $(oneline "$packages")"
        # a compositor that was only just chosen is not here yet: the setup would have nothing to set up
        case "$nl$packages$nl" in *"${nl}hyprland$nl"*|*"${nl}wayfire$nl"*) [ -n "$there" ] || { say "${D}No compositor is installed yet, so the setup waits for that.${N}"; exit 0; } ;; esac
    fi
fi
if [ -n "$apps" ]; then
    mkdir -p "$cache" || stop "cannot write into $cache."
    old_ifs=$IFS; IFS=$nl
    for line in $apps; do
        IFS=$old_ifs
        fields "$line"; file=$f2; url=$f3
        say "${D}downloading $file${N}"
        curl -fL --retry 2 -o "$cache/$file.part" "$url" && mv -f "$cache/$file.part" "$cache/$file" || { rm -f "$cache/$file.part"; stop "could not download $url"; }
        IFS=$nl
    done
    # shellcheck disable=SC2086
    set -- $files
    IFS=$old_ifs
    if [ -n "$root_ok" ]; then
        say "${D}sudo pacman -U $*${N}"
        sudo pacman -U "$@" </dev/tty || stop "pacman did not install the downloaded programs."
    else say ""; say "${B}Run this when you like:${N}"; say "  sudo pacman -U $(oneline "$files")"; fi
fi

# Quickshell at the pin, before the setup (which this script hands over to): a failed build leaves the system's in use
if [ -n "$qs_pin" ]; then
    say ""; say "${D}building Quickshell at ZORIA's pin (a few minutes)${N}"
    sh "$here/scripts/build-quickshell.sh" --fetch || say "${Y}Quickshell was not built at the pin; the system's quickshell stays in use (scripts/build-quickshell.sh --check says why).${N}"
fi
# ---- the setup itself: the packages are this script's business, the login-screen entries the setup's (with root if allowed)
say ""
set -- --preset "$preset" --no-packages --interface "$interface"
[ -n "$root_ok" ] && set -- "$@" --system
[ -n "$without" ] && set -- "$@" --without "$without"
[ -n "$with" ] && set -- "$@" --with "$with"
setup "$@"
