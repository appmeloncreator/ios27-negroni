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
- Slot **A**: stock OxygenOS, the slot the phone shipped active on (`boot_a`, `vendor_boot_a`, `dtbo_a`, `vbmeta_a`: never touched).
  negroni has no `init_boot` (first API level 31): Magisk patches `boot.img`.
- Slot **B**: `boot_b` = negroni UEFI (Mu-Silicum-negroni) -> DarwinBoot -> iOS 27 kernel.
- Switch: Android -> iOS with root `bootctl set-active-boot-slot 1` (or `fastboot --set-active=b`);
  iOS -> Android with `fastboot --set-active=a`. Later: a UEFI boot-menu entry that flips the active
  slot attribute and resets, so no PC is needed (to research in Mu-Silicium; not assumed to exist).

## Risks / rules
- GPT edits happen only on LUN 0 `userdata` and space after it. Never move other partitions.
- Full backup first (both slots, dtbo, vbmeta, persist, modemst1/2, fsg, and the LUN 0 GPT itself).
- Shrinking is done from TWRP/OrangeFox-style recovery booted via `fastboot boot` (not flashed), only with
  the owner present and approving.

## Scripts (scripts/dualboot/, nothing writes to the phone)
1. `01-backup.sh`: rooted adb; dd-pulls slot A/B boot chain, persist/modemst/fsg/fsc/devinfo and the userdata
   LUN's primary + backup GPT into `backup/` (gitignored), with SHA256SUMS.
2. `02-measure.sh`: partition table of the userdata LUN as TSV (4 KiB LBAs).
3. `03-plan-carve.py layout.tsv [--ios-gib 40]`: dry run; prints the shrink/new-partition `sgdisk` commands for
   recovery and the board.toml `[userdata]` values. Refuses if userdata is not last on its LUN.
   Check the GPT's entry count (`sgdisk -p`) leaves a free slot before running anything.

## Phone log (NE2215, OxygenOS 15.0.0.1302(EX01), kernel 5.10.226-android12-9-o)
- 2026-11-27: bootloader unlocked (verifiedbootstate orange). Magisk v31.1 and Oxygen Updater 7.1.0 installed (checksums
  match their GitHub releases). fastbootd has no `fetch`, so stock boot.img must come from the full OTA.
- 2026-11-27: KernelSU v2.1.2 GKI `android12-5.10.226_2024-11-boot.img` via `fastboot boot` (RAM only) fell into
  recovery: the generic kernel does not boot OxygenOS here. Dropped. Phone back on stock, nothing flashed.
- Root is on hold (owner's call). Next route when resumed: full OTA on the phone, verify download domain and signature
  against the phone's `/system/etc/security/otacerts.zip`, extract boot.img, Magisk patch, `fastboot boot`, direct install.
- 2026-11-27: stock images from the official NE2213 15.0.0.1302(EX01) full OTA (gauss-componentotamanual.allawnofs.com,
  found through the catalog iOSPlus10's fetch-stock-ota.sh uses). Its whole-file signature verifies against the phone's
  own `local_OTA.x509.pem` (otacerts.zip). boot/vendor_boot/dtbo are byte-identical to the phone's `_a` partitions.
- 2026-11-27: Magisk v31.1-patched boot.img RAM-booted (`fastboot boot`, nothing flashed); Shell granted root.
  `01-backup.sh` -> `backup/54bebf40-20261127-181954/` (both slots' boot chain, persist, modemst1/2, fsg, fsc, devinfo,
  oplusreserve1-5, sda primary + backup GPT, SHA256SUMS). Not in git.
- Layout (02-measure.sh): userdata = sda14 is last on sda; disk 30271488 LBAs; GPT entry array is one 4 KiB block
  (32 entries, 14 used), so `ios` fits as entry 15. userdata type 1b81e7e6-f50d-419b-a739-2aeef8da3335, unique
  b0b9f713-0c6a-e754-5d67-b95921cddba1. sgdisk 1.0.9.2 is on the phone. Plan (40 GiB): userdata 2839276..19785471
  (64.6 GiB), ios 19785472..30271481.

## Creating the `ios` partition (needs the owner's OK: wipes Android's data once)
Measured layout (2026-11-27): sda14 `userdata` 2839276..30271482, last usable LBA 30271482, 32 GPT entries (14 used),
userdata type 1b81e7e6-f50d-419b-a739-2aeef8da3335, unique b0b9f713-0c6a-e754-5d67-b95921cddba1, sgdisk 1.0.9.2 on the phone.
Root comes from a RAM-booted Magisk image (backup/stock/magisk_patched.img); nothing is flashed for it.

1. Rooted Android, everything backed up (done: backup/54bebf40-20261127-181954, both GPT copies included).
2. Rewrite the GPT (the kernel keeps the old table until reboot; the f2fs on userdata is now larger than its
   partition, so Android must not boot before step 3):
   su -c 'sgdisk -d 14 -n 14:2839276:19785471 -c 14:userdata -t 14:1b81e7e6-f50d-419b-a739-2aeef8da3335 \
          -u 14:b0b9f713-0c6a-e754-5d67-b95921cddba1 -n 15:19785472:30271481 -c 15:ios -t 15:8300 /dev/block/sda'
   su -c 'sgdisk -v /dev/block/sda; sgdisk -p /dev/block/sda'
3. adb reboot fastboot (fastbootd), then `fastboot -w` formats the shrunk userdata (Android setup starts over).
4. `fastboot flash ios <negroni root image>` writes the SHNGROOT image (OS + SystemOS windows + the two .vroot tables).
5. Reboot to Android on slot A and check it boots; then the iPadOS RAM test (`vermeer-root-partition=ios`).
Undo: write back sda-gpt-primary.bin / sda-gpt-backup.bin from the backup with dd and `fastboot -w`.
