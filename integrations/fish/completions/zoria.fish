# completions/zoria.fish — Dynamic fish tab completions reading live state from zoriafs (/zoria or $XDG_RUNTIME_DIR/zoria).

function __zoria_mnt
    if test -n "$ZORIA_FS"
        echo "$ZORIA_FS"
    else if test -n "$ZAIAC_FS"
        echo "$ZAIAC_FS"
    else if test -d /zoria -a -e /zoria/README
        echo /zoria
    else if test -n "$REVISH_FS_MOUNT"
        echo "$REVISH_FS_MOUNT"
    else if test -n "$XDG_RUNTIME_DIR"
        echo "$XDG_RUNTIME_DIR/zoria"
    else
        echo "/tmp/zoria-"(id -u)
    end
end

function __zoria_windows
    set -l m (__zoria_mnt)
    if test -r "$m/win/index"
        awk -F '\t' '{printf "%s\t%s — %s\n", $1, $2, $7}' "$m/win/index"
    end
end

function __zoria_peers
    set -l m (__zoria_mnt)
    if test -r "$m/peers/index"
        awk -F '\t' '{printf "%s\t%s (%s)\n", $1, $2, $3}' "$m/peers/index"
    end
end

function __zoria_panels
    set -l m (__zoria_mnt)
    if test -r "$m/panels/index"
        awk -F '\t' '{printf "%s\t%s (%s)\n", $1, $3, $2}' "$m/panels/index"
    end
end

function __zoria_pins
    set -l m (__zoria_mnt)
    if test -r "$m/pins/index"
        awk -F '\t' '{printf "%s\t%s\n", $2, $3}' "$m/pins/index"
    end
end

function __zoria_tasks
    set -l m (__zoria_mnt)
    if test -r "$m/tasks/index"
        awk -F '\t' '{printf "%s\t%s\n", $1, $5}' "$m/tasks/index"
    end
end

function __zoria_timers
    set -l m (__zoria_mnt)
    if test -r "$m/timers/index"
        awk -F '\t' '{printf "%s\t%s (%s, %s)\n", $1, $5, $2, $3}' "$m/timers/index"
    end
end

function __zoria_downloads
    set -l m (__zoria_mnt)
    if test -r "$m/downloads/index"
        awk -F '\t' '{printf "%s\t%s (%s)\n", $1, $7, $2}' "$m/downloads/index"
    end
end

function __zoria_sinks
    set -l m (__zoria_mnt)
    if test -r "$m/audio/sinks"
        awk -F '\t' '{printf "%s\t%s (%s%%)\n", $1, $5, $3}' "$m/audio/sinks"
    end
end

function __zoria_namespaces
    set -l m (__zoria_mnt)
    if test -r "$m/ns/index"
        awk -F '\t' '{printf "%s\t%s\n", $1, $3}' "$m/ns/index"
    else
        printf "full\tComplete /zoria\nwork\tProject workspace\nnox\tAgent-safe namespace\nminimal\tRead-only minimal\nairgap\tNetwork-isolated netns\n"
    end
end

# The tree's paths come from the table of nodes (`zoriafs nodes`, tools/fs/nodes.hpp); a '*' is filled from the mount.
function __zoria_nodes
    set -l cli (command -s zoria)
    for candidate in (command -s zoriafs) (path resolve "$cli" 2>/dev/null | path dirname)/../bin/zoriafs "$HOME/.config/quickshell/revish/bin/zoriafs" /usr/share/revish/bin/zoriafs
        if test -x "$candidate"
            "$candidate" nodes 2>/dev/null
            return
        end
    end
end
function __zoria_fs_paths
    set -l m (__zoria_mnt)
    for row in (__zoria_nodes)
        set -l f (string split \t -- "$row")
        test "$f[1]" = /; and continue
        if string match -q -- '*\**' "$f[1]"
            set -l parent (string replace -r '/\*$' '' -- "$f[1]")
            if not string match -q -- '*\**' "$parent"; and test -d "$m/$parent"
                for name in (command ls -1 "$m/$parent" 2>/dev/null)
                    printf '%s/%s\t%s\n' "$parent" "$name" "$f[9]"
                end
            end
        else
            printf '%s\t%s\n' "$f[1]" "$f[9]"
        end
    end | sort -u
end
function __zoria_remote_controls
    for row in (__zoria_nodes)
        set -l f (string split \t -- "$row")
        test "$f[8]" = 9p-rw; and string replace -- '*' KEY "$f[1]"
    end
end

# Load metadata once per shell, without touching the mount or running a handler.
set -l cli (command -s zoria)
if not set -q cli[1]; or not test -x "$cli"
    for candidate in "$HOME/.local/bin/zoria" "$HOME/.config/quickshell/revish/scripts/zoria.fish" "/usr/share/revish/scripts/zoria.fish"
        if test -x "$candidate"
            set cli "$candidate"
            break
        end
    end
end
test -x "$cli"; or return
set -l table ("$cli" --completion-table)
complete -c zoria -f
for row in $table
    set -l f (string split : -- "$row")
    set -l names (string split ' ' -- "$f[2]")
    complete -c zoria -n '__fish_is_nth_token 1' -a "$f[1]" -d "$f[3]"
    complete -c zoria -n '__fish_is_nth_token 2; and __fish_seen_subcommand_from help' -a "$f[1]" -d "$f[3]"
    if test -n "$f[5]"
        set -l verbs
        for mapping in (string split ' ' -- "$f[5]")
            set -l pair (string split = -- "$mapping")
            set -a verbs "$pair[1]"
        end
        complete -c zoria -n "__fish_is_nth_token 2; and __fish_seen_subcommand_from $f[1] $names" -a "$verbs"
    end
end

complete -c zoria -n "__fish_seen_subcommand_from edit weles min send pipe plumb styx" -F
complete -c zoria -n "__fish_seen_subcommand_from file index" -a "(__fish_complete_directories)"
complete -c zoria -n "__fish_seen_subcommand_from wire wires; and __fish_seen_subcommand_from lint view loop live check preview run test start" -F
complete -c zoria -n "__fish_seen_subcommand_from nine 9p; and __fish_seen_subcommand_from send write" -a "(__zoria_remote_controls)"
complete -c zoria -n "__fish_seen_subcommand_from nine 9p; and __fish_seen_subcommand_from host serve" -l controls -d "Allow scoped desktop writes"
complete -c zoria -n "__fish_seen_subcommand_from nine 9p; and __fish_seen_subcommand_from tail watch" -a "preset workspace focus panel sonar audio timer tasks"
complete -c zoria -n "__fish_seen_subcommand_from disk drive" -l host -r -d "SSH host"
complete -c zoria -n "__fish_seen_subcommand_from disk drive; and __fish_is_nth_token 4; and __fish_seen_subcommand_from --host" -a "list read"
complete -c zoria -n "__fish_seen_subcommand_from list read ls cat; and __fish_is_nth_token 2" -a "(__zoria_fs_paths)"
complete -c zoria -n "__fish_seen_subcommand_from wins win; and __fish_is_nth_token 3" -a "(__zoria_windows)"
complete -c zoria -n "__fish_seen_subcommand_from pane panel panels; and __fish_is_nth_token 3" -a "(__zoria_panels)"
complete -c zoria -n "__fish_seen_subcommand_from pins pin; and __fish_is_nth_token 3" -a "(__zoria_pins)"
complete -c zoria -n "__fish_seen_subcommand_from pins pin; and __fish_seen_subcommand_from move; and __fish_is_nth_token 4" -a "prev next"
complete -c zoria -n "__fish_seen_subcommand_from task tasks; and __fish_seen_subcommand_from done" -a "(__zoria_tasks)"
complete -c zoria -n "__fish_seen_subcommand_from time timer timers; and __fish_seen_subcommand_from hold play flip redo drop more pause resume toggle restart rm plus; and __fish_is_nth_token 3" -a "(__zoria_timers)"
complete -c zoria -n "__fish_seen_subcommand_from time timer timers; and __fish_seen_subcommand_from laps sw; and __fish_is_nth_token 3" -a "flip mark wipe"
complete -c zoria -n "__fish_seen_subcommand_from grab dl download; and __fish_seen_subcommand_from drop redo cancel retry; and __fish_is_nth_token 3" -a "(__zoria_downloads)"
complete -c zoria -n "__fish_seen_subcommand_from grab dl download" -l audio -d "Download audio stream"
complete -c zoria -n "__fish_seen_subcommand_from grab dl download" -l video -d "Download video stream"
complete -c zoria -n "__fish_seen_subcommand_from grab dl download" -l file -d "Download plain file"
complete -c zoria -n "__fish_seen_subcommand_from grab dl download" -l clip -r -d "Clip timestamp range (FROM-TO)"
complete -c zoria -n "__fish_seen_subcommand_from vols audio vol sound; and __fish_seen_subcommand_from pick sink; and __fish_is_nth_token 3" -a "(__zoria_sinks)"
complete -c zoria -n "__fish_seen_subcommand_from vols audio vol sound; and __fish_seen_subcommand_from mic; and __fish_is_nth_token 3" -a "mute hear flip"
complete -c zoria -n "__fish_seen_subcommand_from send; and __fish_is_nth_token 2" -a "(__zoria_peers)"
complete -c zoria -n "__fish_seen_subcommand_from pipe plumb styx" -s v -l verb -r -a "default preview open edit lock unlock sign verify nox send download block clip notify" -d "STYX verb"
complete -c zoria -n "__fish_seen_subcommand_from pipe plumb styx" -l extra -r -d "Extra argument (e.g. peer name)"
complete -c zoria -n "__fish_seen_subcommand_from pipe plumb styx" -l dry-run -d "Show rule match without executing"
complete -c zoria -n "__fish_seen_subcommand_from zone ns" -s p -l profile -r -a "(__zoria_namespaces)" -d "Namespace profile"
complete -c zoria -n "__fish_seen_subcommand_from zone ns" -l airgap -d "Disable external network (--unshare-net)"
complete -c zoria -n "__fish_seen_subcommand_from zone ns" -l work -r -a "(__fish_complete_directories)" -d "Bind project folder at /work"
complete -c zoria -n "__fish_seen_subcommand_from zone ns" -l ephemeral -r -a "(__fish_complete_directories)" -d "Overlay temp writable layer over dir"
complete -c zoria -n "__fish_seen_subcommand_from zone ns" -l allow -r -d "Comma-separated RW /zoria entries"
complete -c zoria -n "__fish_seen_subcommand_from zone ns" -l allow-ro -r -d "Comma-separated RO /zoria entries"
complete -c zoria -n "__fish_seen_subcommand_from clip clipboard c; and __fish_seen_subcommand_from read save get set" -l type -r -a "image/png image/jpeg text/plain text/html"

# `zaiac`, the name until 2026-12-16, completes like zoria: that line is in conf.d/zoria.fish, since fish loads this
# file only for a command called zoria
