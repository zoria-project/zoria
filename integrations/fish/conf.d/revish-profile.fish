# conf.d/revish-profile.fish — ReviSH's profile for interactive fish (the installer puts it here; --no-fish-profile
# leaves it out and takes an installed one away, and so does --uninstall).
#
# It is a file of its own beside your config.fish, which it never touches. fish reads conf.d first, so anything your
# config.fish says afterwards wins; and a name you already use (a function of your own, an abbreviation) is left alone
# here as well. Scripts and other non-interactive shells get nothing of it.
#
#   ls   eza, directories first, with icons where the terminal shows them
#   ll   the long listing            la   the long listing with hidden files
#   lt   the tree, two levels        lta  the tree with hidden files          l.   the hidden ones only
# Without eza none of these is defined: ls, ll and la stay what fish and the system make of them.
#
# The shortcuts people carry from one desktop to the next, each only where its program is installed and the name is
# free (not a function, an abbreviation or a program of yours):
#   ... .... .....     up two, three, four directories
#   ff                 find a file by typing, with a look inside (fzf; bat for the look where it is there)
#   open FILE          open with the application set for it, and give the prompt back
#   backup FILE        a copy beside it, FILE.bak
#   compress DIR       DIR.tar.gz           decompress FILE.tar.gz      tarnow / untar   the plain tar pair
#   g gcm gcam gcad    git, commit -m, commit -a -m, commit -a --amend
#   psmem psmem10      what holds the memory          jctl   this boot's errors from the journal
#   update cleanup big gitpkg rip    pacman: upgrade (asks for your password), remove orphans, packages by size,
#                                    how many -git packages, the last 200 installed (big and rip need expac)
#   !! and !$          typed at the prompt: the last command, its last word
#
# Switch all of it off without removing it:  set -U revish_fish_profile off
# Keep ls, ll and la only:                   set -U revish_fish_extras off

status is-interactive; or return
test "$revish_fish_profile" = off; and return

# is this name already someone's: an abbreviation, or a function that does not come with fish itself?
function __revish_taken --argument-names name
    abbr --query -- $name 2>/dev/null; and return 0
    set -l where (functions --details -- $name 2>/dev/null)
    test -z "$where" -o "$where" = n/a; and return 1
    string match -q -- "$__fish_data_dir/*" $where; and return 1
    string match -q -- "embedded:*" $where; and return 1              # fish 4 carries its own functions inside itself
    return 0
end

if command -q eza
    if not __revish_taken ls
        function ls --wraps eza --description "eza, directories first (ReviSH's fish profile)"
            command eza --group-directories-first --icons=auto $argv
        end
    end
    if not __revish_taken ll
        function ll --wraps eza --description "eza, the long listing (ReviSH's fish profile)"
            command eza --long --group-directories-first --icons=auto $argv
        end
    end
    if not __revish_taken la
        function la --wraps eza --description "eza, the long listing with hidden files (ReviSH's fish profile)"
            command eza --long --all --group-directories-first --icons=auto $argv
        end
    end
end

# a name nobody uses yet: not theirs, and not a program either
function __revish_free --argument-names name
    __revish_taken $name; and return 1
    command -q -- $name; and return 1
    return 0
end

if test "$revish_fish_extras" != off
    if command -q eza
        if __revish_free lt
            function lt --wraps eza --description "eza, the tree two levels deep (ReviSH's fish profile)"
                command eza --tree --level=2 --long --group-directories-first --icons=auto $argv
            end
        end
        if __revish_free lta
            function lta --wraps eza --description "eza, the tree with hidden files (ReviSH's fish profile)"
                command eza --tree --level=2 --long --all --group-directories-first --icons=auto $argv
            end
        end
        if __revish_free l.
            function l. --description "eza, the hidden ones only (ReviSH's fish profile)"
                command eza --all --list-dirs --group-directories-first --icons=auto .* $argv
            end
        end
    end

    if __revish_free ...
        function ... --description "up two directories"
            cd ../..
        end
    end
    if __revish_free ....
        function .... --description "up three directories"
            cd ../../..
        end
    end
    if __revish_free .....
        function ..... --description "up four directories"
            cd ../../../..
        end
    end

    if command -q fzf; and __revish_free ff
        function ff --description "find a file by typing, with a look inside"
            if command -q bat
                command fzf --preview 'bat --style=numbers --color=always {}' $argv
            else
                command fzf --preview 'head -n 200 {}' $argv
            end
        end
    end
    if command -q xdg-open; and __revish_free open
        function open --description "open with the application set for it"
            command xdg-open $argv >/dev/null 2>&1 &
            disown 2>/dev/null
        end
    end
    if __revish_free backup
        function backup --argument-names file --description "a copy beside it: FILE.bak"
            test -n "$file"; or begin; echo "backup FILE" >&2; return 2; end
            command cp -a -- $file $file.bak
        end
    end
    if command -q tar
        if __revish_free compress
            function compress --argument-names what --description "DIR.tar.gz of a directory or file"
                test -n "$what"; or begin; echo "compress DIR" >&2; return 2; end
                set -l name (string trim --right --chars=/ -- $what)
                command tar -czf $name.tar.gz -- $name
            end
        end
        if __revish_free decompress
            function decompress --description "unpack a .tar.gz"
                command tar -xzf $argv
            end
        end
        if __revish_free tarnow
            function tarnow --description "tar -acf ARCHIVE FILES: the archive's kind by its name"
                command tar -acf $argv
            end
        end
        if __revish_free untar
            function untar --description "tar -xvf ARCHIVE"
                command tar -xvf $argv
            end
        end
    end

    if command -q git
        if __revish_free g
            function g --wraps git --description git
                command git $argv
            end
        end
        if __revish_free gcm
            function gcm --description "git commit -m"
                command git commit -m $argv
            end
        end
        if __revish_free gcam
            function gcam --description "git commit -a -m"
                command git commit -a -m $argv
            end
        end
        if __revish_free gcad
            function gcad --description "git commit -a --amend"
                command git commit -a --amend $argv
            end
        end
    end

    if __revish_free psmem
        function psmem --description "what holds the memory, most first"
            command ps auxf | command sort -nr -k 4
        end
    end
    if __revish_free psmem10
        function psmem10 --description "the ten that hold the most memory"
            command ps auxf | command sort -nr -k 4 | command head -n 10
        end
    end
    if command -q journalctl; and __revish_free jctl
        function jctl --description "this boot's errors from the journal"
            command journalctl -p 3 -xb $argv
        end
    end

    if command -q pacman
        if __revish_free update
            function update --description "upgrade the system (sudo asks for your password)"
                command sudo pacman -Syu $argv
            end
        end
        if __revish_free cleanup
            function cleanup --description "remove packages nothing needs any more (sudo asks for your password)"
                set -l orphans (command pacman -Qtdq)
                test -n "$orphans"; or begin; echo "nothing to clean up"; return 0; end
                command sudo pacman -Rns $orphans
            end
        end
        if __revish_free gitpkg
            function gitpkg --description "how many -git packages are installed"
                command pacman -Q | command grep -ci -- '-git '
            end
        end
        if command -q expac
            if __revish_free big
                function big --description "installed packages by size"
                    command expac -H M '%m\t%n' | command sort -h | command nl
                end
            end
            if __revish_free rip
                function rip --description "the last 200 packages installed"
                    command expac --timefmt='%Y-%m-%d %T' '%l\t%n %v' | command sort | command tail -n 200 | command nl
                end
            end
        end
    end

    # !! and !$ at the prompt: the last command, its last word (unless ! or $ is bound by you already)
    function __revish_bang
        switch (commandline --current-token)[-1]
            case "!"
                commandline --current-token -- $history[1]
                commandline --function repaint
            case "*"
                commandline --insert !
        end
    end
    function __revish_bang_dollar
        switch (commandline --current-token)[-1]
            case "!"
                commandline --function backward-delete-char history-token-search-backward
            case "*"
                commandline --insert '$'
        end
    end
    if not bind --user ! >/dev/null 2>&1; and not bind --user '$' >/dev/null 2>&1
        bind ! __revish_bang
        bind '$' __revish_bang_dollar
    end
end
functions --erase __revish_free
functions --erase __revish_taken
