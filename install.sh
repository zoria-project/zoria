#!/bin/sh
# ZAIAC installer for Hyprland and Wayfire (labwc is offered as experimental).
#
#   ./install.sh               ask what you want, show the plan, then do it (in a terminal: full-screen pages, the keys
#                              at the foot of each; --plain asks in plain lines instead)
#   ./install.sh --plan        ask, show the plan, and stop there (nothing is changed)
#   ./install.sh --yes         no questions: what is installed already, the default preset, no extras
#   ./install.sh --check       only report what is installed and what is missing
#   ./install.sh --uninstall   remove the ZAIAC parts again
#   ./install.sh --no-fish-profile   with any of the above that install: leave out the profile for interactive fish
#                              (and take away one that was installed); without it the profile goes in beside your
#                              config.fish, which is never touched: ls, ll and la through eza, and the usual shortcuts
#   ./install.sh --help        every option of the setup itself (--preset, --labwc, --sddm, --greeter, --system ...)
#
# It asks five things, each with what is on this computer already marked:
#   1. the compositors (at least one: Hyprland and Wayfire are supported, labwc is experimental)
#   2. the look to start on (the preset families; every one can be changed later in Settings)
#   3. optional software, by kind: terminals, file managers, browsers, media, virtual machines, containers, local AI
#   4. what ZAIAC's own features use and is missing here
#   5. the author's other programs, as they are on GitHub today (github.com/Re-V0: asked when you get there)
# Then it shows one plan: the packages, the downloads, the setup. Nothing is installed before you say yes to it. The
# commands that need root are run with sudo only if you say so; otherwise they are printed for you to run. When a
# package transaction fails the installer stops there: the setup is not run on half an installation.
#
# Inside, every list (what was picked, the packages, the files) is one entry a line, never words glued together, and a
# command is run from its separate words: a name can not run into its neighbour.
#
# The setup itself is part of ZAIAC's own program (tools/helper, C++): a checkout builds it first (c++ and nothing else).
set -u
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
helper="$here/bin/revish-helper"
nl='
'
tab=$(printf '\t')

# ---- how it looks
if [ -t 1 ] && [ -z "${NO_COLOR:-}" ]; then B=$(printf '\033[1m'); D=$(printf '\033[2m'); G=$(printf '\033[32m'); Y=$(printf '\033[33m'); R=$(printf '\033[31m'); N=$(printf '\033[0m')
else B=""; D=""; G=""; Y=""; R=""; N=""; fi
say() { printf '%s\n' "$*"; }
ui=""               # set further down: the questions as full-screen pages
title() { [ -n "$ui" ] && return 0; printf '\n%s%s%s\n' "$B" "$1" "$N"; [ -n "${2:-}" ] && printf '%s%s%s\n' "$D" "$2" "$N"; return 0; }

# ---- ZAIAC's own program, built here when it is missing or older than its source; what it compiles is shown
if [ ! -x "$helper" ] || [ -w "$here" ]; then
    command -v c++ >/dev/null 2>&1 || [ -x "$helper" ] || { echo "a C++ compiler is required to build ZAIAC (sudo pacman -S --needed gcc)" >&2; exit 1; }
    stale=""
    [ -x "$helper" ] || stale=1
    [ -n "$stale" ] || [ -n "$(find "$here/tools/helper" -newer "$helper" \( -name '*.cpp' -o -name '*.hpp' \) 2>/dev/null | sed -n 1p)" ] && stale=1
    if [ -n "$stale" ]; then
        say "${B}Building ZAIAC's own program${N} ${D}(tools/helper; the first time takes about a minute)${N}" >&2
        REVISH_BUILD_PROGRESS=1 sh "$here/scripts/build-helper.sh" --if-stale >&2 || { [ -x "$helper" ] || { say "${R}it did not build: see the compiler's words above${N}" >&2; exit 1; }; }
        say "${G}built${N}" >&2
    fi
fi

# ---- the old one-shot forms go straight to the setup, as before
plan_only=""; yes=""; preset=""; pass=""; want_next=""; plain=""
for a in "$@"; do
    if [ -n "$want_next" ]; then preset=$a; want_next=""; continue; fi
    case "$a" in
        --plan) plan_only=1 ;;
        --plain) plain=1 ;;
        --yes|-y) yes=1 ;;
        --check|--uninstall|--deps-json|--deps-tsv|--github-repos|--github-packages|-h|--help) exec "$helper" install "$@" ;;
        --preset=*) preset=${a#--preset=} ;;
        --preset) want_next=1 ;;
        *) pass="$pass$a$nl" ;;                              # one option a line: passed on as they came
    esac
done
# run the setup with what was passed on, each option its own word:  setup [MORE...]
setup() {
    set -- "$@"
    old_ifs=$IFS; IFS=$nl
    # shellcheck disable=SC2086
    set -- "$@" $pass
    IFS=$old_ifs
    exec "$helper" install "$@"
}
# No one to ask (a script, a pipe) and no questions wanted: the setup alone, exactly as before the questions existed
if [ ! -t 0 ] && [ -z "$yes" ] && [ -z "$plan_only" ] && [ -z "${REVISH_INSTALL_ANSWERS:-}" ]; then
    if [ -n "$preset" ]; then setup --preset "$preset"; else setup; fi
fi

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
    say "${Y}This installer proposes packages by their Arch names (pacman). On another system it only sets ZAIAC up:${N}"
    if [ -n "$preset" ]; then setup --preset "$preset"; else setup; fi
}

# ---- the pages (tools/helper/tui.cpp): in a terminal, with someone at it, each question is one full-screen page. Asked
# for plain lines (--plain), answered from a file, or with no terminal to draw on, the questions are plain lines as before.
[ -t 0 ] && [ -t 1 ] && [ -z "$yes" ] && [ -z "$answers" ] && [ -z "$plain" ] && [ "${TERM:-dumb}" != dumb ] && ui=1
steps="Compositors|Look|Software|Features|More|Plan"
spec=""
[ -n "$ui" ] && { spec=$(mktemp "${TMPDIR:-/tmp}/revish-install.XXXXXX") || ui=""; }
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
# entries ITEMS [PICKED] -> lines for "$spec" from "name<TAB>words" lines: what is here marked, what is in PICKED ticked
entries() {
    printf '%s\n' "$1" | while IFS=$tab read -r name words; do
        [ -n "$name" ] || continue
        flags=""; all=1
        for p in $name; do have "$p" || all=""; done
        [ -n "$all" ] && flags="installed"
        case "$name" in labwc) flags="$flags warn" ;; esac
        case "$nl${2:-}" in *"$nl$name$nl"*) flags="$flags on" ;; esac
        printf 'I\t%s\t%s\t%s\t%s\n' "$name" "$name" "$words" "$flags"
    done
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
        case "$reply" in a|A) picked=$opts; return 0 ;; esac
        for n in $reply; do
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
        mark=""; all=1
        for p in $name; do have "$p" || all=""; done
        [ -n "$all" ] && mark="${G}installed${N}"
        printf '  %s%2d%s  %-24s %s%s%s  %s\n' "$B" "$i" "$N" "$name" "$D" "$words" "$N" "$mark"
    done
}
first_column() { printf '%s\n' "$1" | cut -f1 | grep . ; }
# wrap TEXT: folded at the terminal's width with an indent, never cut
width=$( (stty size 2>/dev/null || echo "24 100") | cut -d' ' -f2); case "$width" in ''|*[!0-9]*) width=100 ;; esac
[ "$width" -gt 120 ] && width=120; [ "$width" -lt 50 ] && width=50
wrap() { printf '%s\n' "$1" | fold -s -w $((width - 9)) | sed 's/[[:space:]]*$//; s/^/        /'; }

say "${B}ZAIAC${N}  a desktop shell for Hyprland and Wayfire"
say "${D}Nothing is installed or changed until you have seen the plan and said yes.${N}"

wanted=""                                   # every package asked for: one a line
want() { for p in $1; do wanted="$wanted$p$nl"; done; }          # an entry's packages, each on its own line
want_all() { old=$IFS; IFS=$nl; for e in $1; do IFS=$old; want "$e"; IFS=$nl; done; IFS=$old; }

# ---------------------------------------------------------------------------------------------- 1. the compositors
title "1. Compositors" "Hyprland and Wayfire are supported; labwc is experimental. At least one; you pick one at login."
comps_all="hyprland${tab}tiling and floating, the most effects
wayfire${tab}floating, plugins, the 3D desktop
labwc${tab}EXPERIMENTAL: light stacking windows; parts of ZAIAC are missing there"
there=""; for c in hyprland wayfire labwc; do have "$c" && there="$there $c"; done
if [ -z "$ui" ]; then
    show "$comps_all"
    if [ -n "$there" ]; then say "${D}Here already:$there. Add more?${N}"; else say "${Y}None is installed yet: pick at least one.${N}"; fi
fi
compositors=""; comp_note=""
while :; do
    if [ -n "$ui" ]; then
        entries "$comps_all" > "$spec"
        page multi 1 "Compositors" "Hyprland and Wayfire are supported; labwc is experimental. You pick one at login.$([ -n "$there" ] && printf ' Here already:%s; add more if you like.' "$there" || printf ' None is installed yet: pick at least one.')$comp_note" \
            || { show "$comps_all"; choose "$(first_column "$comps_all")"; }
        comp_note=" ZAIAC needs one of them."
    else choose "$(first_column "$comps_all")"; fi
    compositors=$picked
    [ -n "$there$compositors" ] && break
    [ -n "$yes" ] && { compositors="wayfire$nl"; say "${D}(none here and no one to ask: wayfire)${N}"; break; }
    say "${R}ZAIAC needs one of them.${N}"
done
want_all "$compositors"
# labwc (experimental since 2026-12-09) newly chosen gets ZAIAC's configuration written; one that is here already
# keeps yours (--labwc asks for it)
want_labwc=""
case "$nl$compositors" in *"${nl}labwc$nl"*) case " $there " in *" labwc "*) ;; *) want_labwc=1 ;; esac ;; esac
sessions=""; for c in hyprland wayfire labwc; do case "$nl$compositors $there " in *"$nl$c$nl"*|*" $c "*) sessions="$sessions $c" ;; esac; done

# ---------------------------------------------------------------------------------------------- 2. the look
title "2. The look to start on" "A preset is a whole desktop: colours, shapes, the bar, the launcher. Settings → Presets changes it any time."
machine=$(cat /sys/class/dmi/id/product_family /sys/class/dmi/id/product_version 2>/dev/null | tr 'A-Z\n' 'a-z ')
[ -n "${REVISH_DMI:-}" ] && machine=$(printf '%s' "$REVISH_DMI" | tr 'A-Z' 'a-z')
presets=$("$helper" adapter presets table 2>/dev/null)
[ -n "$ui" ] && : > "$spec"
preset_names=""; i=0
old_ifs=$IFS; IFS=$nl
for row in $presets; do
    IFS=$old_ifs
    name=$(printf '%s' "$row" | cut -f1); family=$(printf '%s' "$row" | cut -f2); only=$(printf '%s' "$row" | cut -f4); about=$(printf '%s' "$row" | cut -f5)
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

# ---------------------------------------------------------------------------------------------- 3. optional software
title "3. Optional software" "None of it is needed. Pick what you want on this desktop; what is here already is marked."
asked=" hyprland wayfire labwc "               # packages a question above already covered: not asked twice below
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
group "Terminals" "alacritty${tab}the one ZAIAC's keys open by default
foot${tab}small and fast
kitty${tab}tabs, images, ligatures"
group "File managers" "nemo${tab}the one ZAIAC's right-click actions are made for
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
group "Login screen" "sddm${tab}the graphical login ZAIAC has a theme for
greetd${tab}the small one ZAIAC's own greeter uses"
if [ -n "$ui" ]; then
    page multi 3 "Optional software" "None of it is needed. Pick what you want on this desktop; what is here already is marked." && want_all "$picked"
fi

# ---------------------------------------------------------------------------------------------- 4. what ZAIAC's features use
title "4. What ZAIAC's own features use" "Missing on this computer. Each feature works without its program, it just is not there."
deps=$("$helper" install --deps-tsv 2>/dev/null)
features=""                                    # "packages<TAB>what for" lines: an entry may be two packages, it is still one entry
old_ifs=$IFS; IFS=$nl
for row in $deps; do
    IFS=$old_ifs
    grp=$(printf '%s' "$row" | cut -f1); pkg=$(printf '%s' "$row" | cut -f3); why=$(printf '%s' "$row" | cut -f4); ok=$(printf '%s' "$row" | cut -f5)
    IFS=$nl
    [ "$grp" = recommended ] || [ "$grp" = optional ] || continue
    case "$pkg" in "("*|"") continue ;; esac                 # built as your user by a script of ZAIAC's: not a package
    IFS=$old_ifs
    skip=""; all=1
    for p in $pkg; do
        case "$asked" in *" $p "*) skip=1 ;; esac            # asked about above
        have "$p" || all=""
    done
    if [ -n "${REVISH_INSTALL_INSTALLED+x}" ]; then [ -n "$all" ] && skip=1; else [ "$ok" = 1 ] && skip=1; fi
    case "$nl$features" in *"$nl$pkg$tab"*) skip=1 ;; esac     # listed once
    [ -n "$skip" ] || features="$features$pkg$tab$why$([ "$grp" = recommended ] && printf '  (recommended)')$nl"
    IFS=$nl
done
IFS=$old_ifs
if [ -z "$features" ]; then say "  ${G}nothing is missing${N}"
else
    if [ -n "$ui" ] && entries "$features" > "$spec" && page multi 4 "What ZAIAC's own features use" "Missing on this computer. Each feature works without its program, it just is not there."; then :
    else show "$features"; choose "$(first_column "$features")"; fi
    want_all "$picked"
fi

# ---------------------------------------------------------------------------------------------- 5. the author's other programs
title "5. More from the same author" "github.com/Re-V0, as it is today. Arch packages from each program's latest release."
apps=""                                        # "repo<TAB>file<TAB>url" lines, the ones picked
github=${REVISH_INSTALL_GITHUB:-}                  # tests: a folder with repos.json and <name>.json instead of the network
fetch() {           # fetch WHAT -> stdout (the GitHub API's answer)
    if [ -n "$github" ]; then cat "$github/$1.json" 2>/dev/null; return; fi
    case "$1" in
        repos) curl -fsSL --max-time 20 "https://api.github.com/users/Re-V0/repos?per_page=100" 2>/dev/null ;;
        *) curl -fsSL --max-time 20 "https://api.github.com/repos/Re-V0/$1/releases/latest" 2>/dev/null ;;
    esac
}
if [ -n "$yes" ]; then reply=n; say "${D}(no questions: GitHub is not asked)${N}"
elif [ -n "$ui" ] && printf 'I\tlook\tLook at GitHub now\tAsk github.com/Re-V0 which programs have an Arch package in their latest release\t\nI\tskip\tSkip\tNothing is asked of the network\t\n' > "$spec" \
        && page confirm 5 "More from the same author" "github.com/Re-V0, as it is today: the author's other programs, as Arch packages from each one's latest release."; then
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
            repo=$(printf '%s' "$row" | cut -f1); about=$(printf '%s' "$row" | cut -f2)
            pk=$(fetch "$repo" | "$helper" install --github-packages 2>/dev/null | sed -n 1p)
            IFS=$nl
            [ -n "$pk" ] || continue                              # no Arch package in its latest release
            tag=$(printf '%s' "$pk" | cut -f1); file=$(printf '%s' "$pk" | cut -f2); url=$(printf '%s' "$pk" | cut -f3)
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
            if [ -n "$ui" ] && page multi 5 "More from the same author" "Arch packages from each program's latest release on github.com/Re-V0. Not verified by a signature: you trust what GitHub serves over HTTPS."; then
                apps=$(printf '%s' "$picked" | tr '|' "$tab")        # the page's ids carry repo|file|url
            else choose "$offered"; apps=$picked; fi
        fi
    fi ;;
esac

# ---------------------------------------------------------------------------------------------- the plan
# every package asked for, once, without what is here already: one a line
packages=$(printf '%s' "$wanted" | awk 'NF && !seen[$0]++' | while IFS= read -r p; do have "$p" || printf '%s\n' "$p"; done)
cache="${XDG_CACHE_HOME:-$HOME/.cache}/revish/install"
files=""                                       # where each picked program's package will be: one a line
old_ifs=$IFS; IFS=$nl
for line in $apps; do files="$files$cache/$(printf '%s' "$line" | cut -f2)$nl"; done
IFS=$old_ifs
oneline() { printf '%s' "$1" | tr '\n' ' ' | sed 's/ $//'; }
# the profile for interactive fish: said in the plan where fish is (or is about to be) on this computer
fish_plan=""
if command -v fish >/dev/null 2>&1 || printf '%s\n' "$packages" | grep -qx fish; then
    case "$nl$pass" in
        *"$nl--no-fish-profile$nl"*) fish_plan="left out, and taken away if it was installed (--no-fish-profile)" ;;
        *) fish_plan="a profile for interactive shells beside your config.fish, which is not touched: ls, ll and la through eza, the usual shortcuts (leave out: --no-fish-profile)" ;;
    esac
fi

# In pages, the plan is the last page and its buttons are the two questions below (go on? with sudo?) in one.
plan_choice=""
if [ -n "$ui" ] && [ -z "$plan_only" ]; then
    {
        if [ -n "$packages" ]; then printf 'T\tpackages      sudo pacman -S --needed %s\n' "$(oneline "$packages")"; else printf 'T\tpackages      nothing to add\n'; fi
        if [ -n "$apps" ]; then
            old_ifs=$IFS; IFS=$nl
            for line in $apps; do printf 'T\tdownload      %s\n' "$(printf '%s' "$line" | cut -f3)"; done
            IFS=$old_ifs
            printf 'T\tprograms      sudo pacman -U (the downloads, from %s)\n' "$cache"
            printf 'T\t              not verified by a signature: you trust what github.com/Re-V0 serves over HTTPS\n'
        fi
        printf 'T\tZAIAC         the look: %s%s\n' "$preset" "$([ -n "$want_labwc" ] && printf ' · labwc (experimental) gets its configuration (yours is backed up first)')"
        printf 'T\ticon themes   two icon sets into ~/.local/share/icons (upstream authors and licences kept)\n'
        [ -n "$fish_plan" ] && printf 'T\tfish          %s\n' "$fish_plan"
        printf 'T\tlogin screen  a ZAIAC entry for:%s (needs root: /usr/share/wayland-sessions)\n' "$sessions"
        printf 'I\tsudo\tInstall, with sudo\tpackages and the login-screen entries are run with sudo (it asks for your password)\t\n'
        printf 'I\tprint\tInstall, no root\twhat needs root is printed for you to run yourself\t\n'
        printf 'I\tcancel\tCancel\tnothing is changed\t\n'
    } > "$spec"
    if page confirm 6 "The plan" "Nothing has been installed yet. This is everything that will be done:"; then
        plan_choice=$(printf '%s' "$picked" | sed -n 1p)
        [ "$plan_choice" = cancel ] && { say "Nothing was changed."; exit 0; }
    fi
fi
ui=""                                          # the pages are over: what follows is said in lines, and stays on the screen
title "The plan"
if [ -n "$packages" ]; then say "  ${B}packages${N}      sudo pacman -S --needed $(oneline "$packages")"; else say "  ${B}packages${N}      ${D}nothing to add${N}"; fi
if [ -n "$apps" ]; then
    old_ifs=$IFS; IFS=$nl
    for line in $apps; do say "  ${B}download${N}      $(printf '%s' "$line" | cut -f3)"; done
    IFS=$old_ifs
    say "                ${D}into $cache${N}"
    say "  ${B}programs${N}      sudo pacman -U $(oneline "$files")"
    say "                ${Y}not verified by a signature: you trust what github.com/Re-V0 serves over HTTPS${N}"
fi
say "  ${B}ZAIAC${N}         the look: $preset$([ -n "$want_labwc" ] && printf ' · labwc (experimental) gets its configuration (yours is backed up first)')"
say "  ${B}icon themes${N}   Suru++ Asprómauros, Cawnonical Mono-Glyph (Black) into ~/.local/share/icons ${D}(upstream authors & licences kept)${N}"
[ -n "$fish_plan" ] && say "  ${B}fish${N}          $fish_plan"
say "  ${B}login screen${N}  a ZAIAC entry for:$sessions ${D}(needs root: /usr/share/wayland-sessions)${N}"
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
    ask "Run what needs root with sudo (packages, the login-screen entries)? [y/N]"
    case "$reply" in y|Y|yes|Yes) root_ok=1 ;; esac
fi
stop() { say ""; say "${R}$1${N}"; say "Nothing more was done: fix that and run the installer again (what was installed stays)."; exit 1; }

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
        case "$nl$packages$nl" in *"${nl}hyprland$nl"*|*"${nl}wayfire$nl"*|*"${nl}labwc$nl"*) [ -n "$there" ] || { say "${D}No compositor is installed yet, so the setup waits for that.${N}"; exit 0; } ;; esac
    fi
fi
if [ -n "$apps" ]; then
    mkdir -p "$cache" || stop "cannot write into $cache."
    old_ifs=$IFS; IFS=$nl
    for line in $apps; do
        IFS=$old_ifs
        file=$(printf '%s' "$line" | cut -f2); url=$(printf '%s' "$line" | cut -f3)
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

# ---- the setup itself: the packages are this script's business, the login-screen entries the setup's (with root if allowed)
say ""
set -- --preset "$preset" --no-packages
[ -n "$want_labwc" ] && set -- "$@" --labwc
[ -n "$root_ok" ] && set -- "$@" --system
setup "$@"
