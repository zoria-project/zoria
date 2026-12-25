#!/bin/sh
# system.sh — what the desktop asks of the system it runs on, the same words with systemd and with OpenRC (elogind's
# loginctl and elogind-inhibit there, services by rc-service, the logger's file for the journal).
#   suspend | hibernate | reboot | poweroff     can-hibernate (says yes, no or challenge)
#   inhibit ARGUMENTS…       systemd-inhibit, or elogind-inhibit with the same arguments
#   failed | errors          services that failed or crashed; what the system's log holds of errors
#   restart-audio | restart-plasma | flush-dns
# ZORIA_INIT=systemd|openrc says which one instead of looking: for the tests.
set -u
systemd() { case "${ZORIA_INIT:-}" in systemd) ;; "") [ -d /run/systemd/system ] ;; *) return 1 ;; esac; }
have() { command -v "$1" >/dev/null 2>&1; }
# OpenRC's tools may lie where a user's PATH does not look. Only theirs are looked for there: PATH itself stays as it is, so
# a stand-in on it is never passed by for the real loginctl.
rc() { t=$1; shift; if have "$t"; then "$t" "$@"; elif [ -x "/sbin/$t" ]; then "/sbin/$t" "$@"; else return 127; fi; }
what=${1:-}
[ $# -gt 0 ] && shift

# the system logger's file, if there is one
log_file() { for f in "${ZORIA_SYSLOG:-/var/log/messages}" /var/log/syslog /var/log/everything/current /var/log/everything.log; do [ -e "$f" ] && { echo "$f"; return; }; done; return 1; }

case "$what" in
    suspend|hibernate|reboot|poweroff)
        if systemd; then exec systemctl "$what"; fi
        have loginctl && exec loginctl "$what"
        case "$what" in                        # no elogind: root's own ways, with the password
            suspend) exec pkexec sh -c 'echo mem > /sys/power/state' ;;
            hibernate) exec pkexec sh -c 'echo disk > /sys/power/state' ;;
            *) exec pkexec "$what" ;;
        esac ;;
    can-hibernate)
        if have busctl; then said=$(busctl call org.freedesktop.login1 /org/freedesktop/login1 org.freedesktop.login1.Manager CanHibernate 2>/dev/null)
        else said=$(dbus-send --system --print-reply --dest=org.freedesktop.login1 /org/freedesktop/login1 org.freedesktop.login1.Manager.CanHibernate 2>/dev/null); fi
        case "$said" in *'"yes"'*) echo yes ;; *'"challenge"'*) echo challenge ;; *) echo no ;; esac ;;
    inhibit)
        have systemd-inhibit && systemd && exec systemd-inhibit "$@"
        have elogind-inhibit && exec elogind-inhibit "$@"
        have systemd-inhibit && exec systemd-inhibit "$@"
        echo "nothing here can hold off sleep: elogind is not installed" >&2; exit 127 ;;
    failed)
        if systemd; then systemctl --failed --no-pager; systemctl --user --failed --no-pager
        elif have rc-status || [ -x /sbin/rc-status ]; then rc rc-status --crashed || echo "no crashed services"; rc rc-status --user --crashed 2>/dev/null
        else echo "neither systemd nor OpenRC is here to ask"; fi
        exit 0 ;;
    errors)
        if systemd; then journalctl -b -p 3 --no-pager | tail -n 40; exit; fi
        if f=$(log_file); then
            [ -r "$f" ] || { echo "$f can be read by root only"; exit 1; }
            grep -iE '\b(error|failed|failure|fatal|critical|panic|segfault)\b' "$f" | tail -n 40
        else dmesg --level=emerg,alert,crit,err 2>/dev/null | tail -n 40 | grep . || echo "no system log file here: a logger such as syslog-ng, sysklogd or metalog writes one"; fi
        exit 0 ;;
    restart-audio)
        if systemd; then exec systemctl --user restart pipewire pipewire-pulse wireplumber; fi
        exec sh "$(dirname -- "$0")/audio-start.sh" again ;;
    restart-plasma)
        if systemd; then exec systemctl --user restart plasma-plasmashell; fi
        kquitapp6 plasmashell 2>/dev/null; sleep 1; setsid -f plasmashell >/dev/null 2>&1 ;;
    flush-dns)
        if have resolvectl && systemd; then exec resolvectl flush-caches; fi
        for s in dnsmasq unbound nscd; do pgrep -x "$s" >/dev/null 2>&1 && { pkexec rc-service "$s" restart; exit; }; done
        echo "nothing here keeps names" ;;
    *) echo "usage: system.sh suspend|hibernate|reboot|poweroff|can-hibernate|inhibit|failed|errors|restart-audio|restart-plasma|flush-dns" >&2; exit 2 ;;
esac
