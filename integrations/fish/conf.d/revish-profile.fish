# conf.d/revish-profile.fish — ReviSH's profile for interactive fish (the installer puts it here; --no-fish-profile
# leaves it out and takes an installed one away, and so does --uninstall).
#
# It is a file of its own beside your config.fish, which it never touches. fish reads conf.d first, so anything your
# config.fish says afterwards wins; and a name you already use (a function of your own, an abbreviation) is left alone
# here as well. Scripts and other non-interactive shells get nothing of it.
#
#   ls   eza, directories first, with icons where the terminal shows them
#   ll   the long listing            la   the long listing with hidden files
#
# Without eza nothing is defined: ls, ll and la stay what fish and the system make of them.
# Switch it off without removing it:  set -U revish_fish_profile off

status is-interactive; or return
test "$revish_fish_profile" = off; and return
command -q eza; or return

# is this name already someone's: an abbreviation, or a function that does not come with fish itself?
function __revish_taken --argument-names name
    abbr --query -- $name 2>/dev/null; and return 0
    set -l where (functions --details -- $name 2>/dev/null)
    test -z "$where" -o "$where" = n/a; and return 1
    string match -q -- "$__fish_data_dir/*" $where; and return 1
    string match -q -- "embedded:*" $where; and return 1              # fish 4 carries its own functions inside itself
    return 0
end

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
functions --erase __revish_taken
