// SPDX-License-Identifier: BSD-2-Clause-Patent
// negroni: LegacyDisplayProbe.cpp and NativeLegacyDisplay.cpp (from UniXNU-sheng / GopFramebuffer) call sheng's
// tablet drivers and the Adreno GPU through C-linkage hooks. None of those exist for the OnePlus 10 Pro yet, and a
// static kernel link resolves even weak_import references, so each hook is defined here, doing nothing.
// The definitions are strong: weak ones that are also weak-imported stay in the kernel as <weak-def-coalesce>
// chained-fixup imports, which XnuPrelink refuses ("Chained fixup imports are not supported").
// A real negroni driver (touch: Synaptics S3908 on GENI I2C 0x990000) replaces its stub by defining the symbol.
#include <stdint.h>
#define NEGRONI_STUB
extern "C" {
NEGRONI_STUB void native_hid_input_probe(void) {}
NEGRONI_STUB void native_touch_probe(void) {}
NEGRONI_STUB void sheng_adsp_probe(void) {}
NEGRONI_STUB void sheng_audio_probe(void) {}
NEGRONI_STUB void sheng_backlight_probe(void) {}
NEGRONI_STUB void sheng_battery_probe(void) {}
NEGRONI_STUB void sheng_bluetooth_probe(void) {}
NEGRONI_STUB void sheng_board_clock_probe(void) {}
NEGRONI_STUB void sheng_buttons_probe(void) {}
NEGRONI_STUB void sheng_cpufreq_probe(void) {}
NEGRONI_STUB void sheng_dpu_probe(void) {}
NEGRONI_STUB void sheng_ethernet_probe(void) {}
NEGRONI_STUB void sheng_gpu_pool_probe(void) {}
NEGRONI_STUB void sheng_gpu_power_probe(void) {}
NEGRONI_STUB void sheng_keyboard_probe(void) {}
NEGRONI_STUB void sheng_sleep_probe(void) {}
NEGRONI_STUB void sheng_software_aes_probe(void) {}
NEGRONI_STUB void sheng_thermal_level_probe(void) {}
NEGRONI_STUB void sheng_thermal_probe(void) {}
NEGRONI_STUB void sheng_usb_probe(void) {}
NEGRONI_STUB void sheng_video_probe(void) {}
NEGRONI_STUB void sheng_wifi_probe(void) {}
// No GPU: no fences ever complete, and the GPU trace is off.
NEGRONI_STUB bool native_adreno_fences(uint32_t *, uint32_t *) {return false;}
NEGRONI_STUB bool native_adreno_fences_detail(uint32_t *, uint32_t *, uint32_t *) {return false;}
NEGRONI_STUB int native_gpu_trace_enabled(void) {return 0;}
NEGRONI_STUB void native_gpu_trace_record(uint32_t, uint32_t, const uint64_t *, uint32_t) {}
// Rejection-report layout of the swap request: zeros mean "unknown".
extern const unsigned native_legacy_request_layout[6];
NEGRONI_STUB const unsigned native_legacy_request_layout[6] = {0, 0, 0, 0, 0, 0};
// zzzz-negroni-ipados27-bringup.patch marks bsd_init's stages with sheng's BootLog.c checkpoints; that file is not built here.
// (boot_log_round and sheng_boot_watchdog_policy, its other two weak imports, already come from the storage runtime's BootLog defaults.)
NEGRONI_STUB void boot_log_checkpoint(const char *) {}
// BootUiTraceProbe.c is not built: report that no matching thread was found.
NEGRONI_STUB int boot_kthread_report_nth(const char *, unsigned, char *, unsigned, char *, unsigned) {return 1;}
}
