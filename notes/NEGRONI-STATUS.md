# OnePlus 10 Pro (negroni) iOS 27: status

## Done (CI, no phone)

- Board retargeted from cupid: name, defconfig `negroni_ios27_defconfig`, `dts/negroni.dts` (memory bank, splash,
  CPU clusters from iOSPlus10's measured device facts).
- The iOS 27.0.1 (24A446, iPhone17,2) kernel builds and prelinks on GitHub Actions (macOS kernel build workflow,
  first green run 45037887690): 91 MB `kernel.macho`, 29 stubbed Apple functions, 16 unresolved closure references.
- Fixes on the way: UniXNU patches superseded upstream (`patches/unixnu-superseded/`), UniXNU's own driver pins,
  offline header precache unpacked in CI, `arm64_platform_sleep_hook` definition (from UniXNU-sheng), the
  `armcpu_spi_mask` stub removed (ArmCpu exports it; UFS stays polled unless `native-ufs-irq=1`).
- CI stops after the kernel when the `UNIXNU_UNIQUE_CHIP_ID` secret is not set (the platform seed is never committed).

- ShengUfs finds the root image by GPT partition name (qusno1 fork bf21739); `vermeer-root-partition=ios` points it at
  the dual-boot `ios` partition, so Android's userdata is never read as the iOS root.

## Needs the phone

1. **iOS partition (dual boot, notes/DUALBOOT.md)**: shrink userdata, add `ios`, then set its LBAs. Old note: `board.toml [userdata] first_lba/last_lba` are 0. Read `/sys/class/block/sdaN/{start,size}`
   for `userdata` (UFS LUN 0, 4096-byte LBAs) on rooted stock OxygenOS.
2. **UEFI firmware**: switch `[firmware]` and the CI checkout from `obaosp/uefi-cupid` (Xiaomi 12) to
   [pawlickerr/Mu-Silicum-negroni](https://github.com/pawlickerr/Mu-Silicum-negroni) (BSD-2-Clause, `negroniPkg`,
   `Platforms/OnePlus/negroniPkg/negroni.dsc`, FD `SILICIUM_UEFI`). Its Qualcomm DXE binaries are not in
   Project-Silicium/Device-Binaries; they come from the phone's own stock firmware (iOSPlus10
   `docs/uefi-binaries.md`, `scripts/uefi/prepare.sh`) and stay out of git. negroni's Mu tree has no
   `Gic-Spurious.patch`; carry cupid's when it is needed.
3. **Platform seed**: set the `UNIXNU_UNIQUE_CHIP_ID` repository secret, then the payload and boot image build.
4. Display (1080x2412 Samsung panel, splash `0xb8000000`): UniXNU's GopFramebuffer (UEFI GOP framebuffer, no GPU
   needed) lists only `ipados-17.7.11-21H461` and `ipados-27.0.1-24A446` as supported OS ABIs, not this board's
   `ios-27.0.1-24A446` (iPhone17,2). Redmi K70 (vermeer, SM8550) gets a screen on iPadOS 27 by using that profile.
   Options: switch negroni to the iPadOS 27 profile (iPad17,3 / J820AP), or adapt GopFramebuffer to the iPhone17,2
   MobileFramebuffer ABI. Owner's call. Touch (Synaptics S3908 TouchComm, I2C `0x4b`): no UniXNU component yet; port
   from iOSPlus10's xnu-8796 driver after the display works.
5. GPU: Adreno 730 (iOSPlus10's NativeAdreno / Metal2Vulkan work, written for xnu-8796).

Flash only with the owner present; test with `fastboot boot` first (dual boot, notes/DUALBOOT.md: Android stays on slot A;
iOS writes only `boot_b`, `vbmeta_b`, `vendor_boot_b`/`dtbo_b` if needed, and the new `ios` partition; never the unique partitions).
