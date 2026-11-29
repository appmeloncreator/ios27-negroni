> [!WARNING]
> **Work in progress: this port does not fully boot yet.**
>
> iPadOS 27 on the OnePlus 10 Pro currently reaches launchd. Build failures,
> boot loops and kernel panics are expected while the port is unfinished.

# UniXNU negroni: iPadOS 27 on the OnePlus 10 Pro

> **Fork notice:** this repository is a fork of
> [lengcece/UniXNU-cupid](https://github.com/lengcece/UniXNU-cupid), the
> Xiaomi 12 (`cupid`) iOS 27 port. It has been retargeted to a different phone.
> The two phones share the SM8450 SoC, and the shared SoC work comes from
> [obaosp/UniXNU-sm8450-common](https://github.com/obaosp/UniXNU-sm8450-common).
> The original commit history is kept.

This is a bring-up of **iPadOS 27.0.1 (24A446, arm64e)** on the **OnePlus 10 Pro**
(`negroni`, model NE2215, Qualcomm **SM8450**, 8 GB RAM), built on
[UniXNU](https://github.com/UniXNU/UniXNU).

It is a **dual boot**: Android stays on slot A, and iPadOS boots from slot B
with its own `ios` GPT partition carved out of `userdata`. `notes/DUALBOOT.md`
describes the layout.

## Boot chain

ABL → slop shim → Mu-Silicium negroni UEFI (8 GB memory map) → UniXNU menu →
DarwinBoot → XNU.

## Status

| Stage | State |
| --- | --- |
| UEFI firmware, kernel boot | working |
| UFS storage + root mount from `ios` | working (SMMU stream takeover) |
| launchd / Ignition | reached; currently fixing AppleImage4 (SoftwareAES) |
| Display | GOP framebuffer console |
| Touch, GPU, buttons, backlight, battery, Wi-Fi | planned |

`notes/NEGRONI-STATUS.md` has the detailed log.

## Building

The kernel builds on CI (`.github/workflows/macos.yml`, macOS runner). A local
build needs Xcode with the iphoneos SDK. The UEFI firmware, phone backups and
all Apple-derived binaries (kernelcache, payload, root image) are **never
committed**. CI artifacts are kept for one day and deleted right after use.

## Credits

- [lengcece/UniXNU-cupid](https://github.com/lengcece/UniXNU-cupid): the repository this was forked from
- [UniXNU](https://github.com/UniXNU/UniXNU) and [UniXNU-sm8450-common](https://github.com/obaosp/UniXNU-sm8450-common)
- [qusno1/UniXNU-vermeer](https://github.com/qusno1/UniXNU-vermeer): iPadOS 27 profile and root policies
- UniXNU-sheng and Allenwdk/UniXNU-uke: the iPadOS 27 bring-up and SoftwareAES integration
- [akshaynexus/iOSPlus10](https://github.com/akshaynexus/iOSPlus10) and Mu-Silicium: negroni UEFI

Released under the BSD-2-Clause-Patent License.
