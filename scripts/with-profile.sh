#!/bin/sh
# Start a program the way the shell would start it: inside the session's private profile (revish-helper profile path), so a
# terminal opened with a key shows the preset's colours and prompt, not the files of the global ~/.config that KDE reads.
# Used by the key bindings ReviSH writes for Hyprland and Wayfire; under KDE the profile is the global directory itself.
#   with-profile.sh COMMAND [ARGS...]
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
profile=$("$here/../bin/revish-helper" profile path 2>/dev/null)
if [ -n "$profile" ] && [ -d "$profile" ]; then
    export REVISH_BASE_CONFIG_HOME="${REVISH_BASE_CONFIG_HOME:-${XDG_CONFIG_HOME:-$HOME/.config}}"
    export XDG_CONFIG_HOME="$profile"
    [ -r "$profile/zsh/.zshrc" ] && export ZDOTDIR="$profile/zsh"
    [ -r "$profile/revish/bash-prompt.bash" ] && export PROMPT_COMMAND=". \"$profile/revish/bash-prompt.bash\""
fi
[ -z "${SSH_AUTH_SOCK:-}" ] && [ -S "${XDG_RUNTIME_DIR:-/nonexistent}/gcr/ssh" ] && export SSH_AUTH_SOCK="$XDG_RUNTIME_DIR/gcr/ssh"
exec sh -c "$*"
