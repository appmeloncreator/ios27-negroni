#!/usr/bin/env bash
# Record the live iPadOS kernel log from NegroniUsbLog (package/NegroniUsbLog.h): a CDC-ACM port, 1209:0001.
#   scripts/negroni-usblog.sh [OUT_FILE] [WAIT_SECONDS=900]
# Waits for the port, then copies everything it sends to OUT_FILE (and stdout) until the port goes away.
set -uo pipefail
out=${1:-backup/logs/usblog-$(date +%Y%m%d-%H%M%S).txt}
wait=${2:-900}
mkdir -p "$(dirname "$out")"
port=""
for _ in $(seq "$wait"); do
  for p in /dev/cu.usbmodem*; do
    [ -e "$p" ] || continue
    # Only our device: check its USB vendor/product in the registry.
    if ioreg -r -c IOUSBHostDevice -l 2>/dev/null | awk '/"idVendor" = 4617/{v=1} /"idProduct" = 1/{if(v)f=1} END{exit !f}'; then port=$p; break 2; fi
  done
  sleep 1
done
[ -n "$port" ] || { echo "no NegroniUsbLog port after ${wait}s" >&2; exit 3; }
echo "recording $port -> $out" >&2
stty -f "$port" 115200 raw -echo 2>/dev/null || true
cat "$port" | tee -a "$out"
echo "port closed" >&2
