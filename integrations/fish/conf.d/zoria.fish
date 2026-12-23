# conf.d/zoria.fish — Exposes $ZORIA_FS and the `zoria` / `styx` commands in fish sessions.

# ZORIA was ZAIAC until 2026-12-16: a session that still sets ZAIAC_FS keeps its mount, and old scripts find it.
if test -z "$ZORIA_FS"; and test -n "$ZAIAC_FS"
    set -gx ZORIA_FS "$ZAIAC_FS"
end
if test -z "$ZORIA_FS"
    if test -d /zoria -a -e /zoria/README
        set -gx ZORIA_FS /zoria
    else if test -n "$ZORIA_FS_MOUNT"
        set -gx ZORIA_FS "$ZORIA_FS_MOUNT"
    else if test -n "$XDG_RUNTIME_DIR"
        set -gx ZORIA_FS "$XDG_RUNTIME_DIR/zoria"
    else
        set -gx ZORIA_FS "/tmp/zoria-"(id -u)
    end
end

function zoria --description "Control the ZORIA desktop through zoriafs"
    # Bypass this function and use the installer's link to the active checkout.
    if command -q zoria
        command zoria $argv
        return $status
    end
    if test -x "$HOME/.local/bin/zoria"
        "$HOME/.local/bin/zoria" $argv
        return $status
    end
    for root in "$HOME/.config/quickshell/zoria" "/usr/share/zoria"
        if test -x "$root/scripts/zoria.fish"
            "$root/scripts/zoria.fish" $argv
            return $status
        end
    end
    echo "zoria: scripts/zoria.fish not found" >&2
    return 1
end

set -q ZAIAC_FS; or set -gx ZAIAC_FS "$ZORIA_FS"

function zaiac --description "ZORIA's command under its earlier name"
    zoria $argv
end

function styx --description "Send objects or piped input through STYX"
    zoria styx $argv
end

function plumb --description "Send objects or piped input through STYX (its name until 2026-12-18: styx)"
    zoria styx $argv
end

if not command -q lavalamp
    function lavalamp --description "Run lavat with the active desktop colours"
        set -l cli (command -s zoria)
        if test -z "$cli"
            set cli "$HOME/.local/bin/zoria"
        end
        set -l lamp (path dirname (path resolve "$cli"))/terminal-bin/lavalamp
        if test -x "$lamp"
            "$lamp" $argv
        else
            echo "lavalamp: cannot find the ZORIA installation" >&2
            return 127
        end
    end
end

# `zaiac`, the name until 2026-12-16, completes like zoria (fish would never load completions/zoria.fish for it)
complete -c zaiac -w zoria

# The fetch shows the preset (TUNER → THEMES, "the preset's fetch"): while the shell keeps its config in the cache, a
# plain `fastfetch` runs with it, also when you have a config of your own. Off, the file goes and your own config is
# used as it is. A --config / -c of yours always wins, and so does a fastfetch function of your own (config.fish
# comes after conf.d).
# In a terminal it is the framed one, fetch-frame.jsonc, whose first line says how many columns it needs, with the logo
# and without (then fetch-bare.jsonc, the frame alone); a narrower terminal, a pipe, the text console or options of yours get the plain one.
if command -q fastfetch
    function fastfetch --wraps fastfetch --description "fastfetch; the preset's fetch while it is on (ZORIA)"
        set -l preset "$HOME/.cache/zoria/fetch.jsonc"
        set -l frame "$HOME/.cache/zoria/fetch-frame.jsonc"
        set -l alone "$HOME/.cache/zoria/fetch-bare.jsonc"
        if test (count $argv) -eq 0; and test -r "$frame"; and isatty stdout; and test "$TERM" != linux; and set -q COLUMNS
            set -l full 0
            set -l bare 0
            read -l -d ' ' mark full bare <"$frame"
            if string match -qr '^[1-9][0-9]*$' -- "$full"; and string match -qr '^[1-9][0-9]*$' -- "$bare"
                if test $COLUMNS -ge $full
                    command fastfetch --config "$frame"
                    return
                else if test $COLUMNS -ge $bare
                    if test -r "$alone"
                        command fastfetch --config "$alone"
                    else
                        command fastfetch --config "$frame" --logo none
                    end
                    return
                end
            end
        end
        if test -r "$preset"; and not contains -- -c $argv; and not contains -- --config $argv; and not string match -q -- '--config=*' $argv
            command fastfetch --config "$preset" $argv
        else
            command fastfetch $argv
        end
    end
end
