#!/bin/sh
# netmon.sh — one sample for the NET MONITOR panel (POSIX sh, no root).
#   IF <name> <rxbytes> <txbytes> <operstate> <type:wifi|eth|virt|other> <signal%|->
#   PROC <connections> <name>                  (every call with "procs")
#   ADDR <iface> <addresses…>  GW <ip> <dev>  DNS <servers…>   (with "info")
for d in /sys/class/net/*; do
    n=${d##*/}
    [ "$n" = lo ] && continue
    rx=$(cat "$d/statistics/rx_bytes" 2>/dev/null || echo 0)
    tx=$(cat "$d/statistics/tx_bytes" 2>/dev/null || echo 0)
    st=$(cat "$d/operstate" 2>/dev/null || echo unknown)
    if [ -d "$d/wireless" ] || [ -d "$d/phy80211" ]; then ty=wifi
    elif [ ! -e "$d/device" ]; then ty=virt
    else ty=eth; fi
    sig=-
    if [ "$ty" = wifi ]; then
        q=$(awk -v i="$n:" '$1 == i { gsub(/\./, "", $3); print $3 }' /proc/net/wireless 2>/dev/null)
        [ -n "$q" ] && sig=$((q * 100 / 70))
    fi
    echo "IF $n $rx $tx $st $ty $sig"
done
case " $* " in
*" procs "*)
    ss -H -t -u -n -p state established 2>/dev/null | sed -n 's/.*users:(("\([^"]*\)".*/\1/p' | sort | uniq -c | sort -rn | head -n 12 |
        while read -r c name; do echo "PROC $c $name"; done
    ;;
esac
case " $* " in
*" info "*)
    ip -brief addr 2>/dev/null | awk '$1 != "lo" { $2=""; print "ADDR", $0 }'
    ip -4 route show default 2>/dev/null | awk '{ print "GW", $3, $5; exit }'
    if command -v resolvectl >/dev/null 2>&1; then
        echo "DNS $(resolvectl dns 2>/dev/null | sed 's/^[^:]*:\s*//' | tr '\n' ' ' | tr -s ' ')"
    else
        echo "DNS $(awk '/^nameserver/ { printf "%s ", $2 }' /etc/resolv.conf)"
    fi
    ;;
esac
