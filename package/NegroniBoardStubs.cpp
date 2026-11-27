// SPDX-License-Identifier: BSD-2-Clause-Patent
// negroni: LegacyDisplayProbe.cpp (from UniXNU-sheng) starts sheng's tablet drivers through these non-weak hooks.
// None of those drivers exist for the OnePlus 10 Pro yet, so each hook starts nothing. Touch (Synaptics S3908),
// buttons, backlight and battery replace their stub here when a negroni driver lands.
#include <stdint.h>
void native_hid_input_probe(void) {}
void native_touch_probe(void) {}
void sheng_cpufreq_probe(void) {}
void sheng_gpu_power_probe(void) {}
void sheng_wifi_probe(void) {}
void sheng_adsp_probe(void) {}
void sheng_battery_probe(void) {}
void sheng_audio_probe(void) {}
void sheng_buttons_probe(void) {}
void sheng_backlight_probe(void) {}
extern "C" void sheng_dpu_probe(void) {}
// BootUiTraceProbe.c is not built: report that no matching thread was found.
extern "C" int boot_kthread_report_nth(const char *, unsigned, char *, unsigned, char *, unsigned) {return 1;}
