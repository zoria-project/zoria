#!/usr/bin/env fish
# zaiac.fish — First-class fish CLI for zaiacfs (Plan 9 Desktop Filesystem, Object Plumber & Linux Namespaces).

set -l script_dir (dirname (status filename))
set -l repo_root (realpath "$script_dir/..")
set -l fs_bin "$repo_root/bin/zaiacfs"
if not test -x "$fs_bin"
    if command -q zaiacfs
        set fs_bin (command -s zaiacfs)
    end
end

set -l mnt "$ZAIAC_FS"
if test -z "$mnt"
    if test -d /zaiac -a -e /zaiac/README
        set mnt /zaiac
    else if test -n "$XDG_RUNTIME_DIR"
        set mnt "$XDG_RUNTIME_DIR/zaiac"
    else
        set mnt "/tmp/zaiac-"(id -u)
    end
end

function _zaiac_wait_mount -a mnt
    for i in (seq 1 30)
        if test -e "$mnt/README" 2>/dev/null
            return 0
        end
        sleep 0.05
    end
    return 1
end

function _zaiac_automount -a mnt fs_bin repo_root
    if test -e "$mnt/README" 2>/dev/null
        return 0
    end
    # Clean any stale FUSE endpoint ("Transport endpoint is not connected")
    if not test -d "$mnt" 2>/dev/null
        fusermount3 -uz "$mnt" 2>/dev/null; or fusermount -uz "$mnt" 2>/dev/null; or true
    end
    # 1. Prefer mounting through the running Quickshell so /zaiac gets live desktop state
    if command -q qs
        qs -p "$repo_root" ipc call zaiacfs mount >/dev/null 2>&1; or qs -c revish ipc call zaiacfs mount >/dev/null 2>&1; or true
        if _zaiac_wait_mount "$mnt"
            return 0
        end
    end
    # 2. Standalone fallback (TTY / SSH / shell not running): start daemon in background
    if test -x "$fs_bin"
        nohup "$fs_bin" serve --mount "$mnt" >/dev/null 2>&1 </dev/null &
        disown 2>/dev/null; or true
        if _zaiac_wait_mount "$mnt"
            return 0
        end
    end
    return 1
end

function _zaiac_need_mount -a mnt fs_bin repo_root
    if test -e "$mnt/README" 2>/dev/null
        return 0
    end
    if _zaiac_automount "$mnt" "$fs_bin" "$repo_root"
        return 0
    end
    echo "zaiac: could not mount zaiacfs at $mnt (is fuse3 installed?)" >&2
    return 1
end

function _zaiac_usage
    echo "zaiac — Plan 9 Desktop Filesystem, Object Plumber & Linux Namespaces (fish CLI)"
    echo ""
    echo "Usage:"
    echo "  zaiac status                               show mountpoint & live desktop overview"
    echo "  zaiac ls [PATH]                            list entries under /zaiac"
    echo "  zaiac cat <PATH>                           read a virtual file under /zaiac"
    echo "  zaiac preset [NAME]                        get or switch active preset"
    echo "  zaiac ws [N]                               get or switch active workspace"
    echo "  zaiac win [list|focus|min|max|close|nox]   inspect or control windows"
    echo "  zaiac panel [list|open|close|toggle KEY]   the shell's panels"
    echo "  zaiac pins [list|add|remove ID|move ID up|down]   pinned applications"
    echo "  zaiac task [list|add TEXT|done NAME]       today's open tasks (NAME: a file under tasks/, or its start)"
    echo "  zaiac plumb [--verb V] [--extra A] [OBJ]   route object/pipeline through Object Plumber"
    echo "  zaiac send <PEER> <FILE...>                send files via RAVEN (/zaiac/peers/<peer>/drop/)"
    echo "  zaiac nox <state|ask|attach|mode|workspace|open|stop|reset> ..."
    echo "  zaiac locket <entries|keys|lock|unlock|sign|verify|copy|lock-all> ..."
    echo "  zaiac clip [get|set TEXT|history]          read/write clipboard"
    echo "  zaiac media [now|play|pause|toggle|next|prev]"
    echo "  zaiac sonar [hosts|listen|firewall|stage IP]"
    echo "  zaiac ns list | show <NAME> | run [OPTS] -- [CMD...]"
    echo "  zaiac mount [DIR] | unmount [DIR]"
end

if test (count $argv) -eq 0
    _zaiac_usage
    exit 0
end

set -l cmd $argv[1]
set -l rest $argv[2..-1]

switch $cmd
    case -h --help help
        _zaiac_usage
        exit 0

    case status
        _zaiac_need_mount "$mnt" "$fs_bin" "$repo_root"; or exit 1
        cat "$mnt/README"

    case ls
        _zaiac_need_mount "$mnt" "$fs_bin" "$repo_root"; or exit 1
        set -l sub ""
        if test (count $rest) -ge 1
            set sub (string trim --left --chars=/ -- $rest[1])
        end
        ls -la "$mnt/$sub"

    case cat
        _zaiac_need_mount "$mnt" "$fs_bin" "$repo_root"; or exit 1
        if test (count $rest) -lt 1
            echo "usage: zaiac cat <path>" >&2
            exit 2
        end
        set -l sub (string trim --left --chars=/ -- $rest[1])
        cat "$mnt/$sub"

    case preset
        _zaiac_need_mount "$mnt" "$fs_bin" "$repo_root"; or exit 1
        if test (count $rest) -eq 0
            cat "$mnt/preset"
        else
            printf '%s\n' (string join ' ' -- $rest) > "$mnt/preset"
        end

    case ws workspace
        _zaiac_need_mount "$mnt" "$fs_bin" "$repo_root"; or exit 1
        if test (count $rest) -eq 0
            cat "$mnt/workspace"
        else
            printf '%s\n' "$rest[1]" > "$mnt/workspace"
        end

    case win
        _zaiac_need_mount "$mnt" "$fs_bin" "$repo_root"; or exit 1
        if test (count $rest) -eq 0; or test "$rest[1]" = list
            cat "$mnt/win/index"
            exit 0
        end
        set -l op $rest[1]
        set -l id "current"
        if test (count $rest) -ge 2
            set id $rest[2]
        end
        switch $op
            case min
                set op minimize
            case max
                set op maximize
        end
        if not test -e "$mnt/win/$id/ctl"
            echo "zaiac win: no window '$id'" >&2
            exit 1
        end
        printf '%s\n' "$op" > "$mnt/win/$id/ctl"

    case panel panels
        _zaiac_need_mount "$mnt" "$fs_bin" "$repo_root"; or exit 1
        if test (count $rest) -eq 0; or test "$rest[1]" = list
            cat "$mnt/panels/index"
            exit 0
        end
        if not contains -- "$rest[1]" open close toggle; or test (count $rest) -lt 2
            echo "usage: zaiac panel [list|open|close|toggle KEY]" >&2
            exit 2
        end
        if not test -e "$mnt/panels/$rest[2]/ctl"
            echo "zaiac panel: no panel '$rest[2]' (see: zaiac panel list)" >&2
            exit 1
        end
        printf '%s\n' "$rest[1]" > "$mnt/panels/$rest[2]/ctl"

    case pins pin
        _zaiac_need_mount "$mnt" "$fs_bin" "$repo_root"; or exit 1
        if test (count $rest) -eq 0; or test "$rest[1]" = list
            cat "$mnt/pins/index"
            exit 0
        end
        if test (count $rest) -lt 2
            echo "usage: zaiac pins [list|add ID|remove ID|move ID up|down]" >&2
            exit 2
        end
        set -l id $rest[2]
        if string match -q '*/*' -- "$id"; or test "$id" = index -o "$id" = ctl
            echo "zaiac pins: '$id' is not an application's id" >&2
            exit 2
        end
        switch $rest[1]
            case add
                if test -e "$mnt/pins/$id"
                    exit 0
                end
                touch "$mnt/pins/$id"
            case remove rm
                if not test -e "$mnt/pins/$id"
                    echo "zaiac pins: '$id' is not pinned (see: zaiac pins list)" >&2
                    exit 1
                end
                rm -- "$mnt/pins/$id"
            case move
                if not test -e "$mnt/pins/$id"
                    echo "zaiac pins: '$id' is not pinned (see: zaiac pins list)" >&2
                    exit 1
                end
                set -l by 0
                switch "$rest[3]"
                    case up left -1
                        set by -1
                    case down right 1 +1
                        set by 1
                end
                if test $by -eq 0
                    echo "usage: zaiac pins move ID up|down" >&2
                    exit 2
                end
                printf 'move %s %s\n' "$id" $by > "$mnt/pins/ctl"
            case '*'
                echo "usage: zaiac pins [list|add ID|remove ID|move ID up|down]" >&2
                exit 2
        end

    case task tasks
        _zaiac_need_mount "$mnt" "$fs_bin" "$repo_root"; or exit 1
        if test (count $rest) -eq 0; or test "$rest[1]" = list
            cat "$mnt/tasks/index"
            exit 0
        end
        switch $rest[1]
            case add
                if test (count $rest) -lt 2
                    echo "usage: zaiac task add TEXT [HH:MM]" >&2
                    exit 2
                end
                printf '%s\n' (string join ' ' -- $rest[2..-1]) > "$mnt/tasks/new"
            case done tick
                if test (count $rest) -lt 2
                    echo "usage: zaiac task done NAME" >&2
                    exit 2
                end
                # its file's name, or what the name starts with when that names one task only
                set -l found
                for f in "$mnt/tasks/"*
                    set -l name (basename -- $f)
                    if test "$name" = index -o "$name" = new
                        continue
                    end
                    if test "$name" = "$rest[2]"
                        set found $name
                        break
                    end
                    if string match -q -- "$rest[2]*" "$name"
                        set -a found $name
                    end
                end
                if test (count $found) -eq 0
                    echo "zaiac task: no open task '$rest[2]' (see: zaiac task list)" >&2
                    exit 1
                else if test (count $found) -gt 1
                    echo "zaiac task: '$rest[2]' is the start of several: $found" >&2
                    exit 1
                end
                rm -- "$mnt/tasks/$found[1]"
            case '*'
                echo "usage: zaiac task [list|add TEXT|done NAME]" >&2
                exit 2
        end

    case plumb
        if not test -x "$fs_bin"
            echo "zaiac: zaiacfs binary not built yet (run: sh scripts/build-fs.sh)" >&2
            exit 1
        end
        _zaiac_automount "$mnt" "$fs_bin" "$repo_root" >/dev/null 2>&1; or true
        env ZAIAC_FS="$mnt" "$fs_bin" plumb $rest

    case send
        _zaiac_need_mount "$mnt" "$fs_bin" "$repo_root"; or exit 1
        if test (count $rest) -lt 2
            echo "usage: zaiac send <peer> <file...>" >&2
            exit 2
        end
        set -l peer $rest[1]
        if not test -d "$mnt/peers/$peer/drop"
            echo "zaiac send: peer '$peer' is not online (see: zaiac ls peers)" >&2
            exit 1
        end
        for f in $rest[2..-1]
            cp -- "$f" "$mnt/peers/$peer/drop/"
        end

    case nox
        _zaiac_need_mount "$mnt" "$fs_bin" "$repo_root"; or exit 1
        if test (count $rest) -eq 0; or test "$rest[1]" = state
            cat "$mnt/nox/state"
        else if test "$rest[1]" = ask
            printf '%s\n' (string join ' ' -- $rest[2..-1]) > "$mnt/nox/ask"
        else if test "$rest[1]" = attach
            for p in $rest[2..-1]
                printf '%s\n' (realpath "$p") > "$mnt/nox/attach"
            end
        else
            printf '%s\n' (string join ' ' -- $rest) > "$mnt/nox/ctl"
        end

    case locket
        _zaiac_need_mount "$mnt" "$fs_bin" "$repo_root"; or exit 1
        if test (count $rest) -eq 0; or test "$rest[1]" = entries
            cat "$mnt/locket/entries"
        else if test "$rest[1]" = keys
            cat "$mnt/locket/keys"
        else
            printf '%s\n' (string join ' ' -- $rest) > "$mnt/locket/ctl"
        end

    case clip
        _zaiac_need_mount "$mnt" "$fs_bin" "$repo_root"; or exit 1
        if test (count $rest) -eq 0; or test "$rest[1]" = get
            cat "$mnt/clip/now"
        else if test "$rest[1]" = history
            cat "$mnt/clip/history"
        else if test "$rest[1]" = set
            printf '%s' (string join ' ' -- $rest[2..-1]) > "$mnt/clip/now"
        else
            echo "usage: zaiac clip [get|set TEXT|history]" >&2
            exit 2
        end

    case media
        _zaiac_need_mount "$mnt" "$fs_bin" "$repo_root"; or exit 1
        if test (count $rest) -eq 0; or test "$rest[1]" = now
            cat "$mnt/media/now"
        else
            printf '%s\n' "$rest[1]" > "$mnt/media/ctl"
        end

    case sonar
        _zaiac_need_mount "$mnt" "$fs_bin" "$repo_root"; or exit 1
        if test (count $rest) -eq 0; or test "$rest[1]" = hosts
            cat "$mnt/sonar/hosts"
        else if test "$rest[1]" = listen
            cat "$mnt/sonar/listen"
        else if test "$rest[1]" = firewall
            cat "$mnt/sonar/firewall"
        else
            printf '%s\n' (string join ' ' -- $rest) > "$mnt/sonar/ctl"
        end

    case ns
        if not test -x "$fs_bin"
            echo "zaiac: zaiacfs binary not built yet (run: sh scripts/build-fs.sh)" >&2
            exit 1
        end
        if test (count $rest) -eq 0; or test "$rest[1]" = list
            "$fs_bin" ns list
        else if test "$rest[1]" = show -a (count $rest) -ge 2
            _zaiac_need_mount "$mnt" "$fs_bin" "$repo_root"; or exit 1
            cat "$mnt/ns/$rest[2]"
        else if test "$rest[1]" = run
            _zaiac_need_mount "$mnt" "$fs_bin" "$repo_root"; or exit 1
            env ZAIAC_FS="$mnt" "$fs_bin" ns run --mount "$mnt" $rest[2..-1]
        else
            echo "usage: zaiac ns list | show <NAME> | run [OPTS] -- [CMD...]" >&2
            exit 2
        end

    case mount
        set -l fg 0
        set -l dir $mnt
        for a in $rest
            if test "$a" = "--fg" -o "$a" = "--foreground"
                set fg 1
            else
                set dir $a
            end
        end
        if test $fg -eq 1
            exec "$fs_bin" serve --mount "$dir"
        end
        if _zaiac_automount "$dir" "$fs_bin" "$repo_root"
            echo "zaiacfs mounted at $dir"
        else
            echo "zaiac: failed to mount zaiacfs at $dir" >&2
            exit 1
        end

    case unmount umount
        if not test -x "$fs_bin"
            fusermount3 -uz "$mnt"
            exit $status
        end
        "$fs_bin" unmount $rest

    case '*'
        echo "zaiac: unknown subcommand '$cmd' (run: zaiac help)" >&2
        exit 2
end
