#include <stddef.h>
#include <stdint.h>

#define SDK_MAIN_DELTA 0x6eb2000
#define SDK_TEXT_SIZE 0x87f000
#define SDK_MOD0_WORD 0x87f01c

uintptr_t sdk_fixed_base(uintptr_t main) {
    return main ? main + SDK_MAIN_DELTA : 0;
}

int sdk_fixed_module(uintptr_t base, size_t size) {
    return base && size == SDK_TEXT_SIZE && *(const uint32_t *)(base + 4) == SDK_MOD0_WORD;
}

static uint32_t name_hash(const char *name) {
    uint32_t hash = 2166136261u;
    while (*name) hash = (hash ^ (unsigned char)*name++) * 16777619u;
    return hash;
}

uintptr_t sdk_fixed_symbol(uintptr_t base, const char *name) {
    if (!base || !name) return 0;
    uint32_t offset;
    switch (name_hash(name)) {
    case 0x53a8e01e: offset = 0x10f0c0; break;
    case 0x45c266c8: offset = 0x10f520; break;
    case 0x98169081: offset = 0xc84a0; break;
    case 0xfd87d113: offset = 0xc8310; break;
    case 0x59762696: offset = 0xc8320; break;
    case 0x399ccefb: offset = 0xc94b0; break;
    case 0x9636e23d: offset = 0xc7d50; break;
    case 0x12bc04d3: offset = 0xc7860; break;
    case 0xb0be15d4: offset = 0xc7a70; break;
    case 0x6030ac5b: offset = 0xc7ba0; break;
    case 0x1fba8001: offset = 0xc76d0; break;
    case 0x00fad4e6: offset = 0x16a200; break;
    default: return 0;
    }
    return base + offset;
}
