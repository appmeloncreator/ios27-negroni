#!/usr/bin/env bash
# Read-only backup of negroni before any dual-boot change. Needs rooted Android (slot with root) over adb.
# Writes nothing to the phone. Output: backup/<serial>-<date>/ (gitignored; keep it off git and safe).
set -euo pipefail
SER=$(adb get-serialno); OUT="backup/${SER}-$(date +%Y%m%d-%H%M%S)"; mkdir -p "$OUT"
su_() { adb exec-out "su -c '$1'"; }
su_ id | grep -q 'uid=0' || { echo "no root over adb (grant su to Shell)"; exit 1; }
SLOT=$(adb shell getprop ro.boot.slot_suffix | tr -d '\r')
echo "active slot: $SLOT" | tee "$OUT/info.txt"
adb shell getprop ro.build.display.id >> "$OUT/info.txt"
# Slot A boot chain, both vbmetas/dtbo slots, and the partitions unique to this phone (never in an OTA).
PARTS="boot_a vendor_boot_a dtbo_a vbmeta_a vbmeta_system_a vbmeta_vendor_a
       boot_b vendor_boot_b dtbo_b vbmeta_b
       persist modemst1 modemst2 fsg fsc devinfo oplusreserve1 oplusreserve2 oplusreserve3 oplusreserve4 oplusreserve5"
for p in $PARTS; do
  if su_ "test -e /dev/block/by-name/$p && echo y" | grep -q y; then
    su_ "dd if=/dev/block/by-name/$p bs=1M 2>/dev/null" > "$OUT/$p.img"
    echo "$p $(stat -f%z "$OUT/$p.img" 2>/dev/null || stat -c%s "$OUT/$p.img")" | tee -a "$OUT/info.txt"
  else echo "$p (absent)" | tee -a "$OUT/info.txt"; fi
done
# The LUN that holds userdata: primary GPT (first 6 x 4 KiB) and backup GPT (last 5 x 4 KiB).
DEV=$(su_ "readlink -f /dev/block/by-name/userdata" | tr -d '\r'); DISK=${DEV%%[0-9]*}; NAME=${DISK##*/}
SECT=$(su_ "cat /sys/class/block/$NAME/size" | tr -d '\r')       # 512-byte units
BLK=$((SECT / 8))
su_ "dd if=$DISK bs=4096 count=6 2>/dev/null"                       > "$OUT/$NAME-gpt-primary.bin"
su_ "dd if=$DISK bs=4096 skip=$((BLK - 5)) count=5 2>/dev/null"     > "$OUT/$NAME-gpt-backup.bin"
echo "userdata=$DEV disk=$DISK blocks4k=$BLK" | tee -a "$OUT/info.txt"
(cd "$OUT" && shasum -a 256 * > SHA256SUMS)
echo "backup done: $OUT"
