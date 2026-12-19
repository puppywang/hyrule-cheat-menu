#pragma once

#include "menu.h"
#include <stddef.h>

#ifndef HCM_DIAG
#define HCM_DIAG 0
#endif

#ifndef HCM_FS_PROBE
#define HCM_FS_PROBE 0
#endif

#ifndef HCM_PM_WATCH
#define HCM_PM_WATCH 0
#endif

#define GAME_BASE 0x80020000ull
extern uintptr_t main_base;

static inline uintptr_t game(uintptr_t analysis_address) {
    return main_base + analysis_address - GAME_BASE;
}

static inline uintptr_t pointer(uintptr_t address) {
    return *(const uintptr_t *)address;
}

static inline uintptr_t singleton(uintptr_t address) {
    uintptr_t slot = pointer(game(address));
    return slot ? pointer(slot) : 0;
}

void debug_log(const char *text);
void debug_hex(const char *label, uintptr_t value);
bool mapped(uintptr_t address, size_t bytes, unsigned permissions);
void memory_diag(uintptr_t address, size_t bytes, unsigned permissions);
bool world_safe(void);
unsigned save_epoch(void);
uint64_t monotonic_ms(void);
uintptr_t runtime_symbol(const char *name);
uintptr_t sdk_fixed_base(uintptr_t main);
int sdk_fixed_module(uintptr_t base, size_t size);
uintptr_t sdk_fixed_symbol(uintptr_t base, const char *name);

typedef void *(*Lookup)(void *, const char *);
void graphics_load(void *device, Lookup lookup);
void graphics_retry(void);
unsigned retry_count_peek(void);
bool overlay_ready(void);
void overlay_begin_capture(void);
bool overlay_captured(void);
void overlay_end_capture(void);
void overlay_publish(const Menu *menu, unsigned available, unsigned experimental);
