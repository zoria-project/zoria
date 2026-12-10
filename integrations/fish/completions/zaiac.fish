# completions/zaiac.fish — Dynamic fish tab completions reading live state from zaiacfs (/zaiac or $XDG_RUNTIME_DIR/zaiac).

function __zaiac_mnt
    if set -q ZAIAC_FS; and test -d "$ZAIAC_FS"
        echo "$ZAIAC_FS"
    else if test -d /zaiac -a -e /zaiac/README
        echo /zaiac
    else if set -q XDG_RUNTIME_DIR
        echo "$XDG_RUNTIME_DIR/zaiac"
    end
end

function __zaiac_windows
    set -l m (__zaiac_mnt)
    if test -r "$m/win/index"
        awk -F '\t' '{printf "%s\t%s — %s\n", $1, $2, $7}' "$m/win/index"
    end
end

function __zaiac_peers
    set -l m (__zaiac_mnt)
    if test -r "$m/peers/index"
        awk -F '\t' '{printf "%s\t%s (%s)\n", $1, $2, $3}' "$m/peers/index"
    end
end

function __zaiac_panels
    set -l m (__zaiac_mnt)
    if test -r "$m/panels/index"
        awk -F '\t' '{printf "%s\t%s (%s)\n", $1, $3, $2}' "$m/panels/index"
    end
end

function __zaiac_pins
    set -l m (__zaiac_mnt)
    if test -r "$m/pins/index"
        awk -F '\t' '{printf "%s\t%s\n", $2, $3}' "$m/pins/index"
    end
end

function __zaiac_tasks
    set -l m (__zaiac_mnt)
    if test -r "$m/tasks/index"
        awk -F '\t' '{printf "%s\t%s\n", $1, $5}' "$m/tasks/index"
    end
end

function __zaiac_namespaces
    set -l m (__zaiac_mnt)
    if test -r "$m/ns/index"
        awk -F '\t' '{printf "%s\t%s\n", $1, $3}' "$m/ns/index"
    else
        printf "full\tComplete /zaiac\nwork\tProject workspace\nnox\tAgent-safe namespace\nminimal\tRead-only minimal\nairgap\tNetwork-isolated netns\n"
    end
end

function __zaiac_fs_paths
    set -l m (__zaiac_mnt)
    if test -d "$m"
        for p in (command find "$m" -maxdepth 2 -mindepth 1 2>/dev/null)
            string replace -- "$m/" "" "$p"
        end
    end
end

set -l cmds status ls cat preset ws win panel pins task plumb send nox locket clip media sonar ns mount unmount help

complete -c zaiac -f
complete -c zaiac -n "not __fish_seen_subcommand_from $cmds" -a status  -d "Show zaiacfs overview"
complete -c zaiac -n "not __fish_seen_subcommand_from $cmds" -a ls      -d "List entries in /zaiac"
complete -c zaiac -n "not __fish_seen_subcommand_from $cmds" -a cat     -d "Read virtual file in /zaiac"
complete -c zaiac -n "not __fish_seen_subcommand_from $cmds" -a preset  -d "Get or switch desktop preset"
complete -c zaiac -n "not __fish_seen_subcommand_from $cmds" -a ws      -d "Get or switch workspace"
complete -c zaiac -n "not __fish_seen_subcommand_from $cmds" -a win     -d "Inspect or control windows"
complete -c zaiac -n "not __fish_seen_subcommand_from $cmds" -a panel   -d "List, open or close the shell's panels"
complete -c zaiac -n "not __fish_seen_subcommand_from $cmds" -a pins    -d "Pinned applications"
complete -c zaiac -n "not __fish_seen_subcommand_from $cmds" -a task    -d "Today's open tasks"
complete -c zaiac -n "not __fish_seen_subcommand_from $cmds" -a plumb   -d "Route object via Plan 9 Plumber"
complete -c zaiac -n "not __fish_seen_subcommand_from $cmds" -a send    -d "Send files to RAVEN peer"
complete -c zaiac -n "not __fish_seen_subcommand_from $cmds" -a nox     -d "Control NOX local agent"
complete -c zaiac -n "not __fish_seen_subcommand_from $cmds" -a locket  -d "LOCKET keys & file crypto"
complete -c zaiac -n "not __fish_seen_subcommand_from $cmds" -a clip    -d "Clipboard read/write/history"
complete -c zaiac -n "not __fish_seen_subcommand_from $cmds" -a media   -d "MPRIS playback control"
complete -c zaiac -n "not __fish_seen_subcommand_from $cmds" -a sonar   -d "Network & firewall view"
complete -c zaiac -n "not __fish_seen_subcommand_from $cmds" -a ns      -d "Run command in Linux namespace"
complete -c zaiac -n "not __fish_seen_subcommand_from $cmds" -a mount   -d "Mount zaiacfs manually"
complete -c zaiac -n "not __fish_seen_subcommand_from $cmds" -a unmount -d "Unmount zaiacfs"

complete -c zaiac -n "__fish_seen_subcommand_from ls cat" -a "(__zaiac_fs_paths)"
complete -c zaiac -n "__fish_seen_subcommand_from win" -a "list focus min max close nox"
complete -c zaiac -n "__fish_seen_subcommand_from win" -a "(__zaiac_windows)"
complete -c zaiac -n "__fish_seen_subcommand_from panel" -a "list open close toggle"
complete -c zaiac -n "__fish_seen_subcommand_from panel" -a "(__zaiac_panels)"
complete -c zaiac -n "__fish_seen_subcommand_from pins" -a "list add remove move"
complete -c zaiac -n "__fish_seen_subcommand_from pins" -a "(__zaiac_pins)"
complete -c zaiac -n "__fish_seen_subcommand_from task" -a "list add done"
complete -c zaiac -n "__fish_seen_subcommand_from task; and __fish_seen_subcommand_from done" -a "(__zaiac_tasks)"
complete -c zaiac -n "__fish_seen_subcommand_from send" -a "(__zaiac_peers)"
complete -c zaiac -n "__fish_seen_subcommand_from send" -F
complete -c zaiac -n "__fish_seen_subcommand_from plumb" -s v -l verb -r -a "default preview open lock unlock sign verify nox send download block clip notify" -d "Plumber verb"
complete -c zaiac -n "__fish_seen_subcommand_from plumb" -l extra -r -d "Extra argument (e.g. peer name)"
complete -c zaiac -n "__fish_seen_subcommand_from plumb" -l dry-run -d "Show rule match without executing"
complete -c zaiac -n "__fish_seen_subcommand_from plumb" -F
complete -c zaiac -n "__fish_seen_subcommand_from nox" -a "state ask attach mode workspace open stop reset"
complete -c zaiac -n "__fish_seen_subcommand_from locket" -a "entries keys lock unlock sign verify copy lock-all"
complete -c zaiac -n "__fish_seen_subcommand_from clip" -a "get set history"
complete -c zaiac -n "__fish_seen_subcommand_from media" -a "now play pause toggle next prev"
complete -c zaiac -n "__fish_seen_subcommand_from sonar" -a "hosts listen firewall stage"
complete -c zaiac -n "__fish_seen_subcommand_from ns" -a "list show run"
complete -c zaiac -n "__fish_seen_subcommand_from ns" -s p -l profile -r -a "(__zaiac_namespaces)" -d "Namespace profile"
complete -c zaiac -n "__fish_seen_subcommand_from ns" -l airgap -d "Disable external network (--unshare-net)"
complete -c zaiac -n "__fish_seen_subcommand_from ns" -l work -r -a "(__fish_complete_directories)" -d "Bind project folder at /work"
complete -c zaiac -n "__fish_seen_subcommand_from ns" -l ephemeral -r -a "(__fish_complete_directories)" -d "Overlay temp writable layer over dir"
complete -c zaiac -n "__fish_seen_subcommand_from ns" -l allow -r -d "Comma-separated RW /zaiac entries"
complete -c zaiac -n "__fish_seen_subcommand_from ns" -l allow-ro -r -d "Comma-separated RO /zaiac entries"
