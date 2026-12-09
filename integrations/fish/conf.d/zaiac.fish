# conf.d/zaiac.fish — Exposes $ZAIAC_FS and the `zaiac` / `plumb` commands in fish sessions.

if not set -q ZAIAC_FS
    if test -d /zaiac -a -e /zaiac/README
        set -gx ZAIAC_FS /zaiac
    else if set -q XDG_RUNTIME_DIR
        set -gx ZAIAC_FS "$XDG_RUNTIME_DIR/zaiac"
    end
end

function zaiac --description "Control the ZAIAC / ReviSH desktop through zaiacfs"
    for root in "$HOME/.config/quickshell/revish" "/usr/share/revish"
        if test -x "$root/scripts/zaiac.fish"
            "$root/scripts/zaiac.fish" $argv
            return $status
        end
    end
    echo "zaiac: scripts/zaiac.fish not found" >&2
    return 1
end

function plumb --description "Send objects or piped input through the Plan 9 Object Plumber"
    zaiac plumb $argv
end
