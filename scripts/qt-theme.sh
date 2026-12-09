#!/bin/sh
# qt-theme.sh — which Qt platform theme a ReviSH session runs its applications with: "kde" when KDE's own platform
# theme is installed, else "qt6ct". KDE's applications (Gwenview, Dolphin, Kate, Ark…) only follow a change of colours
# while they run under KDE's theme: it reads the session profile's kdeglobals (the preset's colours, font and icons,
# written there by the look adapter) and takes them again when the shell says they changed. Under qt6ct they are right
# when they start and stale after the next preset. REVISH_QT_THEME=qt6ct (or any other) overrides the choice.
if [ -n "${REVISH_QT_THEME:-}" ]; then printf '%s\n' "$REVISH_QT_THEME"; exit 0; fi
for d in /usr/lib/qt6/plugins /usr/lib64/qt6/plugins /usr/lib/x86_64-linux-gnu/qt6/plugins ${QT_PLUGIN_PATH:-}; do
    [ -e "$d/platformthemes/KDEPlasmaPlatformTheme6.so" ] && { echo kde; exit 0; }
done
echo qt6ct
