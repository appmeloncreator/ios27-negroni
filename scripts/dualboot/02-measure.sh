#!/usr/bin/env bash
# Read-only: dump the userdata LUN's partition list (name, start, size in 4 KiB LBAs) to a TSV for the planner.
set -euo pipefail
su_() { adb exec-out "su -c '$1'"; }
DEV=$(su_ "readlink -f /dev/block/by-name/userdata" | tr -d '\r'); DISK=${DEV%%[0-9]*}; NAME=${DISK##*/}
OUT=${1:-backup/layout-$NAME.tsv}; mkdir -p "$(dirname "$OUT")"
su_ "cd /sys/class/block; echo disk \$(cat $NAME/size); for d in ${NAME}[0-9]*; do
       n=\$(grep PARTNAME= \$d/uevent | cut -d= -f2); echo \$n \$(cat \$d/partition) \$(cat \$d/start) \$(cat \$d/size); done" \
 | tr -d '\r' | awk '$1=="disk"{print "disk\t-\t0\t"$2/8; next} {print $1"\t"$2"\t"$3/8"\t"$4/8}' > "$OUT"
cat "$OUT"; echo "saved $OUT (columns: name, number, first_lba, lba_count; 4 KiB LBAs)"
