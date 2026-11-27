#!/usr/bin/env python3
"""Dry-run planner: from 02-measure.sh's TSV, compute a shrunk userdata + new `ios` partition.

Prints the sgdisk commands to run later from a recovery shell (owner present) and the board.toml
[userdata] values. Executes nothing. Refuses unless userdata is the last partition on its LUN."""
import argparse, sys

ap = argparse.ArgumentParser()
ap.add_argument("layout"); ap.add_argument("--ios-gib", type=int, default=40)
ap.add_argument("--min-android-gib", type=int, default=32)
a = ap.parse_args()
LBA = 4096; ALIGN = 256  # 1 MiB in 4 KiB LBAs
disk, parts = None, []
for line in open(a.layout):
    f = line.split()
    if f[0] == "disk": disk = int(f[3])
    else: parts.append((f[0], int(f[1]), int(f[2]), int(f[3])))
if disk is None or not parts: sys.exit("bad layout file")
parts.sort(key=lambda p: p[2])
name, num, start, count = parts[-1]
if name != "userdata": sys.exit(f"refusing: last partition is {name}, not userdata")
usable_end = disk - 6  # backup GPT: header + 4 entry blocks at 4 KiB, plus header LBA
ios_lbas = a.ios_gib * (1 << 30) // LBA
ios_first = ((usable_end - ios_lbas) // ALIGN) * ALIGN
ios_last = usable_end - 1
ud_last = ios_first - 1
if (ud_last - start + 1) * LBA < a.min_android_gib << 30:
    sys.exit("refusing: userdata would be under --min-android-gib")
gib = lambda n: f"{n * LBA / (1 << 30):.1f} GiB"
print(f"userdata #{num}: {start}..{start+count-1} ({gib(count)}) -> {start}..{ud_last} ({gib(ud_last-start+1)})")
print(f"ios (new #{max(p[1] for p in parts)+1}): {ios_first}..{ios_last} ({gib(ios_last-ios_first+1)})\n")
n = max(p[1] for p in parts) + 1
print("# From recovery, owner present. Record userdata's GUIDs first: sgdisk -i %d /dev/block/sda" % num)
print(f"sgdisk -d {num} -n {num}:{start}:{ud_last} -c {num}:userdata "
      f"-t {num}:<userdata type GUID> -u {num}:<userdata unique GUID> /dev/block/sda")
print(f"sgdisk -n {n}:{ios_first}:{ios_last} -c {n}:ios -t {n}:8300 /dev/block/sda")
print("# then format userdata from recovery (wipes Android data once)\n")
print(f"[userdata]  # board.toml: the ios partition\nfirst_lba = {ios_first}\nlast_lba = {ios_last}\nlba_bytes = {LBA}")
