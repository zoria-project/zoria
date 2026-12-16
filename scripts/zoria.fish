#!/usr/bin/env fish
# zoria.fish — First-class fish CLI for zoriafs (Desktop Filesystem, STYX router & Linux Namespaces).

set -l script_dir (dirname (realpath (status filename)))
set -l repo_root (realpath "$script_dir/..")
set -l fs_bin "$repo_root/bin/zoriafs"
if not test -x "$fs_bin"
    if command -q zoriafs
        set fs_bin (command -s zoriafs)
    end
end

set -l mnt "$ZORIA_FS"
test -z "$mnt"; and set mnt "$ZAIAC_FS"   # the name until 2026-12-16
if test -z "$mnt"
    if test -d /zoria -a -e /zoria/README
        set mnt /zoria
    else if test -n "$REVISH_FS_MOUNT"
        set mnt "$REVISH_FS_MOUNT"
    else if test -n "$XDG_RUNTIME_DIR"
        set mnt "$XDG_RUNTIME_DIR/zoria"
    else
        set mnt "/tmp/zoria-"(id -u)
    end
end

function _zoria_wait_mount -a mnt
    for i in (seq 1 30)
        if test -e "$mnt/README" 2>/dev/null
            return 0
        end
        sleep 0.05
    end
    return 1
end

function _zoria_automount -a mnt fs_bin repo_root
    if test -e "$mnt/README" 2>/dev/null
        return 0
    end
    # Clean any stale FUSE endpoint ("Transport endpoint is not connected")
    if not test -d "$mnt" 2>/dev/null
        fusermount3 -uz "$mnt" 2>/dev/null; or fusermount -uz "$mnt" 2>/dev/null; or true
    end
    # 1. Prefer mounting through the running Quickshell so /zoria gets live desktop state
    if command -q qs
        qs -p "$repo_root" ipc call zoriafs mount >/dev/null 2>&1; or qs -c revish ipc call zoriafs mount >/dev/null 2>&1; or true
        if _zoria_wait_mount "$mnt"
            return 0
        end
    end
    # 2. Standalone fallback (TTY / SSH / shell not running): start daemon in background
    if test -x "$fs_bin"
        nohup "$fs_bin" serve --mount "$mnt" >/dev/null 2>&1 </dev/null &
        disown 2>/dev/null; or true
        if _zoria_wait_mount "$mnt"
            return 0
        end
    end
    return 1
end

function _zoria_need_mount -a mnt fs_bin repo_root
    if test -e "$mnt/README" 2>/dev/null
        return 0
    end
    if _zoria_automount "$mnt" "$fs_bin" "$repo_root"
        return 0
    end
    echo "zoria: could not mount zoriafs at $mnt (is fuse3 installed?)" >&2
    return 1
end

# Public name, existing handler and aliases, summary, usage, action translations.
# Only the action slot is translated. Paths, URLs and piped data stay literal.
set -l commands \
    'help:help -h --help:Show command help:[COMMAND]:' \
    'stat:status:Desktop status and mount point::' \
    'diag:doctor:Check paths and mount without starting services::' \
    'desk:ws workspace w:Read or switch workspace:[NUMBER]:' \
    'look:preset p:Read or switch preset:[NAME]:' \
    'wins:win:List and control windows:[list] ; pick|hide|full|shut|chat [ID]:list pick=focus hide=min full=max shut=close chat=nox' \
    'pane:panel panels:Open and close panels:[list] ; open|shut|flip KEY:list open shut=close flip=toggle' \
    'pins:pins pin:Manage pinned apps:[list] ; keep|drop ID ; move ID prev|next:list keep=add drop=remove move' \
    'task:task tasks:Manage tasks:[list] ; make TEXT [TIME] ; done NAME:list make=add done' \
    'clip:clip clipboard c:Read, write or clear the clipboard:[read] ; save [TEXT] ; hist ; copy ID ; wipe ; read|save --type MIME:read=get save=set hist=history copy wipe=clear' \
    'tune:media m:Control media playback:[info|play|hold|flip|next|prev]:info=now play hold=pause flip=toggle next prev' \
    'vols:audio vol sound:Control PipeWire volume, mute and devices:[info] ; [set] N|+N|-N ; mute|hear|flip ; mic [mute|hear|flip|N] ; outs|apps ; pick ID:info set=volume mute hear=unmute flip=toggle mic outs=sinks apps=streams pick=sink' \
    'time:timer timers:Manage HOURGLASS countdowns and stopwatch:[list] ; make DURATION [LABEL] ; hold|play|flip|redo|drop ID ; more ID DURATION ; wipe ; laps [flip|mark|wipe]:list make=add hold=pause play=resume flip=toggle redo=restart drop=rm more=plus wipe=clear laps=sw' \
    'file:index:Open INDEX:[DIR]:' \
    'edit:weles min:Open Weles:[FILE ...] ; --tui [--vi] [FILE]:' \
    'tapp:tui:Manage terminal apps:weles ; list ; add NAME [--icon ICON] PROGRAM [ARG ...] ; remove NAME:' \
    'grab:dl download:Manage SIPHON download queue:[list] ; [save] [--audio|--video|--file] [--clip FROM-TO] URL ; drop|redo ID ; wipe:list save=add drop=cancel redo=retry wipe=clear' \
    'pipe:plumb styx:Route an object or pipeline through STYX:[--verb V] [--extra ARG] [--dry-run] [OBJECT]:' \
    'send:send:Send files to a RAVEN peer:PEER FILE ...:' \
    'chat:nox:Control NOX:[info] ; tell TEXT ; link FILE ... ; mode VALUE ; desk NAME ; open|stop|wipe:info=state tell=ask link=attach mode desk=workspace open stop wipe=reset' \
    'safe:locket:Manage LOCKET keys and files:[list] ; keys|seal ; lock|open|sign|test|copy FILE ...:list=entries keys seal=lock-all lock open=unlock sign test=verify copy' \
    'nets:sonar:Inspect SONAR network state:[list] ; port|wall|info|mute|hear|open ; mark IP:list=hosts port=listen wall=firewall info=notifications mute hear=unmute open mark=stage' \
    'wire:wires:Manage WIRES rules:lint|view|loop|live FILE ; test FILE ID ; stat|stop ; hold|play ID:lint=check view=preview loop=run live=start test stat=status stop hold=pause play=resume' \
    'plug:plugins:Manage plugin packages:list ; save|test|load DIR:list save=export test=verify load=restore' \
    'list:ls:List ZORIAFS entries:[PATH]:' \
    'read:cat:Read a ZORIAFS file:PATH:' \
    'nine:9p:Access ZORIAFS over 9P:list [PATH] ; read PATH ; send PATH VALUE ; tail [TOPIC] ; host [--controls]:list=ls read=cat send=write tail=watch host=serve' \
    'disk:drive:Read a local or remote shared drive:[--host HOST] list [PATH] ; [--host HOST] read PATH ; host:list=ls read=cat host=serve' \
    'zone:ns:Use a Linux namespace:list ; show NAME ; exec [OPTIONS] -- [COMMAND ...]:list show exec=run' \
    'bind:mount:Mount ZORIAFS:[--fg] [DIR]:' \
    'free:unmount umount:Unmount ZORIAFS:[DIR]:'

# Fish reads the same command table once when loading completions.
if test "$argv[1]" = --completion-table
    printf '%s\n' $commands
    exit 0
end

set -l requested "$argv[1]"
set -l rest $argv[2..-1]
set -l detail 0
if test (count $argv) -eq 0; or contains -- "$requested" help -h --help
    if not set -q rest[1]
        echo "zoria COMMAND [ACTION] [ARGS]    ·    zoria help COMMAND"
        echo
        for row in $commands
            set -l f (string split : -- "$row")
            printf '  %-5s %s\n' "$f[1]" "$f[3]"
        end
        echo
        echo 'Examples'
        echo '  zoria desk 3                 zoria tune next'
        echo '  zoria look "CIRRUS"          zoria pane open dl'
        echo '  echo hello | zoria clip save'
        echo '  zoria clip read | zoria pipe'
        echo 'Previous names still work. Use zoria help COMMAND to see aliases.'
        exit 0
    end
    set requested "$rest[1]"
    set detail 1
end

set -l cmd
set -l public
set -l forms
for row in $commands
    set -l f (string split : -- "$row")
    set -l names (string split ' ' -- "$f[2]")
    contains -- "$requested" "$f[1]" $names; or continue
    set cmd $names[1]
    set public $f[1]
    set forms "$f[4]"
    if test $detail = 1
        printf '%s — %s\n\n' "$f[1]" "$f[3]"
        for usage in (string split ' ; ' -- "$f[4]")
            string trim --right -- "  zoria $f[1] $usage"
        end
        set -l aliases
        for name in $names
            test "$name" = "$f[1]"; or set -a aliases $name
        end
        if set -q aliases[1]
            echo "Aliases: $aliases"
        end
        for mapping in (string split ' ' -- "$f[5]")
            set -l pair (string split = -- "$mapping")
            if set -q pair[2]
                printf '  %-5s  = %s\n' "$pair[1]" "$pair[2]"
            end
        end
        switch "$f[1]"
            case clip
                echo 'With no TEXT, save reads stdin. Use --type for binary data.'
                echo 'Example: echo hello | zoria clip save'
            case wins
                echo 'Without an ID the action targets the current window.'
            case task
                echo 'Use HH:MM for TIME. NAME can be a unique task filename prefix.'
            case grab
                echo 'A URL queues the download immediately. Use --clip MM:SS-MM:SS for media clips.'
            case vols
                echo 'Examples: zoria vols 60 · zoria vols +5 · zoria vols mute · zoria vols outs'
            case time
                echo 'Examples: zoria time make 25m Tea · zoria time hold 1 · zoria time drop 1'
            case look
                echo 'Example: zoria look "CIRRUS"'
        end
        exit 0
    end
    set -l pos 1
    if test "$cmd" = drive; and test "$rest[1]" = --host
        set pos 3
    end
    if set -q rest[$pos]; and test -n "$f[5]"
        for mapping in (string split ' ' -- "$f[5]")
            set -l pair (string split = -- "$mapping")
            if test "$rest[$pos]" = "$pair[1]"
                set rest[$pos] $pair[-1]
                break
            end
        end
    end
    break
end
if not set -q cmd[1]
    echo "zoria: unknown command '$requested' (run: zoria help)" >&2
    exit 2
end

function _zoria_usage --inherit-variable public --inherit-variable forms
    for form in (string split ' ; ' -- "$forms")
        echo "  zoria $public $form" >&2
    end
end

switch $cmd
    case index
        exec sh "$repo_root/scripts/app.sh" files $rest
    case dl
        if test (count $rest) -eq 0; or test (count $rest) -eq 1 -a "$rest[1]" = list
            if _zoria_automount "$mnt" "$fs_bin" "$repo_root"; and test -r "$mnt/downloads/index"
                cat "$mnt/downloads/index"
                exit 0
            end
            exec qs -p "$repo_root" ipc call download list
        end
        switch "$rest[1]"
            case clear
                if test (count $rest) -ne 1
                    _zoria_usage
                    exit 2
                end
                _zoria_need_mount "$mnt" "$fs_bin" "$repo_root"; or exit 1
                printf 'clear\n' > "$mnt/downloads/ctl"
                exit 0
            case cancel retry rm
                if test (count $rest) -ne 2
                    _zoria_usage
                    exit 2
                end
                _zoria_need_mount "$mnt" "$fs_bin" "$repo_root"; or exit 1
                if not string match -qr '^[0-9]+$' -- "$rest[2]"; or not test -e "$mnt/downloads/$rest[2]"
                    echo "zoria grab: no download '$rest[2]' (see: zoria grab list)" >&2
                    exit 1
                end
                if test "$rest[1]" = rm
                    rm -f -- "$mnt/downloads/$rest[2]"
                else
                    printf '%s %s\n' "$rest[1]" "$rest[2]" > "$mnt/downloads/ctl"
                end
                exit 0
        end
        set -l args $rest
        if test "$args[1]" = add
            set args $args[2..-1]
        end
        set -l mode auto
        set -l clip ""
        while set -q args[1]; and string match -q -- '--*' "$args[1]"
            switch "$args[1]"
                case --audio
                    set mode audio
                    set args $args[2..-1]
                case --video
                    set mode video
                    set args $args[2..-1]
                case --file
                    set mode file
                    set args $args[2..-1]
                case --clip
                    if test (count $args) -lt 2; or not string match -qr '^[0-9:]+-[0-9:]+$' -- "$args[2]"
                        _zoria_usage
                        exit 2
                    end
                    set clip "$args[2]"
                    set args $args[3..-1]
                case '*'
                    _zoria_usage
                    exit 2
            end
        end
        if test (count $args) -ne 1; or not string match -rqi '^((https?|ftp)://[^[:space:]]+|magnet:\?[^[:space:]]+)$' -- "$args[1]"
            _zoria_usage
            exit 2
        end
        if _zoria_automount "$mnt" "$fs_bin" "$repo_root"; and test -e "$mnt/downloads/new"
            if test -n "$clip"
                printf '%s %s %s\n' "$mode" "$clip" "$args[1]" > "$mnt/downloads/new"
            else if test "$mode" != auto
                printf '%s %s\n' "$mode" "$args[1]" > "$mnt/downloads/new"
            else
                printf '%s\n' "$args[1]" > "$mnt/downloads/new"
            end
            exit 0
        end
        if test "$mode" != auto -o -n "$clip"
            _zoria_need_mount "$mnt" "$fs_bin" "$repo_root"; or exit 1
        end
        exec qs -p "$repo_root" ipc call download add "$args[1]"

    case audio
        _zoria_need_mount "$mnt" "$fs_bin" "$repo_root"; or exit 1
        if test (count $rest) -eq 0; or test (count $rest) -eq 1 -a "$rest[1]" = info
            set -l vol (string trim -- (cat "$mnt/audio/volume"))
            set -l mute (string trim -- (cat "$mnt/audio/mute"))
            set -l mic (string split \t -- (string trim -- (cat "$mnt/audio/mic")))
            printf 'volume\t%s%%\tmute=%s\nmic\t%s%%\t%s\n' "$vol" "$mute" "$mic[1]" "$mic[2]"
            exit 0
        end
        if test (count $rest) -eq 1; and string match -qr '^[+-]?[0-9]{1,3}%?$' -- "$rest[1]"
            printf '%s\n' "$rest[1]" > "$mnt/audio/volume"
            exit 0
        end
        switch "$rest[1]"
            case volume
                if test (count $rest) -ne 2; or not string match -qr '^[+-]?[0-9]{1,3}%?$' -- "$rest[2]"
                    _zoria_usage
                    exit 2
                end
                printf '%s\n' "$rest[2]" > "$mnt/audio/volume"
            case mute unmute toggle
                if test (count $rest) -ne 1
                    _zoria_usage
                    exit 2
                end
                printf '%s\n' "$rest[1]" > "$mnt/audio/mute"
            case mic
                if test (count $rest) -eq 1
                    cat "$mnt/audio/mic"
                else if test (count $rest) -eq 2
                    set -l mop "$rest[2]"
                    switch "$mop"
                        case hear
                            set mop unmute
                        case flip
                            set mop toggle
                    end
                    if not contains -- "$mop" mute unmute toggle on off live; and not string match -qr '^[0-9]{1,3}%?$' -- "$mop"
                        _zoria_usage
                        exit 2
                    end
                    printf '%s\n' "$mop" > "$mnt/audio/mic"
                else
                    _zoria_usage
                    exit 2
                end
            case sinks
                if test (count $rest) -ne 1
                    _zoria_usage
                    exit 2
                end
                cat "$mnt/audio/sinks"
            case streams
                if test (count $rest) -ne 1
                    _zoria_usage
                    exit 2
                end
                cat "$mnt/audio/streams"
            case sink
                if test (count $rest) -lt 2
                    _zoria_usage
                    exit 2
                end
                printf 'sink %s\n' (string join ' ' -- $rest[2..-1]) > "$mnt/audio/ctl"
            case stream
                if test (count $rest) -ne 3; or not string match -qr '^[0-9]+$' -- "$rest[2]"; or not string match -qr '^[0-9]{1,3}%?$' -- "$rest[3]"
                    _zoria_usage
                    exit 2
                end
                printf 'stream %s %s\n' "$rest[2]" "$rest[3]" > "$mnt/audio/ctl"
            case '*'
                _zoria_usage
                exit 2
        end

    case timer
        _zoria_need_mount "$mnt" "$fs_bin" "$repo_root"; or exit 1
        if test (count $rest) -eq 0; or test (count $rest) -eq 1 -a "$rest[1]" = list
            cat "$mnt/timers/index"
            exit 0
        end
        switch "$rest[1]"
            case add
                if test (count $rest) -lt 2; or not string match -qr '^([0-9]+(\.[0-9]+)?([hms][0-9hms.]*)?|[0-9]+(:[0-9]{1,2}){1,2})$' -- "$rest[2]"
                    _zoria_usage
                    exit 2
                end
                printf '%s\n' (string join ' ' -- $rest[2..-1]) > "$mnt/timers/new"
            case clear
                if test (count $rest) -ne 1
                    _zoria_usage
                    exit 2
                end
                printf 'clear\n' > "$mnt/timers/ctl"
            case sw
                if test (count $rest) -eq 1
                    cat "$mnt/timers/stopwatch"
                else if test (count $rest) -eq 2
                    set -l sop "$rest[2]"
                    switch "$sop"
                        case flip
                            set sop toggle
                        case mark
                            set sop lap
                        case wipe
                            set sop reset
                    end
                    if not contains -- "$sop" toggle lap reset
                        _zoria_usage
                        exit 2
                    end
                    printf 'sw %s\n' "$sop" > "$mnt/timers/ctl"
                else
                    _zoria_usage
                    exit 2
                end
            case pause resume toggle restart rm plus
                if test "$rest[1]" = plus
                    if test (count $rest) -ne 3
                        _zoria_usage
                        exit 2
                    end
                else if test (count $rest) -ne 2
                    _zoria_usage
                    exit 2
                end
                set -l tid "$rest[2]"
                if not test -e "$mnt/timers/$tid"; or contains -- "$tid" index new ctl stopwatch
                    echo "zoria time: no timer '$tid' (see: zoria time list)" >&2
                    exit 1
                end
                if test "$rest[1]" = rm
                    rm -f -- "$mnt/timers/$tid"
                else if test "$rest[1]" = plus
                    printf 'plus %s %s\n' "$tid" "$rest[3]" > "$mnt/timers/ctl"
                else
                    printf '%s %s\n' "$rest[1]" "$tid" > "$mnt/timers/ctl"
                end
            case '*'
                _zoria_usage
                exit 2
        end
    case tui
        exec sh "$repo_root/scripts/app.sh" weles --tui-app $rest
    case weles
        exec env ZORIA_FS="$mnt" sh "$repo_root/scripts/app.sh" weles $rest

    case plugins
        if test (count $rest) -eq 1; and test "$rest[1]" = list
            exec "$repo_root/bin/revish-helper" plugins list
        else if test (count $rest) -eq 2; and contains -- "$rest[1]" export verify restore
            exec "$repo_root/bin/revish-helper" plugins $rest
        end
        _zoria_usage
        exit 2

    case 9p drive wires
        if not test -x "$fs_bin"
            echo "zoria: run sh scripts/build-fs.sh in $repo_root" >&2
            exit 1
        end
        exec env ZORIA_FS="$mnt" "$fs_bin" "$cmd" $rest

    case doctor
        echo "Checkout: $repo_root"
        echo "Daemon:   $fs_bin"
        if not test -x "$fs_bin"
            echo "Missing daemon. Run sh scripts/build-fs.sh in the checkout." >&2
        end
        echo "Mount:    $mnt"
        if not test -r "$mnt/README"; or not cat "$mnt/README" >/dev/null
            echo "Cannot read zoriafs. Check the shell and mount path." >&2
            if not test -e /dev/fuse
                echo "/dev/fuse is unavailable in this environment." >&2
            end
            exit 1
        end
        echo "Desktop filesystem readable"
        exit 0

    case status
        _zoria_need_mount "$mnt" "$fs_bin" "$repo_root"; or exit 1
        cat "$mnt/README"

    case ls
        _zoria_need_mount "$mnt" "$fs_bin" "$repo_root"; or exit 1
        set -l sub ""
        if test (count $rest) -ge 1
            set sub (string trim --left --chars=/ -- $rest[1])
        end
        ls -la "$mnt/$sub"

    case cat
        _zoria_need_mount "$mnt" "$fs_bin" "$repo_root"; or exit 1
        if test (count $rest) -lt 1
            _zoria_usage
            exit 2
        end
        set -l sub (string trim --left --chars=/ -- $rest[1])
        cat "$mnt/$sub"

    case preset
        _zoria_need_mount "$mnt" "$fs_bin" "$repo_root"; or exit 1
        if test (count $rest) -eq 0
            cat "$mnt/preset"
        else
            printf '%s\n' (string join ' ' -- $rest) > "$mnt/preset"
        end

    case ws
        _zoria_need_mount "$mnt" "$fs_bin" "$repo_root"; or exit 1
        if test (count $rest) -eq 0
            cat "$mnt/workspace"
        else
            if test (count $rest) -ne 1; or not string match -qr '^[1-9][0-9]*$' -- "$rest[1]"
                _zoria_usage
                exit 2
            end
            printf '%s\n' "$rest[1]" > "$mnt/workspace"
        end

    case win
        _zoria_need_mount "$mnt" "$fs_bin" "$repo_root"; or exit 1
        if test (count $rest) -eq 0; or test "$rest[1]" = list
            cat "$mnt/win/index"
            exit 0
        end
        if not contains -- "$rest[1]" focus min max minimize maximize close nox; or test (count $rest) -gt 2
            _zoria_usage
            exit 2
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
        if not string match -qr '^(current|[0-9]+)$' -- "$id"
            exit 2
        end
        if not test -e "$mnt/win/$id/ctl"
            echo "zoria wins: no window '$id'" >&2
            exit 1
        end
        printf '%s\n' "$op" > "$mnt/win/$id/ctl"

    case panel
        _zoria_need_mount "$mnt" "$fs_bin" "$repo_root"; or exit 1
        if test (count $rest) -eq 0; or test "$rest[1]" = list
            cat "$mnt/panels/index"
            exit 0
        end
        if not contains -- "$rest[1]" open close toggle; or test (count $rest) -lt 2
            _zoria_usage
            exit 2
        end
        if not test -e "$mnt/panels/$rest[2]/ctl"
            echo "zoria pane: no panel '$rest[2]' (see: zoria pane list)" >&2
            exit 1
        end
        printf '%s\n' "$rest[1]" > "$mnt/panels/$rest[2]/ctl"

    case pins
        _zoria_need_mount "$mnt" "$fs_bin" "$repo_root"; or exit 1
        if test (count $rest) -eq 0; or test "$rest[1]" = list
            cat "$mnt/pins/index"
            exit 0
        end
        if test (count $rest) -lt 2
            _zoria_usage
            exit 2
        end
        set -l id $rest[2]
        if string match -q '*/*' -- "$id"; or test "$id" = index -o "$id" = ctl
            echo "zoria pins: '$id' is not an application's id" >&2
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
                    echo "zoria pins: '$id' is not pinned (see: zoria pins list)" >&2
                    exit 1
                end
                rm -f -- "$mnt/pins/$id"
            case move
                if not test -e "$mnt/pins/$id"
                    echo "zoria pins: '$id' is not pinned (see: zoria pins list)" >&2
                    exit 1
                end
                set -l by 0
                switch "$rest[3]"
                    case prev up left -1
                        set by -1
                    case next down right 1 +1
                        set by 1
                end
                if test $by -eq 0
                    _zoria_usage
                    exit 2
                end
                printf 'move %s %s\n' "$id" $by > "$mnt/pins/ctl"
            case '*'
                _zoria_usage
                exit 2
        end

    case task
        _zoria_need_mount "$mnt" "$fs_bin" "$repo_root"; or exit 1
        if test (count $rest) -eq 0; or test "$rest[1]" = list
            cat "$mnt/tasks/index"
            exit 0
        end
        switch $rest[1]
            case add
                if test (count $rest) -lt 2
                    _zoria_usage
                    exit 2
                end
                printf '%s\n' (string join ' ' -- $rest[2..-1]) > "$mnt/tasks/new"
            case done tick
                if test (count $rest) -lt 2
                    _zoria_usage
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
                    echo "zoria task: no open task '$rest[2]' (see: zoria task list)" >&2
                    exit 1
                else if test (count $found) -gt 1
                    echo "zoria task: '$rest[2]' is the start of several: $found" >&2
                    exit 1
                end
                rm -f -- "$mnt/tasks/$found[1]"
            case '*'
                _zoria_usage
                exit 2
        end

    case plumb
        if not test -x "$fs_bin"
            echo "zoria: zoriafs binary not built yet (run: sh scripts/build-fs.sh)" >&2
            exit 1
        end
        _zoria_automount "$mnt" "$fs_bin" "$repo_root" >/dev/null 2>&1; or true
        env ZORIA_FS="$mnt" "$fs_bin" plumb $rest

    case send
        _zoria_need_mount "$mnt" "$fs_bin" "$repo_root"; or exit 1
        if test (count $rest) -lt 2
            _zoria_usage
            exit 2
        end
        set -l peer $rest[1]
        if not test -d "$mnt/peers/$peer/drop"
            echo "zoria send: peer '$peer' is not online (see: zoria ls peers)" >&2
            exit 1
        end
        for f in $rest[2..-1]
            cp -- "$f" "$mnt/peers/$peer/drop/"; or exit 1
        end

    case nox
        _zoria_need_mount "$mnt" "$fs_bin" "$repo_root"; or exit 1
        if test (count $rest) -gt 0
            if contains -- "$rest[1]" state open stop reset
                if test (count $rest) -ne 1
                    _zoria_usage
                    exit 2
                end
            else if not contains -- "$rest[1]" ask attach mode workspace; or test (count $rest) -lt 2
                _zoria_usage
                exit 2
            end
        end
        if test (count $rest) -eq 0; or test "$rest[1]" = state
            cat "$mnt/nox/state"
        else if test "$rest[1]" = ask
            printf '%s\n' (string join ' ' -- $rest[2..-1]) > "$mnt/nox/ask"
        else if test "$rest[1]" = attach
            for p in $rest[2..-1]
                set -l resolved (realpath -e -- "$p"); or exit 1
                printf '%s\n' "$resolved" > "$mnt/nox/attach"
            end
        else
            printf '%s\n' (string join ' ' -- $rest) > "$mnt/nox/ctl"
        end

    case locket
        _zoria_need_mount "$mnt" "$fs_bin" "$repo_root"; or exit 1
        if test (count $rest) -gt 0
            if contains -- "$rest[1]" entries keys lock-all
                if test (count $rest) -ne 1
                    _zoria_usage
                    exit 2
                end
            else if not contains -- "$rest[1]" lock unlock sign verify copy; or test (count $rest) -lt 2
                _zoria_usage
                exit 2
            end
        end
        if test (count $rest) -eq 0; or test "$rest[1]" = entries
            cat "$mnt/locket/entries"
        else if test "$rest[1]" = keys
            cat "$mnt/locket/keys"
        else
            printf '%s\n' (string join ' ' -- $rest) > "$mnt/locket/ctl"
        end

    case clip
        set -l action get
        if test (count $rest) -gt 0
            set action "$rest[1]"
        end
        if contains -- "$action" get set; and test "$rest[2]" = --type; and test (count $rest) -ge 3
            if test (count $rest) -ne 3; or not string match -qr '^[^ /]+/[^ ]+$' -- "$rest[3]"
                _zoria_usage
                exit 2
            end
            if test -z "$WAYLAND_DISPLAY"
                echo "zoria clip: typed data needs Wayland" >&2
                exit 1
            end
            if test "$action" = get
                exec wl-paste --no-newline --type "$rest[3]"
            else if isatty stdin
                echo "zoria clip save --type MIME needs piped input" >&2
                exit 2
            end
            exec wl-copy --type "$rest[3]"
        end
        function _zoria_clip_text
            printf '%s' "$argv[1]"
            for word in $argv[2..-1]
                printf ' %s' "$word"
            end
        end
        # The history backend only supplies previews. Read live text when possible.
        switch "$action"
            case copy
                if test (count $rest) -ne 2; or not string match -qr '^[0-9]+$' -- "$rest[2]"
                    _zoria_usage
                    exit 2
                end
                exec sh "$repo_root/scripts/clipboard.sh" copy "$rest[2]"
            case clear
                if test (count $rest) -ne 1
                    _zoria_usage
                    exit 2
                end
                if test -n "$WAYLAND_DISPLAY"; and type -q wl-copy
                    # wl-paste reports --clear as nil on many compositors,
                    # which prompts clipboard keepers to restore the previous item.
                    exec wl-copy --type 'text/plain;charset=utf-8' </dev/null
                end
                _zoria_need_mount "$mnt" "$fs_bin" "$repo_root"; or exit 1
                printf '' > "$mnt/clip/now"
            case get history
                if test (count $rest) -gt 1
                    _zoria_usage
                    exit 2
                end
                if test "$action" = history; and test -n "$WAYLAND_DISPLAY"; and test -f "$repo_root/scripts/clipboard.sh"
                    if test (sh "$repo_root/scripts/clipboard.sh" backend) != none
                        exec sh "$repo_root/scripts/clipboard.sh" list
                    end
                end
                if test "$action" = get; and test -n "$WAYLAND_DISPLAY"; and type -q wl-paste
                    exec wl-paste --no-newline --type text
                end
                _zoria_need_mount "$mnt" "$fs_bin" "$repo_root"; or exit 1
                if test "$action" = history
                    cat "$mnt/clip/history"
                else
                    cat "$mnt/clip/now"
                end
            case set
                if test (count $rest) -lt 2; and isatty stdin
                    _zoria_usage
                    exit 2
                end
                if test -n "$WAYLAND_DISPLAY"; and type -q wl-copy
                    if test (count $rest) -lt 2
                        exec wl-copy
                    end
                    _zoria_clip_text $rest[2..-1] | wl-copy
                else
                    _zoria_need_mount "$mnt" "$fs_bin" "$repo_root"; or exit 1
                    if test (count $rest) -lt 2
                        cat > "$mnt/clip/now"
                    else
                        _zoria_clip_text $rest[2..-1] > "$mnt/clip/now"
                    end
                end
            case '*'
                _zoria_usage
                exit 2
        end

    case media
        _zoria_need_mount "$mnt" "$fs_bin" "$repo_root"; or exit 1
        if test (count $rest) -gt 0
            if contains -- "$rest[1]" now play pause toggle next prev previous
                if test (count $rest) -ne 1
                    _zoria_usage
                    exit 2
                end
            else
                _zoria_usage
                exit 2
            end
        end
        if test (count $rest) -eq 0; or test "$rest[1]" = now
            cat "$mnt/media/now"
        else
            printf '%s\n' "$rest[1]" > "$mnt/media/ctl"
        end

    case sonar
        _zoria_need_mount "$mnt" "$fs_bin" "$repo_root"; or exit 1
        if test (count $rest) -gt 0
            if contains -- "$rest[1]" hosts listen firewall notifications mute unmute open
                if test (count $rest) -ne 1
                    _zoria_usage
                    exit 2
                end
            else if not contains -- "$rest[1]" stage; or test (count $rest) -lt 2
                _zoria_usage
                exit 2
            end
        end
        if test (count $rest) -eq 0; or test "$rest[1]" = hosts
            cat "$mnt/sonar/hosts"
        else if test "$rest[1]" = listen
            cat "$mnt/sonar/listen"
        else if test "$rest[1]" = notifications
            cat "$mnt/sonar/notifications"
        else if test "$rest[1]" = mute; or test "$rest[1]" = unmute
            if not test -r "$mnt/sonar/notifications"
                echo "zoria: reload the updated desktop bridge and zoriafs first" >&2
                exit 1
            end
            printf '%s\n' "$rest[1]" > "$mnt/sonar/ctl"
        else if test "$rest[1]" = firewall
            cat "$mnt/sonar/firewall"
        else
            printf '%s\n' (string join ' ' -- $rest) > "$mnt/sonar/ctl"
        end

    case ns
        if not test -x "$fs_bin"
            echo "zoria: zoriafs binary not built yet (run: sh scripts/build-fs.sh)" >&2
            exit 1
        end
        if test (count $rest) -eq 0; or test "$rest[1]" = list
            "$fs_bin" ns list
        else if test "$rest[1]" = show -a (count $rest) -ge 2
            _zoria_need_mount "$mnt" "$fs_bin" "$repo_root"; or exit 1
            cat "$mnt/ns/$rest[2]"
        else if test "$rest[1]" = run
            _zoria_need_mount "$mnt" "$fs_bin" "$repo_root"; or exit 1
            env ZORIA_FS="$mnt" "$fs_bin" ns run --mount "$mnt" $rest[2..-1]
        else
            _zoria_usage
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
        if _zoria_automount "$dir" "$fs_bin" "$repo_root"
            echo "zoriafs mounted at $dir"
        else
            echo "zoria: failed to mount zoriafs at $dir" >&2
            exit 1
        end

    case unmount
        if test (count $rest) -gt 1
            _zoria_usage
            exit 2
        end
        if test (count $rest) -eq 1
            set mnt "$rest[1]"
        end
        if not test -x "$fs_bin"
            fusermount3 -uz "$mnt"
            exit $status
        end
        "$fs_bin" unmount "$mnt"

    case '*'
        echo "zoria: unknown subcommand '$cmd' (run: zoria help)" >&2
        exit 2
end
