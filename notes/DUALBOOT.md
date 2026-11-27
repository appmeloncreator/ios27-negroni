# Dual boot: OxygenOS + iOS 27 on negroni

## Problem
A/B slots give two *boot chains*, but both slots share one `userdata`. The original plan wrote the iOS root
into `userdata`, which would destroy Android. A real dual boot needs iOS to have its own partition.

## Design (the public Windows-on-ARM method for OnePlus/Snapdragon phones)
WOA projects (e.g. the OnePlus 6/7/8/9 and SM8450 Renegade/WOA guides) shrink `userdata` and add new GPT
partitions after it from a recovery shell with `parted`/`sgdisk`. We do the same, with one partition:

| Partition | Size | Use |
|-----------|------|-----|
| `userdata` | shrunk (128 GB phone: ~110 GB -> ~70 GB) | Android, unchanged role |
| `ios` (new) | ~40 GB | iOS 27 root (HFS+/APFS image), `board.toml [userdata]` points here |

Shrinking `userdata` **wipes Android data once** (it is reformatted); after that both systems keep their data.
`[userdata] first_lba/last_lba` in board.toml becomes the new `ios` partition's LBAs (name kept for UniXNU).

## Boot selection
- Slot **B**: stock OxygenOS (`boot_b`, `init_boot_b`, `vendor_boot_b`, `vbmeta_b`: never touched).
- Slot **A**: `boot_a` = negroni UEFI (Mu-Silicum-negroni) -> DarwinBoot -> iOS 27 kernel.
- Switch: Android -> iOS with root `bootctl set-active-boot-slot 0` (or `fastboot --set-active=a`);
  iOS -> Android with `fastboot --set-active=b`. Later: a UEFI boot-menu entry that flips the active
  slot attribute and resets, so no PC is needed (to research in Mu-Silicium; not assumed to exist).

## Risks / rules
- GPT edits happen only on LUN 0 `userdata` and space after it. Never move other partitions.
- Full backup first (all of slot A, dtbo, vbmeta, persist, modemst1/2, fsg, and the LUN 0 GPT itself).
- Shrinking is done from TWRP/OrangeFox-style recovery booted via `fastboot boot` (not flashed), only with
  the owner present and approving.

## Scripts (scripts/dualboot/, nothing writes to the phone)
1. `01-backup.sh`: rooted adb; dd-pulls slot A/B boot chain, persist/modemst/fsg/fsc/devinfo and the userdata
   LUN's primary + backup GPT into `backup/` (gitignored), with SHA256SUMS.
2. `02-measure.sh`: partition table of the userdata LUN as TSV (4 KiB LBAs).
3. `03-plan-carve.py layout.tsv [--ios-gib 40]`: dry run; prints the shrink/new-partition `sgdisk` commands for
   recovery and the board.toml `[userdata]` values. Refuses if userdata is not last on its LUN.
   Check the GPT's entry count (`sgdisk -p`) leaves a free slot before running anything.
