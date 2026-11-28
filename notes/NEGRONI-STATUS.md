# OnePlus 10 Pro (negroni) iPadOS 27: status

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

## First boot (2026-11-28, RAM boot)

`fastboot boot` of a header-v2 image (slop negroni shim + Mu negroniPkg FD padded to 1 MiB + UniXNU payload, stock
vendor_boot DTBs) reaches the UniXNU menu and boots the iPadOS 27 kernel. Fixes on the way: header v4 makes ABL put
the stock vendor ramdisk first (shim fell back to its probe); the NE2211 memory map ran past this 8 GB phone's RAM
(ASSERT [ArmCpuDxe]); firmware's UFSDxe leaves the UFS stream on SMMU bank 2 (ShengUfs takeover).

Boot 3 (2026-11-28): root mounted from `ios`, launchd started; stalled on IOKit-busy CPU nodes (NATIVE_UFS personalities), fixed in the defconfig.

## Needs the phone

1. **iOS partition (dual boot, notes/DUALBOOT.md)**: shrink userdata, add `ios`, then set its LBAs. Old note: `board.toml [userdata] first_lba/last_lba` are 0. Read `/sys/class/block/sdaN/{start,size}`
   for `userdata` (UFS LUN 0, 4096-byte LBAs) on rooted stock OxygenOS.
2. **UEFI firmware: built locally 2026-11-27** (`backup/firmware/negroni-SILICIUM_UEFI-DEBUG.fd`, 3 MiB, sha256
   25604855..., not in git). Inputs: the phone's stock `uefi.img` (BOOT.MXF.2.0-00925.2-WAIPIO-1.560195.4, from the
   verified OTA); iOSPlus10's MIT pipeline (`scripts/uefi/patch-dxe.sh`, `binaries.py`, `build-macos.sh`): all 7 r0q
   DXE patches ported at the same offsets iOSPlus10 documents (ClockDxe 0xedd0, PmicDxe 0x3e70/0x3e84, SPMI 0x2e80,
   TzDxeLA byte 0xf55c, UFSDxe 0xcad0, UsbConfigDxe 0x51d8, UsbMsdDxe 0x40d0); every Binaries/negroni path
   negroniPkg references exists. Tree: akshaynexus/Mu-Silicum-negroni 4b524ab (fork of pawlickerr's, already
   carrying UniXNUPkg + DarwinBoot), built against upstream UniXNU fdf81ea; the image contains UniXNU.efi,
   UniXNUDxe.efi and DarwinBoot.efi. Native macOS build with Homebrew llvm/lld/nasm (installed for this).
   CI still builds cupid's firmware: the Qualcomm DXEs cannot go to GitHub, so the negroni firmware, payload and
   boot image are built on the Mac. Untested on the phone. Note: that Mu fork widens the kernel RAM window to
   7 GiB for iOSPlus10's xnu-8796; check it against this board's payload before the first boot.
3. **Platform seed**: set the `UNIXNU_UNIQUE_CHIP_ID` repository secret, then the payload and boot image build.
4. Display: **switched to iPadOS 27.0.1 (24A446, iPad17,3 / J820AP)** on 2026-11-27 (owner's choice) so UniXNU's
   GopFramebuffer applies. As on vermeer, the kernel does not link a display stack yet: AppleM2ScalerCSCDriver's
   reference to IOMobileFramebufferLegacy stays stubbed (prelink regression policy suspended in `[os_overrides]`)
   until the reference board's legacy-display binding (build-gop-legacy-display-27.py and its ABI fixtures) is
   imported and CONFIG_XNU_NATIVE_LEGACY_DISPLAY is enabled. Panel 1080x2412, splash `0xb8000000`.
   Touch: measured on the phone without root (2026-11-27, OxygenOS 15.0.0.1302): Linux driver `synaptics-s3908` at
   I2C bus 6 address `0x4b`, controller `/soc/990000.i2c` (QUPv3 serial engine at 0x990000), supplies rpmh LDO C3 and
   C6, pinctrl `f000000.pinctrl`, input `touchpanel` with 10 slots, X 0..5759, Y 0..12863 (5.33x the 1080x2412
   panel), direct-touch. The node exposes `trusted_touch_*` (Qualcomm trusted touch, the QUP can be handed to a
   secure VM). The reset/interrupt GPIOs and the soc device tree need root (/proc/device-tree/soc is denied).
   iOSPlus10 has no touch driver source, only docs; sheng's TouchProbe is a Novatek SPI controller. A negroni
   TouchComm-over-GENI-I2C driver is written from the protocol, not from the GPL Linux driver.
5. GPU: Adreno 730 (iOSPlus10's NativeAdreno / Metal2Vulkan work, written for xnu-8796).

Flash only with the owner present; test with `fastboot boot` first (dual boot, notes/DUALBOOT.md: Android stays on slot A;
iOS writes only `boot_b`, `vbmeta_b`, `vendor_boot_b`/`dtbo_b` if needed, and the new `ios` partition; never the unique partitions).
