#!/usr/bin/env bash
# Unattended RAM-boot test: boot IMAGE once, wait for the phone to come back to Android, fetch the iPadOS log.
#   scripts/negroni-test.sh IMAGE [MINUTES=20] [OUT=backup/logs]
# Nothing is flashed: `fastboot boot` runs IMAGE from RAM, and any reset (panic, negroni-autoreset=<s>, watchdog)
# boots slot A (Android) again. NegroniLastLog (package/SourceStorage.cpp) leaves the kernel log in Android's ramoops
# console zone; Android's pstore exposes it and BootReceiver stores its tail (64 KiB) in DropBox as SYSTEM_LAST_KMSG,
# which `dumpsys dropbox` reads without root. With FULL=1 a bugreport is also taken: its LAST KMSG section holds the
# whole 256 KiB ring (dumpstate reads pstore as root).
set -euo pipefail
image=${1:?usage: negroni-test.sh IMAGE [MINUTES] [OUT]}
minutes=${2:-20}
out=${3:-backup/logs}
[ -f "$image" ] || { echo "no image $image" >&2; exit 2; }
mkdir -p "$out"
stamp=$(date +%Y%m%d-%H%M%S)
log="$out/$stamp-$(basename "$image" .img)"

if ! fastboot devices | grep -q .; then
  adb get-state >/dev/null 2>&1 || { echo "phone in neither adb nor fastboot" >&2; exit 3; }
  adb reboot bootloader
  for _ in $(seq 60); do fastboot devices | grep -q . && break; sleep 2; done
fi
fastboot devices | grep -q . || { echo "phone did not reach fastboot" >&2; exit 3; }
start_ms=$(( $(date +%s) * 1000 ))
# Live log over USB while iPadOS runs (NegroniUsbLog); it ends when the port disappears.
"$(dirname "$0")/negroni-usblog.sh" "$log.usb.txt" 600 >/dev/null 2>"$log.usb.err" &
fastboot boot "$image"
echo "booted $(basename "$image") at $(date); waiting up to $minutes min for Android"

sleep 60   # let iPadOS start; adb is unavailable until Android is back
deadline=$(( $(date +%s) + minutes * 60 ))
until [ "$(adb shell getprop sys.boot_completed 2>/dev/null | tr -d '\r')" = 1 ]; do
  [ "$(date +%s)" -lt "$deadline" ] || { echo "Android not back after $minutes min (iPadOS still running or hung)"; exit 4; }
  sleep 10
done
echo "Android back at $(date)"
sleep 30   # BootReceiver files the previous boot's pstore shortly after boot completes

adb shell dumpsys dropbox --print SYSTEM_LAST_KMSG > "$log.dropbox.txt" 2>&1 || true
python3 -I - "$log.dropbox.txt" "$start_ms" "$log.txt" <<'PY'
import re, sys
text = open(sys.argv[1], errors='replace').read()
# Entries start with "========================================\nYYYY-MM-DD HH:MM:SS SYSTEM_LAST_KMSG ..."; keep the last.
parts = re.split(r'\n?={20,}\n', text)
entries = [p for p in parts if 'SYSTEM_LAST_KMSG' in p.split('\n', 1)[0]]
body = entries[-1].split('\n', 1)[1] if entries else ''
open(sys.argv[3], 'w').write(body)
print(f'{len(entries)} SYSTEM_LAST_KMSG entries; last one {len(body)} bytes; NegroniLastLog marker:',
      'yes' if 'NegroniLastLog' in body else 'no')
PY
if [ "${FULL:-0}" = 1 ]; then
  adb bugreport "$log.bugreport.zip" >/dev/null 2>&1 || true
  unzip -p "$log.bugreport.zip" 'bugreport*.txt' 2>/dev/null |
    awk '/^------ LAST KMSG/{p=1;next} p&&/^------ /{exit} p' > "$log.full.txt" || true
  echo "full ring: $(wc -c < "$log.full.txt") bytes"
fi
echo "log: $log.txt"
tail -40 "$log.txt"
