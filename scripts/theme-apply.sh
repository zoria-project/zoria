#!/bin/sh
# theme-apply.sh — push the shell's palette out to the rest of the desktop.
# Everything written here is user-level, in ~/.config and ~/.local/share. No root, ever.
#
#   theme-apply.sh --kde --alacritty --fish --name "ZORIA NORD" \
#                  --bg '#1a1b26' --fg '#c0caf5' ... (every Theme key)
#
#   --kde        a KDE colour scheme (Plasma apps follow immediately)
#   --alacritty  ~/.config/alacritty/zoria.toml + one import line in alacritty.toml
#   --fish       ~/.config/fish/conf.d/zoria-colors.fish (new shells pick it up)
set -u

# a session started under the shell's earlier names carries REVISH_* or ZAIAC_* (ROADMAP 75); never read in a test,
# and a folder only inside $HOME
[ -n "${ZORIA_BASE_CONFIG_HOME:-}${ZORIA_TEST:-}" ] || for _w in "${REVISH_BASE_CONFIG_HOME:-}" "${ZAIAC_BASE_CONFIG_HOME:-}"; do case "$_w" in "${HOME:-/-}"|"${HOME:-/-}"/*) ZORIA_BASE_CONFIG_HOME=$_w; break ;; esac; done
NAME="ZORIA"
tbg=""; tfg=""; taccent=""; tcritical=""; tamber=""
KEEP_QT=0; DO_KDE=0; DO_ALA=0; DO_FISH=0
bg=""; bgAlt=""; bgRaised=""; fg=""; fgDim=""; fgFaint=""
line=""; lineDim=""; accent=""; onAccent=""; critical=""; amber=""

while [ $# -gt 0 ]; do
    case "$1" in
    --keep-qt) KEEP_QT=1 ;;  # the native adapter wrote an independent preset
    --kde) DO_KDE=1 ;;
    --alacritty) DO_ALA=1 ;;
    --fish) DO_FISH=1 ;;
    --fastfetch) ;;                      # accepted and ignored: fastfetch is no longer themed
    --name) NAME=$2; shift ;;
    --font) FONT=$2; shift ;;                  # the preset's font, for KDE's applications (kdeglobals)
    --terminal-bg) tbg=$2; shift ;;
    --terminal-fg) tfg=$2; shift ;;
    --terminal-accent) taccent=$2; shift ;;
    --terminal-critical) tcritical=$2; shift ;;
    --terminal-amber) tamber=$2; shift ;;
    --bg) bg=$2; shift ;;
    --bgAlt) bgAlt=$2; shift ;;
    --bgRaised) bgRaised=$2; shift ;;
    --fg) fg=$2; shift ;;
    --fgDim) fgDim=$2; shift ;;
    --fgFaint) fgFaint=$2; shift ;;
    --line) line=$2; shift ;;
    --lineDim) lineDim=$2; shift ;;
    --accent) accent=$2; shift ;;
    --onAccent) onAccent=$2; shift ;;
    --critical) critical=$2; shift ;;
    --amber) amber=$2; shift ;;
    *) ;;
    esac
    shift
done
[ -n "$bg" ] || { echo "nothing to apply" >&2; exit 1; }
[ -n "$fg" ] && [ -n "$accent" ] || { echo "a background alone is no palette: --fg and --accent too" >&2; exit 1; }

hex() { printf '%s' "${1#\#}" | cut -c1-6; }          # #aarrggbb or #rrggbb -> rrggbb
six() {                                                # always six digits, dropping alpha
    h=$(printf '%s' "${1#\#}")
    case ${#h} in
        8) printf '%s' "$(printf '%s' "$h" | cut -c3-8)" ;;
        *) printf '%s' "$(printf '%s' "$h" | cut -c1-6)" ;;
    esac
}
rgb() {                                                # "#rrggbb" -> "r,g,b"
    h=$(six "$1")
    printf '%d,%d,%d' "0x${h%????}" "0x$(printf '%s' "$h" | cut -c3-4)" "0x$(printf '%s' "$h" | cut -c5-6)"
}
hash6() { printf '#%s' "$(six "$1")"; }

helper="$(dirname "$0")/../bin/zoria-helper"
CFG=$("$helper" profile path) || exit 1
# Only a KDE session gets a Plasma colour scheme: labwc, Hyprland and Wayfire write into their private profile and never
# call plasma-apply-colorscheme (that would repaint KDE from another desktop).
if [ "$("$helper" profile backend)" != kwin ] || [ "$CFG" != "${XDG_CONFIG_HOME:-$HOME/.config}" ]; then
    DO_KDE=0
    mkdir -p "$CFG/alacritty" "$CFG/fish"
fi
DATA="${XDG_DATA_HOME:-$HOME/.local/share}"

# ------------------------------------------------------------------ KDE colour scheme
if [ "$DO_KDE" = 1 ]; then
    dir="$DATA/color-schemes"
    mkdir -p "$dir"
    # Re-applying a rewritten file under the same id is a no-op in Plasma: it sees that
    # ZORIA is already active and does not notify running applications. Give every distinct
    # palette a stable id so a real colour change always changes General/ColorScheme too.
    slug=$(printf '%s' "$NAME" | tr '[:lower:]' '[:upper:]' | tr -cs 'A-Z0-9' '-' | sed 's/^-//;s/-$//' | cut -c1-32)
    [ -n "$slug" ] || slug=PALETTE
    sum=$(printf '%s' "$bg|$bgAlt|$bgRaised|$fg|$fgDim|$fgFaint|$line|$lineDim|$accent|$onAccent|$critical|$amber" | cksum | awk '{print $1}')
    SCHEME_ID="ZORIA-$slug-$sum"
    f="$dir/$SCHEME_ID.colors"
    cat >"$f" <<EOF
[General]
ColorScheme=$SCHEME_ID
Name=$NAME
shadeSortColumn=true

[Colors:Window]
BackgroundNormal=$(rgb "$bg")
BackgroundAlternate=$(rgb "$bgAlt")
ForegroundNormal=$(rgb "$fg")
ForegroundInactive=$(rgb "$fgDim")
ForegroundActive=$(rgb "$accent")
ForegroundLink=$(rgb "$accent")
ForegroundVisited=$(rgb "$fgDim")
ForegroundNegative=$(rgb "$critical")
ForegroundNeutral=$(rgb "$amber")
ForegroundPositive=$(rgb "$accent")
DecorationFocus=$(rgb "$accent")
DecorationHover=$(rgb "$line")

[Colors:View]
BackgroundNormal=$(rgb "$bgAlt")
BackgroundAlternate=$(rgb "$bgRaised")
ForegroundNormal=$(rgb "$fg")
ForegroundInactive=$(rgb "$fgDim")
ForegroundActive=$(rgb "$accent")
ForegroundLink=$(rgb "$accent")
ForegroundVisited=$(rgb "$fgDim")
ForegroundNegative=$(rgb "$critical")
ForegroundNeutral=$(rgb "$amber")
ForegroundPositive=$(rgb "$accent")
DecorationFocus=$(rgb "$accent")
DecorationHover=$(rgb "$line")

[Colors:Button]
BackgroundNormal=$(rgb "$bgRaised")
BackgroundAlternate=$(rgb "$bgAlt")
ForegroundNormal=$(rgb "$fg")
ForegroundInactive=$(rgb "$fgDim")
ForegroundActive=$(rgb "$accent")
ForegroundNegative=$(rgb "$critical")
ForegroundNeutral=$(rgb "$amber")
ForegroundPositive=$(rgb "$accent")
DecorationFocus=$(rgb "$accent")
DecorationHover=$(rgb "$line")

[Colors:Selection]
BackgroundNormal=$(rgb "$accent")
BackgroundAlternate=$(rgb "$accent")
ForegroundNormal=$(rgb "$onAccent")
ForegroundInactive=$(rgb "$onAccent")
ForegroundActive=$(rgb "$onAccent")
ForegroundLink=$(rgb "$onAccent")
ForegroundNegative=$(rgb "$critical")
ForegroundNeutral=$(rgb "$amber")
ForegroundPositive=$(rgb "$onAccent")
DecorationFocus=$(rgb "$accent")
DecorationHover=$(rgb "$line")

[Colors:Tooltip]
BackgroundNormal=$(rgb "$bgAlt")
BackgroundAlternate=$(rgb "$bgRaised")
ForegroundNormal=$(rgb "$fg")
ForegroundInactive=$(rgb "$fgDim")

[Colors:Complementary]
BackgroundNormal=$(rgb "$bg")
BackgroundAlternate=$(rgb "$bgAlt")
ForegroundNormal=$(rgb "$fg")
ForegroundInactive=$(rgb "$fgDim")
ForegroundActive=$(rgb "$accent")

[WM]
activeBackground=$(rgb "$bgAlt")
activeForeground=$(rgb "$fg")
inactiveBackground=$(rgb "$bg")
inactiveForeground=$(rgb "$fgDim")
frame=$(rgb "$line")
inactiveFrame=$(rgb "$lineDim")
EOF
    if command -v plasma-apply-colorscheme >/dev/null 2>&1; then
        if plasma-apply-colorscheme "$SCHEME_ID" >/dev/null 2>&1; then
            echo "kde: applied $SCHEME_ID"
        else
            echo "kde: scheme written to $f, but Plasma could not apply it" >&2
        fi
    else
        echo "kde: scheme written to $f (apply it in System Settings)"
    fi
    # Explicitly notify already-running KDE/Qt applications. Depending on the
    # Plasma version, selecting a generated scheme may update kdeglobals but
    # omit the legacy KGlobalSettings signal that long-lived apps listen for.
    if command -v dbus-send >/dev/null 2>&1; then
        dbus-send --session --type=signal /KGlobalSettings \
            org.kde.KGlobalSettings.notifyChange int32:0 int32:0 >/dev/null 2>&1 || true
        dbus-send --session --type=signal /KGlobalSettings \
            org.kde.KGlobalSettings.notifyChange int32:12 int32:0 >/dev/null 2>&1 || true
    fi
    if command -v qdbus6 >/dev/null 2>&1; then
        qdbus6 org.kde.KWin /KWin reconfigure >/dev/null 2>&1 || true
    elif command -v qdbus >/dev/null 2>&1; then
        qdbus org.kde.KWin /KWin reconfigure >/dev/null 2>&1 || true
    fi
elif [ "$KEEP_QT" = 0 ] && [ "$CFG" != "${ZORIA_BASE_CONFIG_HOME:-${XDG_CONFIG_HOME:-$HOME/.config}}" ] && [ -d "$CFG" ]; then
    # Native isolated profile (Hyprland, Wayfire, labwc): the private profile's kdeglobals, never ~/.config/kdeglobals.
    # KDE's applications (Gwenview, Dolphin, Kate, Ark…) do not take their palette from it outside Plasma: there they
    # pick a colour scheme BY NAME (UiSettings/ColorScheme, else light Breeze) from the color-schemes folder, and paint
    # every toolbar and status bar with it. So the same colours are also one scheme file, ZORIA-Live.colors, and the
    # profile names it; that file is the only thing written outside the profile (KDE merely lists one more scheme).
    pbgAlt=${bgAlt:-$bg}; pbgRaised=${bgRaised:-$pbgAlt}; pfgDim=${fgDim:-$fg}
    pline=${line:-$accent}; ponAccent=${onAccent:-$bg}
    pfile="$CFG/kdeglobals"
    # Keep the native adapter’s scaled typography across live palette updates.
    fonts=$(awk '/^\[General\]/{p=1;next} /^\[/{p=0} p && /^(font|fixed|menuFont|toolBarFont|smallestReadableFont)[[:space:]]*=/{print}' "$pfile" 2>/dev/null)
    if [ -n "${FONT:-}" ] && { [ -z "$fonts" ] || [ "$("$helper" profile backend)" = labwc ]; }; then
        f=$(printf %s "$FONT" | cut -d, -f1)
        fonts="font=$f,10,-1,5,400,0,0,0,0,0,0,0,0,0,0,1
menuFont=$f,10,-1,5,400,0,0,0,0,0,0,0,0,0,0,1
toolBarFont=$f,10,-1,5,400,0,0,0,0,0,0,0,0,0,0,1
smallestReadableFont=$f,8,-1,5,400,0,0,0,0,0,0,0,0,0,0,1"
    fi
    # Preserve KDE preferences once, even after earlier versions appended duplicate sections.
    kde_extra=""
    if [ -f "$pfile" ]; then
        kde_extra=$(awk -F= '/^\[/{p=($0=="[KDE]");next} p && NF>1 {
            k=$1; gsub(/[[:space:]]/,"",k); if (k!="widgetStyle") prefs[k]=$0
        } END {for (k in prefs) print prefs[k]}' "$pfile")
    fi
    # Live colours can come from arbitrary wallpapers. Adjust text only, leaving
    # the fill, focus ring and hover accent intact.
    awk -F= '
        function linear(v) { v/=255; return v<=0.04045 ? v/12.92 : ((v+0.055)/1.055)^2.4 }
        function lum(rgb, ch) {
            split(rgb,ch,",")
            return 0.2126*linear(ch[1])+0.7152*linear(ch[2])+0.0722*linear(ch[3])
        }
        function readable(rgb,bg, c,target,i,j,nextRGB,l) {
            split(rgb,c,",")
            target = bg>0.179 ? 0 : 255
            for (i=0; i<=10; ++i) {
                nextRGB=""
                for (j=1; j<=3; ++j)
                    nextRGB=nextRGB (j>1 ? "," : "") int(c[j]+(target-c[j])*i/10+0.5)
                l=lum(nextRGB)
                if (l+0.05 >= 4.5*(bg+0.05) || bg+0.05 >= 4.5*(l+0.05)) return nextRGB
            }
            return nextRGB
        }
        /^BackgroundNormal=/ { bg=lum($2) }
        /^Foreground/ { print $1 "=" readable($2,bg); next }
        { print }
    ' >"$pfile.zoria.tmp" <<EOF
[General]
ColorScheme=ZORIA-Live
Name=ZORIA-Live
$fonts

[KDE]
widgetStyle=Fusion
$kde_extra

[Colors:Window]
BackgroundNormal=$(rgb "$bg")
BackgroundAlternate=$(rgb "$pbgAlt")
ForegroundNormal=$(rgb "$fg")
ForegroundInactive=$(rgb "$pfgDim")
ForegroundActive=$(rgb "$accent")
ForegroundLink=$(rgb "$accent")
DecorationFocus=$(rgb "$accent")
DecorationHover=$(rgb "$pline")

[Colors:View]
BackgroundNormal=$(rgb "$pbgAlt")
BackgroundAlternate=$(rgb "$pbgRaised")
ForegroundNormal=$(rgb "$fg")
ForegroundInactive=$(rgb "$pfgDim")
ForegroundActive=$(rgb "$accent")
ForegroundLink=$(rgb "$accent")
DecorationFocus=$(rgb "$accent")
DecorationHover=$(rgb "$pline")

[Colors:Button]
BackgroundNormal=$(rgb "$pbgRaised")
BackgroundAlternate=$(rgb "$pbgAlt")
ForegroundNormal=$(rgb "$fg")
ForegroundInactive=$(rgb "$pfgDim")
ForegroundActive=$(rgb "$accent")
DecorationFocus=$(rgb "$accent")
DecorationHover=$(rgb "$pline")

[Colors:Header]
BackgroundNormal=$(rgb "$bg")
BackgroundAlternate=$(rgb "$pbgAlt")
ForegroundNormal=$(rgb "$fg")
ForegroundInactive=$(rgb "$pfgDim")
ForegroundActive=$(rgb "$accent")
DecorationFocus=$(rgb "$accent")
DecorationHover=$(rgb "$pline")

[Colors:Selection]
BackgroundNormal=$(rgb "$accent")
BackgroundAlternate=$(rgb "$accent")
ForegroundNormal=$(rgb "$ponAccent")
ForegroundInactive=$(rgb "$ponAccent")
ForegroundActive=$(rgb "$ponAccent")
DecorationFocus=$(rgb "$accent")
DecorationHover=$(rgb "$pline")

[Colors:Tooltip]
BackgroundNormal=$(rgb "$pbgAlt")
BackgroundAlternate=$(rgb "$pbgRaised")
ForegroundNormal=$(rgb "$fg")
ForegroundInactive=$(rgb "$pfgDim")

[Colors:Complementary]
BackgroundNormal=$(rgb "$pbgAlt")
BackgroundAlternate=$(rgb "$bg")
ForegroundNormal=$(rgb "$fg")
ForegroundInactive=$(rgb "$pfgDim")
EOF
    # a test session without a data folder of its own never writes into yours
    if [ -z "${ZORIA_TEST:-}" ] || [ -n "${XDG_DATA_HOME:-}" ]; then
        mkdir -p "$DATA/color-schemes" && cp "$pfile.zoria.tmp" "$DATA/color-schemes/.ZORIA-Live.colors.tmp" &&
            mv -f "$DATA/color-schemes/.ZORIA-Live.colors.tmp" "$DATA/color-schemes/ZORIA-Live.colors"
    fi
    # under KDE's own platform theme (scripts/qt-theme.sh) no scheme is named: a named one is "the application's own
    # choice", and an application with a choice of its own ignores every later change
    if [ "${QT_QPA_PLATFORMTHEME:-}" = kde ]; then printf '\n' >>"$pfile.zoria.tmp"
    else printf '\n[UiSettings]\nColorScheme=ZORIA-Live\n\n' >>"$pfile.zoria.tmp"; fi
    if [ -f "$pfile" ]; then
        # what is not colours stays: the icon theme, the widget style, the fonts (the look adapter writes them)
        awk '/^\[(Icons|WM)\]/{p=1;print;next} /^\[/{p=0} p{print}' "$pfile" >>"$pfile.zoria.tmp"
    fi
    mv -f "$pfile.zoria.tmp" "$pfile"
    # the running KDE applications take the colours again (a test says so itself: its bus is its own)
    if { [ -z "${ZORIA_TEST:-}" ] || [ -n "${ZORIA_KDE_SIGNAL:-}" ]; } && command -v dbus-send >/dev/null 2>&1; then
        dbus-send --session --type=signal /KGlobalSettings org.kde.KGlobalSettings.notifyChange int32:0 int32:0 >/dev/null 2>&1 || true
    fi
fi

# Console colours are independent of KDE surfaces. Legacy callers retain their inputs.
bg=${tbg:-$bg}; fg=${tfg:-$fg}; accent=${taccent:-$accent}
critical=${tcritical:-$critical}; amber=${tamber:-$amber}
if [ -n "$tbg" ]; then lineDim=$fg; fgDim=$fg; fi

# ------------------------------------------------------------------ alacritty
if [ "$DO_ALA" = 1 ] && [ -d "$CFG/alacritty" ]; then
    f="$CFG/alacritty/zoria.toml"
    "$helper" terminal palette toml "$bg" "$fg" "$accent" "$critical" "$amber" >"$f.tmp" || exit 1
    mv "$f.tmp" "$f"
    main="$CFG/alacritty/alacritty.toml"
    "$helper" terminal alacritty-import "$main" "$f" || exit 1
    echo "alacritty: colours written"
fi

# ------------------------------------------------------------------ foot, kitty (same flag: "terminal colours")
for term in foot:ini:foot.ini kitty:conf:kitty.conf; do
    name=${term%%:*}; rest=${term#*:}; ext=${rest%%:*}; main=${rest#*:}
    if [ "$DO_ALA" = 1 ] && [ -d "$CFG/$name" ]; then
        f="$CFG/$name/zoria.$ext"
        "$helper" terminal palette "$name" "$bg" "$fg" "$accent" "$critical" "$amber" >"$f.tmp" || exit 1
        mv "$f.tmp" "$f"
        "$helper" terminal include "$name" "$CFG/$name/$main" "$f" || exit 1
        echo "$name: colours written"
    fi
done

# ------------------------------------------------------------------ fish
if [ "$DO_FISH" = 1 ] && [ -d "$CFG/fish" ]; then
    mkdir -p "$CFG/fish/conf.d"
    f="$CFG/fish/conf.d/zoria-colors.fish"
    "$helper" terminal palette fish "$bg" "$fg" "$accent" "$critical" "$amber" >"$f.tmp" || exit 1
    mv "$f.tmp" "$f"
    cat >"$CFG/fish/conf.d/zoria-refresh.fish" <<'EOF'
# Reload generated colours at each prompt after a theme switch.
set -g __zoria_colors_path (path dirname (status filename))/zoria-colors.fish
function __zoria_refresh_colors --on-event fish_prompt
    test -f "$__zoria_colors_path"; and source "$__zoria_colors_path"
end
EOF
    echo "fish: colours written"
fi

