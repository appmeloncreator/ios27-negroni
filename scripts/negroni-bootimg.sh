#!/usr/bin/env bash
# Pack the negroni test boot image (RAM boot with `fastboot boot`; nothing is flashed).
# Recipe: iOSPlus10's external/slop/uefi/negroni/shim-mu.sh, the layout that boots this Mu firmware on the phone:
#   kernel  = slop's shim built BOARD=negroni (copies the FD to 0xA7100000 and jumps; Linux arm64 header,
#             text_offset 0, flags 0xa, which this ABL requires)
#   ramdisk = SILICIUM_UEFI.fd padded to 1 MiB, then the UniXNU payload FAT (NegroniBootMemoryDxe finds it there)
#   header v4, pagesize 4096, cmdline "bootconfig"; the DTB comes from the phone's own vendor_boot.
# Usage: scripts/negroni-bootimg.sh SHIM_IMAGE MU_TREE FD PAYLOAD OUT
set -euo pipefail
shim=$1 mu=$2 fd=$3 payload=$4 out=$5
rd=$(mktemp)
trap 'rm -f "$rd"' EXIT
python3 -I - "$fd" "$payload" "$rd" <<'PY'
import sys
fd = open(sys.argv[1], 'rb').read(); pl = open(sys.argv[2], 'rb').read()
pad = (len(fd) + 0xfffff) & ~0xfffff
open(sys.argv[3], 'wb').write(fd + b'\0' * (pad - len(fd)) + pl)
PY
python3 "$mu/Resources/Scripts/mkbootimg.py" --kernel "$shim" --ramdisk "$rd" --header_version 4 --pagesize 4096 \
  --os_version 12.0.0 --os_patch_level 2026-03-00 --cmdline bootconfig -o "$out"
size=$(stat -f %z "$out" 2>/dev/null || stat -c %s "$out")
[ "$size" -le 201326592 ] || { echo "error: $out is $size bytes, boot partition is 201326592" >&2; exit 1; }
shasum -a 256 "$out"
