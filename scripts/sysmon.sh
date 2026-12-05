#!/bin/sh
# sysmon.sh — one system snapshot, one line per metric.
# Called periodically by services/SysMon.qml.
head -n1 /proc/stat
awk '/^(MemTotal|MemAvailable|SwapTotal|SwapFree):/{ sub(":", "", $1); print $1, $2 }' /proc/meminfo
df -B1 --output=size,used / 2>/dev/null | awk 'NR==2 { print "DISK", $1, $2 }'
awk -F'[: ]+' 'NR>2 && $2 != "lo" { rx += $3; tx += $11 } END { print "NET", rx+0, tx+0 }' /proc/net/dev
t=0
for f in /sys/class/hwmon/hwmon*/temp1_input; do
    [ -r "$f" ] || continue
    n=$(cat "$(dirname "$f")/name" 2>/dev/null)
    case "$n" in k10temp|coretemp|zenpower|cpu_thermal|acpitz) v=$(cat "$f"); [ "$v" -gt "$t" ] && t=$v ;; esac
done
echo "TEMP $t"
gpu=""
# The GPU only on request (sysmon.sh gpu): something on screen shows it. nvidia-smi only while the NVIDIA card is awake:
# on a laptop with two GPUs asking a suspended card wakes it, and every few seconds that keeps it from ever sleeping.
nvidia_awake() {
    for d in /sys/bus/pci/drivers/nvidia/0000:*; do
        [ -r "$d/power/runtime_status" ] || continue
        [ "$(cat "$d/power/runtime_status")" = active ] && return 0
    done
    return 1
}
if [ "${1:-}" = gpu ] && command -v nvidia-smi >/dev/null 2>&1 && nvidia_awake; then
    gpu=$(nvidia-smi --query-gpu=utilization.gpu --format=csv,noheader,nounits 2>/dev/null | head -n1 | tr -d ' ')
    case "$gpu" in ''|*[!0-9.]*) gpu="" ;; esac
fi
if [ "${1:-}" = gpu ] && [ -z "$gpu" ]; then
    for f in /sys/class/drm/card*/device/gpu_busy_percent /sys/class/drm/card*/device/gt_busy_percent; do
        [ -r "$f" ] || continue
        gpu=$(cat "$f" 2>/dev/null)
        case "$gpu" in ''|*[!0-9.]*) gpu=""; continue ;; esac
        [ -n "$gpu" ] && break
    done
fi
[ -n "$gpu" ] && echo "GPU $gpu"
echo "LOAD $(cut -d' ' -f1-3 /proc/loadavg)"
echo "UP $(cut -d' ' -f1 /proc/uptime)"
for b in /sys/class/power_supply/BAT*; do
    [ -d "$b" ] && echo "BAT $(cat "$b/capacity") $(cat "$b/status")"
    break
done
