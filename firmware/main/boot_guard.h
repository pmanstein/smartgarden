#pragma once
/* Crash-loop protection for devices without bootloader rollback.
 * boot_guard_check(): call right after NVS init. Counts consecutive boots that
 * followed a crash or watchdog reset; after BOOT_GUARD_MAX of them it switches
 * to the other OTA slot (e.g. the previous firmware) and restarts.
 * boot_guard_healthy(): call once the app has run stably. */
#define BOOT_GUARD_MAX 3

void boot_guard_check(void);
void boot_guard_healthy(void);
