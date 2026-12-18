#!/bin/sh
# Start a program the way the shell would start it: inside the session's private profile (zoria-helper profile path), so a
# terminal opened with a key shows the preset's colours and prompt, not the files of the global ~/.config that KDE reads.
# Used by the key bindings ZORIA writes for Hyprland and Wayfire; under KDE the profile is the global directory itself.
#   with-profile.sh COMMAND [ARGS...]
# a session started under the shell's earlier names carries REVISH_* or ZAIAC_* (ROADMAP 75); never read in a test,
# and a folder only inside $HOME
[ -n "${ZORIA_BASE_CONFIG_HOME:-}${ZORIA_TEST:-}" ] || for _w in "${REVISH_BASE_CONFIG_HOME:-}" "${ZAIAC_BASE_CONFIG_HOME:-}"; do case "$_w" in "${HOME:-/-}"|"${HOME:-/-}"/*) ZORIA_BASE_CONFIG_HOME=$_w; break ;; esac; done
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
profile=$("$here/../bin/zoria-helper" profile path 2>/dev/null)
if [ -n "$profile" ] && [ -d "$profile" ]; then
    export ZORIA_BASE_CONFIG_HOME="${ZORIA_BASE_CONFIG_HOME:-${XDG_CONFIG_HOME:-$HOME/.config}}"
    export XDG_CONFIG_HOME="$profile"
    [ -r "$profile/zsh/.zshrc" ] && export ZDOTDIR="$profile/zsh"
    [ -r "$profile/zoria/bash-prompt.bash" ] && export PROMPT_COMMAND=". \"$profile/zoria/bash-prompt.bash\""
fi
[ -z "${SSH_AUTH_SOCK:-}" ] && [ -S "${XDG_RUNTIME_DIR:-/nonexistent}/gcr/ssh" ] && export SSH_AUTH_SOCK="$XDG_RUNTIME_DIR/gcr/ssh"
exec sh -c "$*"
