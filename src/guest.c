#include "guest.h"
#include "travel_runtime.h"
#include "flight.h"
#include "landing.h"
#include "noclip.h"
#include "items.h"
#include "ammo_guard.h"
#include "wallet.h"
#include "save_guard.h"
#include "travel_access.h"
#include "combat.h"
#include "free_camera.h"
#include "inventory.h"
#include "grass_drop.h"

struct Signature { uintptr_t address; unsigned count, features; uint32_t words[11]; };
#define HCM_PROFILE_CHECKS
#include "profile.h"

enum { READ = 1, WRITE = 2, EXECUTE = 4 };
extern char _start[];
extern char module_object[];
#define HCM_MODULE_SIZE 0x2D000ull
#define HCM_MAIN_DELTA 0x4F80000ull
#define MAIN_MOD0_WORD 0x3C4705Cu
#define MAIN_CODE_SIZE 0x3C47000ull
#define SDK_MOD0_WORD 0x87F01Cu
// Native PLUS (+) backpack hold pause (table entry #16, verified on live hardware).
static const uint32_t game_pause = 0xba597383;
uintptr_t main_base;
static Menu menu;
static const enum Support support[CHEAT_COUNT] = {
    VERIFIED, VERIFIED, VERIFIED, VERIFIED,
    VERIFIED, VERIFIED, VERIFIED, VERIFIED,
    VERIFIED, VERIFIED, VERIFIED, VERIFIED,
    [INCREASED_LUCK] = VERIFIED
};
uintptr_t combat_hook_resume;
static unsigned experimental = (1u << (TRAVEL + 1)) - 1;
static uintptr_t last_life, held_pause;
static bool held_native_pause;
static uint64_t pause_start_ms;
static unsigned pause_start_present;
static unsigned pause_verified_log;
static uint64_t opening_deadline;
static uint64_t last_link_ms;
static unsigned save_generation, active_save_generation;
static bool drained_buttons;
static unsigned observed_ammo[2];
static uint64_t next_ammo_check;
static uint64_t next_travel_access_check, next_inventory_check;
static bool camera_exit_latched, camera_input_draining;
static TravelAnchor camera_scene, combat_scene;

typedef struct {
    uintptr_t address, size;
    uint32_t state, attributes, permissions, ipc, devices, reserved;
} MemoryInfo;

static uint32_t query_memory_result(uintptr_t address, MemoryInfo *out, uint32_t *pageinfo) {
    register uintptr_t x0 __asm__("x0") = (uintptr_t)out;
    register uintptr_t x1 __asm__("x1") = 0;
    register uintptr_t x2 __asm__("x2") = address;
    __asm__ volatile("svc #6" : "+r"(x0), "+r"(x1), "+r"(x2) : : "memory", "x3", "x4", "x5", "x6", "x7", "x8", "x9", "x10", "x11", "x12", "x13", "x14", "x15", "x16", "x17", "x18");
    if (pageinfo) *pageinfo = x1;
    return x0;
}

static bool query_memory(uintptr_t address, MemoryInfo *out) {
    return query_memory_result(address, out, 0) == 0;
}

static uint32_t svc_create_thread(uint64_t *out, void *entry, void *arg, void *stack_top,
                                  int32_t priority, int32_t core) {
    register uintptr_t x0 __asm__("x0") = (uintptr_t)out;
    register uintptr_t x1 __asm__("x1") = (uintptr_t)entry;
    register uintptr_t x2 __asm__("x2") = (uintptr_t)arg;
    register uintptr_t x3 __asm__("x3") = (uintptr_t)stack_top;
    register uintptr_t x4 __asm__("x4") = (uintptr_t)priority;
    register uintptr_t x5 __asm__("x5") = (uintptr_t)core;
    __asm__ volatile("svc #8" : "+r"(x0), "+r"(x1), "+r"(x2), "+r"(x3), "+r"(x4), "+r"(x5) : : "memory", "x6", "x7", "x8", "x9", "x10", "x11", "x12", "x13", "x14", "x15", "x16", "x17", "x18");
    if (!x0) *out = x1;
    return x0;
}

static uint32_t svc_start_thread(uint64_t handle) {
    register uintptr_t x0 __asm__("x0") = handle;
    __asm__ volatile("svc #9" : "+r"(x0) :: "memory", "x1", "x2", "x3", "x4", "x5", "x6", "x7", "x8", "x9", "x10", "x11", "x12", "x13", "x14", "x15", "x16", "x17", "x18");
    return x0;
}

static void svc_sleep_ns(int64_t ns) {
    register uintptr_t x0 __asm__("x0") = (uintptr_t)ns;
    __asm__ volatile("svc #11" : "+r"(x0) :: "memory", "x1", "x2", "x3", "x4", "x5", "x6", "x7", "x8", "x9", "x10", "x11", "x12", "x13", "x14", "x15", "x16", "x17", "x18");
}

static uint32_t svc_get_thread_priority(int32_t *out, uint64_t handle) {
    register uintptr_t x0 __asm__("x0") = (uintptr_t)out;
    register uintptr_t x1 __asm__("x1") = handle;
    __asm__ volatile("svc #12" : "+r"(x0), "+r"(x1) : : "memory", "x2", "x3", "x4", "x5", "x6", "x7", "x8", "x9", "x10", "x11", "x12", "x13", "x14", "x15", "x16", "x17", "x18");
    return x0;
}

#define WORKER_STACK_SIZE 0x8000
static _Alignas(16) uint8_t worker_stack[WORKER_STACK_SIZE];
static unsigned worker_started;
static volatile uintptr_t g_scan_base;
static volatile unsigned pad_ticks;
extern volatile unsigned overlay_present_ticks;

static __attribute__((unused)) void pause_probe_run(void) {
    uintptr_t manager = pointer(game(0x84EB7E38));
    debug_hex("[hyrule] amask manager ", manager);
    if (!manager || !mapped(manager, 0x50, READ | WRITE)) return;
    static const unsigned char bits[5] = {15, 17, 21, 52, 77};
    volatile uint32_t *active = (volatile uint32_t *)(manager + 0x30);
    for (unsigned subset = 1; subset < 32; ++subset) {
        uint32_t m0 = 0, m1 = 0, m2 = 0;
        for (unsigned j = 0; j < 5; ++j) {
            if (!(subset & (1u << j))) continue;
            unsigned bit = bits[j];
            if (bit < 32) m0 |= 1u << bit;
            else if (bit < 64) m1 |= 1u << (bit - 32);
            else m2 |= 1u << (bit - 64);
        }
        debug_hex("[hyrule] amask begin ", subset);
        unsigned pb = pad_ticks, gb = overlay_present_ticks;
        active[0] = m0;
        active[1] = m1;
        active[2] = m2;
        active[3] = 0;
        svc_sleep_ns(240000000);
        unsigned pd = pad_ticks - pb, gd = overlay_present_ticks - gb;
        uint32_t a0 = active[0], a1 = active[1], a2 = active[2], a3 = active[3];
        active[0] = active[1] = active[2] = active[3] = 0;
        debug_hex("[hyrule] amask case ", subset);
        debug_hex("[hyrule] amask pad delta ", pd);
        debug_hex("[hyrule] amask gfx delta ", gd);
        debug_hex("[hyrule] amask active0 ", a0);
        debug_hex("[hyrule] amask active1 ", a1);
        debug_hex("[hyrule] amask active2 ", a2);
        debug_hex("[hyrule] amask active3 ", a3);
        svc_sleep_ns(180000000);
    }
    debug_log("[hyrule] amask probe done\n");
}

typedef struct {
    uint64_t sample, buttons;
    int32_t lx, ly, rx, ry;
    uint32_t attributes, padding;
} WorkerPad;


static void worker_main(void *arg) {
    (void)arg;
    debug_log("[hyrule] worker thread alive\n");
    unsigned cycles = 0;
    for (;;) {
        svc_sleep_ns(20000000);
        if (!cycles) debug_log("[hyrule] worker woke from sleep\n");
        graphics_retry();
        if (!cycles) debug_log("[hyrule] worker first retry returned\n");
        ++cycles;
#if HCM_DIAG || HCM_PM_WATCH
        static unsigned pause_hb_count;
        if (__atomic_load_n(&held_native_pause, __ATOMIC_ACQUIRE)) {
            if (!(cycles % 25) && pause_hb_count < 8) {
                ++pause_hb_count;
                debug_hex("[hyrule] pause hb pad ", (uintptr_t)pad_ticks);
                debug_hex("[hyrule] pause hb gfx ", (uintptr_t)overlay_present_ticks);
            }
        } else {
            pause_hb_count = 0;
        }
#endif

#if HCM_DIAG
        if (!(cycles % 250)) {
            debug_hex("[hyrule] worker heartbeat ", cycles);
            static int fs_diag;
            if (!fs_diag) {
                fs_diag = 1;
                // Deterministic probe: is mapped()/svcQueryMemory flaky in the worker context?
                {
                    uintptr_t probe_addr = (uintptr_t)&fs_diag;
                    for (int t = 0; t < 4; ++t) {
                        MemoryInfo mi;
                        int qrc = query_memory(probe_addr, &mi) ? 1 : 0;
                        debug_hex("[hyrule] qtest perm ", (uintptr_t)mi.permissions);
                        debug_hex("[hyrule] qtest addr ", (uintptr_t)mi.address);
                        debug_hex("[hyrule] qtest size ", (uintptr_t)mi.size);
                        debug_hex("[hyrule] qtest qrc ", (uintptr_t)qrc);
                        debug_hex("[hyrule] qtest mapped ", (uintptr_t)mapped(probe_addr, 8, READ));
                    }
                }
#if HCM_FS_PROBE
                typedef uintptr_t File;
                uint32_t (*mount)(const char *) = (void *)runtime_symbol("_ZN2nn2fs11MountSdCardEPKc");
                uint32_t (*mkdir)(const char *) = (void *)runtime_symbol("_ZN2nn2fs15CreateDirectoryEPKc");
                uint32_t (*create)(const char *, int64_t) = (void *)runtime_symbol("_ZN2nn2fs10CreateFileEPKcl");
                uint32_t (*openf)(File *, const char *, int) = (void *)runtime_symbol("_ZN2nn2fs8OpenFileEPNS0_10FileHandleEPKci");
                uint32_t (*writef)(File, int64_t, const void *, size_t, const uint32_t *) = (void *)runtime_symbol("_ZN2nn2fs9WriteFileENS0_10FileHandleElPKvmRKNS0_11WriteOptionE");
                uint32_t (*flushf)(File) = (void *)runtime_symbol("_ZN2nn2fs9FlushFileENS0_10FileHandleE");
                void (*closef)(File) = (void *)runtime_symbol("_ZN2nn2fs9CloseFileENS0_10FileHandleE");
                debug_hex("[hyrule] fs mount sym ", (uintptr_t)mount);
                debug_hex("[hyrule] fs create sym ", (uintptr_t)create);
                if (g_scan_base == 1 && mount && mkdir && create && openf && writef && flushf && closef) {
                    debug_hex("[hyrule] fs mount rc ", (uintptr_t)mount("hcm"));
                    mkdir("hcm:/Hyrule-Cheat-Menu");
                    const char *path = "hcm:/Hyrule-Cheat-Menu/fstest.txt";
                    create(path, 0);
                    File file = 0;
                    uint32_t orc = openf(&file, path, 2);
                    debug_hex("[hyrule] fs open rc ", (uintptr_t)orc);
                    if (!orc) {
                        const char *msg = "hcm fs write test ok\n";
                        uint32_t options = 1;
                        size_t mlen = 0;
                        while (msg[mlen]) ++mlen;
                        uint32_t wrc = writef(file, 0, msg, mlen, &options);
                        debug_hex("[hyrule] fs write rc ", (uintptr_t)wrc);
                        flushf(file);
                        closef(file);
                    }
                }
#endif
            }
            debug_hex("[hyrule] worker retry count ", (uintptr_t)retry_count_peek());
            uintptr_t cell = game(0x84CADDE8);
            uintptr_t slot = pointer(cell);
            debug_hex("[hyrule] worker slot0 target ", slot ? pointer(slot) : 0);
            static int pad_probe_note;
            if (!pad_probe_note) {
                pad_probe_note = 1;
                debug_log("[hyrule] worker game-pad probe disabled\n");
            }
        }
#endif
    }
}

static void worker_start(void) {
    if (worker_started) return;
    worker_started = 1;
    int32_t priority = 44;
    uint32_t rc = svc_get_thread_priority(&priority, 0xFFFF8001);
    debug_hex("[hyrule] worker priority query rc ", rc);
    debug_hex("[hyrule] worker priority ", (uintptr_t)priority);
    uint64_t handle = 0;
    rc = svc_create_thread(&handle, worker_main, 0, worker_stack + WORKER_STACK_SIZE, priority, -2);
    debug_hex("[hyrule] worker create rc ", rc);
    if (!rc) {
        rc = svc_start_thread(handle);
        debug_hex("[hyrule] worker start rc ", rc);
    }
}

bool mapped(uintptr_t address, size_t bytes, unsigned permissions) {
    MemoryInfo info;
    return address && query_memory(address, &info) && (info.permissions & permissions) == permissions &&
           address >= info.address && address - info.address <= info.size &&
           bytes <= info.size - (address - info.address);
}

void memory_diag(uintptr_t address, size_t bytes, unsigned permissions) {
#if HCM_DIAG
    MemoryInfo info = {0};
    uint32_t pageinfo = 0;
    uint32_t rc = address ? query_memory_result(address, &info, &pageinfo) : 0xffffffffu;
    bool perms_ok = !rc && (info.permissions & permissions) == permissions;
    bool start_ok = !rc && address >= info.address && address - info.address <= info.size;
    bool bytes_ok = start_ok && bytes <= info.size - (address - info.address);
    debug_hex("[hyrule] md addr ", address);
    debug_hex("[hyrule] md bytes ", (uintptr_t)bytes);
    debug_hex("[hyrule] md qrc ", (uintptr_t)rc);
    debug_hex("[hyrule] md pageinfo ", (uintptr_t)pageinfo);
    debug_hex("[hyrule] md base ", (uintptr_t)info.address);
    debug_hex("[hyrule] md size ", (uintptr_t)info.size);
    debug_hex("[hyrule] md state ", (uintptr_t)info.state);
    debug_hex("[hyrule] md attr ", (uintptr_t)info.attributes);
    debug_hex("[hyrule] md perm ", (uintptr_t)info.permissions);
    debug_hex("[hyrule] md ipcdev ", ((uintptr_t)info.ipc << 32) | info.devices);
    debug_hex("[hyrule] md checks ", (uintptr_t)(perms_ok | (start_ok << 1) | (bytes_ok << 2)));
#else
    (void)address;
    (void)bytes;
    (void)permissions;
#endif
}

static bool writable_range_debug(uintptr_t address, size_t bytes) {
    uintptr_t end = address + bytes;
    if (!address || end < address) return false;
    while (address < end) {
        MemoryInfo info;
        if (!query_memory(address, &info)) {
            debug_hex("[hyrule] bridge query failed at ", address);
            return false;
        }
        debug_hex("[hyrule] bridge check at ", address);
        debug_hex("[hyrule] bridge region ", info.address);
        debug_hex("[hyrule] bridge region size ", info.size);
        debug_hex("[hyrule] bridge region perm ", info.permissions);
        if ((info.permissions & (READ | WRITE)) != (READ | WRITE) || address < info.address ||
            address - info.address >= info.size) {
            debug_log("[hyrule] bridge region not writable\n");
            return false;
        }
        uintptr_t available = info.address + info.size - address;
        uintptr_t need = end - address;
        address += need < available ? need : available;
    }
    return true;
}

static uintptr_t module_symbol(uintptr_t base, const char *name) {
    static unsigned diag_stage;
    if (HCM_DIAG && (diag_stage & 0xffff) < 6 && !base) {
        debug_hex("[hyrule] msym arg0 global ", (uintptr_t)g_scan_base);
    }
    if (!base) base = g_scan_base;
    uint32_t mod_offset = *(const uint32_t *)(base + 4);
    int cond_big = mod_offset > 0x8000000;
    int cond_unmapped = 1;
    uint32_t magic_now = 0;
    int cond_magic = 1;
    if (!cond_big) {
        cond_unmapped = !mapped(base + mod_offset, 8, READ);
        if (!cond_unmapped) {
            magic_now = *(const uint32_t *)(base + mod_offset);
            cond_magic = magic_now != 0x30444f4d;
        }
    }
    if (cond_big || cond_unmapped || cond_magic) {
        if (HCM_DIAG && (diag_stage & 0xffff) < 6) {
            ++diag_stage;
            debug_hex("[hyrule] msym fail mod0 at ", base);
            debug_hex("[hyrule] msym cond_big ", (uintptr_t)cond_big);
            debug_hex("[hyrule] msym cond_unmapped ", (uintptr_t)cond_unmapped);
            debug_hex("[hyrule] msym cond_magic ", (uintptr_t)cond_magic);
            debug_hex("[hyrule] msym magic_now ", (uintptr_t)magic_now);
        }
        return 0;
    }
    uintptr_t dynamic = base + mod_offset + *(const int32_t *)(base + mod_offset + 4);
    uintptr_t strings = 0, symbols = 0;
    size_t string_bytes = 0, symbol_bytes = 0;
    for (unsigned i = 0; i < 128; ++i) {
        if (!mapped(dynamic + i * 16, 16, READ)) return 0;
        const uintptr_t *entry = (const uintptr_t *)(dynamic + i * 16);
        if (!entry[0]) break;
        if (entry[0] == 5) strings = base + entry[1];
        if (entry[0] == 6) symbols = base + entry[1];
        if (entry[0] == 10) string_bytes = entry[1];
        if (entry[0] == 11) symbol_bytes = entry[1];
    }
    if (!strings || !symbols || symbol_bytes != 24 || strings <= symbols ||
        strings - symbols > 65536 * 24 || !mapped(symbols, strings - symbols, READ) ||
        !mapped(strings, string_bytes, READ)) {
        if (HCM_DIAG && (diag_stage >> 16) < 6) {
            diag_stage += 0x10000;
            debug_hex("[hyrule] msym fail layout at ", base);
            debug_hex("[hyrule] msym strings ", (uintptr_t)strings);
            debug_hex("[hyrule] msym symbols ", (uintptr_t)symbols);
            debug_hex("[hyrule] msym strbytes ", (uintptr_t)string_bytes);
            debug_hex("[hyrule] msym symbytes ", (uintptr_t)symbol_bytes);
        }
        return 0;
    }
    size_t name_length = 0;
    while (name[name_length]) ++name_length;
    for (uintptr_t entry = symbols; entry + 24 <= strings; entry += 24) {
        uint32_t offset = *(const uint32_t *)entry;
        uintptr_t value = *(const uintptr_t *)(entry + 8);
        if (!value || offset >= string_bytes || name_length >= string_bytes - offset) continue;
        const char *candidate = (const char *)(strings + offset);
        size_t i = 0;
        while (i < name_length && candidate[i] == name[i]) ++i;
        if (i == name_length && !candidate[i] && mapped(base + value, 4, READ | EXECUTE))
            return base + value;
    }
    return 0;
}

uintptr_t runtime_symbol(const char *name) {
    static uintptr_t sdk_base;
    if (sdk_base) {
        uintptr_t resolved = sdk_fixed_symbol(sdk_base, name);
        return resolved ? resolved : module_symbol(sdk_base, name);
    }
    static int scan_diag;
    int diag = HCM_DIAG && !scan_diag;
    uintptr_t fixed = sdk_fixed_base(main_base);
    if (fixed && mapped(fixed, 8, READ | EXECUTE) && sdk_fixed_module(fixed, 0x87f000)) {
        sdk_base = fixed;
        uintptr_t resolved = sdk_fixed_symbol(fixed, name);
        if (resolved) return resolved;
        uintptr_t symbol = module_symbol(fixed, name);
        if (symbol) return symbol;
    }
    if (diag) debug_hex("[hyrule] scan main_base ", (uintptr_t)main_base);
    uintptr_t address = main_base ? main_base : (uintptr_t)&runtime_symbol;
    for (unsigned i = 0; i < 256; ++i) {
        MemoryInfo info;
        if (!query_memory(address, &info) || !info.size || info.address + info.size <= address) {
            if (diag) {
                debug_hex("[hyrule] scan up end i ", (uintptr_t)i);
                debug_hex("[hyrule] scan up end at ", address);
            }
            break;
        }
        if (info.permissions == (READ | EXECUTE) && info.size >= 8) {
            g_scan_base = info.address;
            uintptr_t symbol = 0;
            if (sdk_fixed_module(info.address, info.size)) {
                sdk_base = info.address;
                symbol = sdk_fixed_symbol(info.address, name);
            }
            if (!symbol) symbol = module_symbol(info.address, name);
            if (diag) {
                debug_hex("[hyrule] scan up rx ", (uintptr_t)info.address);
                debug_hex("[hyrule] scan up rxsize ", (uintptr_t)info.size);
                debug_hex("[hyrule] scan up result ", (uintptr_t)symbol);
            }
            if (symbol) { sdk_base = info.address; return symbol; }
        }
        address = info.address + info.size;
    }
    // The upward pass assumes Lichii's module order. On real NS2 hardware the
    // sdk module sits *below* main (sdk < HCM < main), so scan downward too.
    if (diag) scan_diag = 1;
    address = main_base ? main_base : (uintptr_t)&runtime_symbol;
    for (unsigned i = 0; i < 256; ++i) {
        if (address < 0x1000) break;
        MemoryInfo info;
        if (!query_memory(address - 1, &info) || !info.size) {
            if (diag) {
                debug_hex("[hyrule] scan dn end i ", (uintptr_t)i);
                debug_hex("[hyrule] scan dn end at ", address);
            }
            break;
        }
        if (info.permissions == (READ | EXECUTE) && info.size >= 8) {
            g_scan_base = info.address;
            uintptr_t symbol = 0;
            if (sdk_fixed_module(info.address, info.size)) {
                sdk_base = info.address;
                symbol = sdk_fixed_symbol(info.address, name);
            }
            if (!symbol) symbol = module_symbol(info.address, name);
            if (diag) {
                debug_hex("[hyrule] scan dn rx ", (uintptr_t)info.address);
                debug_hex("[hyrule] scan dn rxsize ", (uintptr_t)info.size);
                debug_hex("[hyrule] scan dn result ", (uintptr_t)symbol);
            }
            if (symbol) { sdk_base = info.address; return symbol; }
        }
        if (!info.address || info.address >= address) break;
        address = info.address;
    }
    return 0;
}

#define HCM_MEMLOG_MAGIC "HCMLOG1"
#define HCM_MEMLOG_TEXT_SIZE 262144

typedef struct {
    char magic[8];       // HCMLOG1\0
    uint32_t version;
    uint32_t write_pos;
    uint32_t dropped;
    uint32_t reserved;
    uintptr_t self;
    uintptr_t main_base;
    uintptr_t sdk_base;
    char text[HCM_MEMLOG_TEXT_SIZE];
} HcmMemoryLog;

static HcmMemoryLog g_hcm_memlog;

static void memlog_append(const char *text, size_t length) {
    if (!g_hcm_memlog.magic[0]) {
        for (unsigned i = 0; i < 8; ++i) g_hcm_memlog.magic[i] = HCM_MEMLOG_MAGIC[i];
        g_hcm_memlog.version = 1;
        g_hcm_memlog.self = (uintptr_t)&g_hcm_memlog;
    }
    uint32_t pos;
    uint32_t cur = __atomic_load_n(&g_hcm_memlog.write_pos, __ATOMIC_RELAXED);
    for (;;) {
        if (cur >= HCM_MEMLOG_TEXT_SIZE) {
            __atomic_fetch_add(&g_hcm_memlog.dropped, (uint32_t)length, __ATOMIC_RELAXED);
            return;
        }
        size_t room = HCM_MEMLOG_TEXT_SIZE - cur;
        uint32_t accepted = length > room ? (uint32_t)room : (uint32_t)length;
        uint32_t want = cur + accepted;
        if (__atomic_compare_exchange_n(&g_hcm_memlog.write_pos, &cur, want, true,
                                        __ATOMIC_RELAXED, __ATOMIC_RELAXED)) {
            pos = cur;
            if (accepted < length)
                __atomic_fetch_add(&g_hcm_memlog.dropped, (uint32_t)(length - accepted), __ATOMIC_RELAXED);
            length = accepted;
            break;
        }
    }
    for (size_t i = 0; i < length; ++i) g_hcm_memlog.text[pos + i] = text[i];
}

void debug_log(const char *text) {
    size_t length = 0;
    while (text[length]) ++length;
    memlog_append(text, length);
}

#define HOOK_FIRED(name) do { static int fired_; if (!fired_) { fired_ = 1; debug_log("[hyrule] hook fired: " name "\n"); } } while (0)

void debug_hex(const char *label, uintptr_t value) {
    char text[160];
    size_t at = 0;
    while (label[at] && at < 120) { text[at] = label[at]; ++at; }
    text[at++] = '0'; text[at++] = 'x';
    for (int shift = 60; shift >= 0; shift -= 4) {
        unsigned digit = (unsigned)((value >> shift) & 15);
        text[at++] = (char)(digit < 10 ? '0' + digit : 'a' + digit - 10);
    }
    text[at++] = '\n'; text[at] = 0;
    debug_log(text);
}

static void append_hex32(char *text, size_t *at, uint32_t value) {
    text[(*at)++] = '0'; text[(*at)++] = 'x';
    for (int shift = 28; shift >= 0; shift -= 4) {
        unsigned digit = (value >> shift) & 15;
        text[(*at)++] = (char)(digit < 10 ? '0' + digit : 'a' + digit - 10);
    }
}

static void append_decimal(char *text, size_t *at, unsigned value) {
    char digits[10];
    unsigned count = 0;
    do {
        digits[count++] = (char)('0' + value % 10);
        value /= 10;
    } while (value && count < sizeof(digits));
    while (count) text[(*at)++] = digits[--count];
}

#ifndef HCM_ORACLE
#define HCM_ORACLE 0
#endif

void hyrule_spin(void);
static __attribute__((unused)) void oracle_spin(void) {
    hyrule_spin();
}

#define ORACLE_POINT(n) do { if ((HCM_ORACLE) == (n)) oracle_spin(); } while (0)

uint64_t monotonic_ms(void) {
    uint64_t counter, frequency;
    __asm__ volatile("mrs %0, cntpct_el0\n mrs %1, cntfrq_el0" : "=r"(counter), "=r"(frequency));
    return frequency >= 1000 ? counter / (frequency / 1000) : 0;
}

static bool valid_main_base(uintptr_t base) {
    if (!base || !mapped(base, 8, READ | EXECUTE) ||
        *(const uint32_t *)(base + 4) != MAIN_MOD0_WORD) return false;
    uintptr_t mod0 = base + MAIN_MOD0_WORD;
    return mapped(mod0, 4, READ) && *(const uint32_t *)mod0 == 0x30444f4d;
}

static __attribute__((unused)) uintptr_t scan_rx_region(uintptr_t first, uintptr_t last, int direction) {
    first &= ~0xFFFull;
    last &= ~0xFFFull;
    if (direction > 0) {
        for (uintptr_t page = first; page <= last; page += 0x1000)
            if (valid_main_base(page)) return page;
    } else {
        for (uintptr_t page = first;; page -= 0x1000) {
            if (valid_main_base(page)) return page;
            if (page <= last) break;
        }
    }
    return 0;
}

static bool main_region_candidate(const MemoryInfo* info) {
    if (info->size != MAIN_CODE_SIZE || !(info->permissions & EXECUTE)) return false;
    // Native Switch 2 code may be execute-only. Its huge size is already a
    // strong module fingerprint; readable layouts still get the MOD0 check.
    if (!(info->permissions & READ)) return true;
    uintptr_t base = info->address;
    if (!mapped(base, 8, READ | EXECUTE)) return false;
    uint32_t mod0_offset = *(const uint32_t *)(base + 4);
    if (mod0_offset != MAIN_MOD0_WORD) return false;
    uintptr_t mod0 = base + mod0_offset;
    return mapped(mod0, 4, READ) && *(const uint32_t *)mod0 == 0x30444f4d;
}

static bool main_code_readable;

static uintptr_t scan_main_direction(uintptr_t origin, int direction) {
    const uintptr_t range = 0x20000000ull;
    uintptr_t cursor = origin & ~0xFFFull;
    for (unsigned regions = 0; regions < 256; ++regions) {
        if ((direction > 0 ? cursor - origin : origin - cursor) > range) {
            debug_log(direction > 0 ? "[hyrule] scan up stopped: range\n" : "[hyrule] scan down stopped: range\n");
            break;
        }
        MemoryInfo info;
        if (!query_memory(cursor, &info)) {
            debug_hex(direction > 0 ? "[hyrule] scan up query failed at " : "[hyrule] scan down query failed at ", cursor);
            break;
        }
        if (!info.size || info.address + info.size < info.address) {
            debug_hex(direction > 0 ? "[hyrule] scan up bad region at " : "[hyrule] scan down bad region at ", cursor);
            break;
        }
        if (regions < 24 || (info.permissions & EXECUTE) || info.size == MAIN_CODE_SIZE) {
            debug_hex(direction > 0 ? "[hyrule] scan up cursor " : "[hyrule] scan down cursor ", cursor);
            debug_hex("[hyrule] scan region ", info.address);
            debug_hex("[hyrule] scan size ", info.size);
            debug_hex("[hyrule] scan perm ", info.permissions);
        }
        if ((info.permissions & EXECUTE) && main_region_candidate(&info)) {
            main_code_readable = (info.permissions & READ) != 0;
            debug_hex("[hyrule] main candidate address ", info.address);
            debug_hex("[hyrule] main candidate size ", info.size);
            debug_hex("[hyrule] main candidate perm ", info.permissions);
            return info.address;
        }
        uintptr_t start = info.address, end = info.address + info.size;
        if (direction > 0) {
            if (end <= cursor) break;
            cursor = (end + 0xFFF) & ~0xFFFull;
        } else {
            if (!start) break;
            cursor = (start - 1) & ~0xFFFull;
        }
    }
    return 0;
}

static uintptr_t module_object_base(uintptr_t object) {
    if (!mapped(object, 0x38, READ)) return 0;
    uintptr_t old = *(const uintptr_t *)(object + 0x20);
    if (valid_main_base(old)) return old;
    return *(const uintptr_t *)(object + 0x28);
}

static uintptr_t scan_module_list_direction(unsigned slot) {
    if (!mapped((uintptr_t)module_object, 0x30, READ)) return 0;
    uintptr_t object = *(const uintptr_t *)(module_object + slot * 8);
    for (unsigned i = 0; object && i < 32; ++i) {
        uintptr_t base = module_object_base(object);
        if (valid_main_base(base)) return base;
        if (!mapped(object + slot * 8, 8, READ)) break;
        object = *(const uintptr_t *)(object + slot * 8);
    }
    return 0;
}

static uintptr_t find_main(void) {
    uintptr_t base = (uintptr_t)_start - HCM_MAIN_DELTA;
    if (valid_main_base(base)) return base;
    if ((base = scan_module_list_direction(0))) return base;
    if ((base = scan_module_list_direction(1))) return base;
    if ((base = scan_main_direction((uintptr_t)_start, -1))) return base;
    return scan_main_direction((uintptr_t)_start, 1);
}

static bool pause_active(uintptr_t manager) {
    const uint32_t *masks = (const uint32_t *)(manager + 0x30);
    return masks[0] || masks[1] || masks[2] || masks[3];
}

static const uint32_t *pause_entry(uintptr_t manager) {
    unsigned count = *(const unsigned *)manager;
    uintptr_t table = pointer(manager + 8);
    if (!count || count > 128 || !mapped(table, count * 0x20, READ)) return 0;
    for (unsigned i = 0; i < count; ++i) {
        const uint32_t *entry = (const uint32_t *)(table + i * 0x20 + 8);
        if (entry[0] == game_pause) return entry;
    }
    return 0;
}

static bool set_paused(uintptr_t manager, bool pause) {
    if (pause) {
        if (!manager) return false;
        const uint32_t *entry = pause_entry(manager);
        static int pause_diag;
        if (!pause_diag) {
            pause_diag = 1;
            debug_hex("[hyrule] pause manager ", (uintptr_t)manager);
            debug_hex("[hyrule] pause entry ", (uintptr_t)entry);
            if (manager) {
                debug_hex("[hyrule] pause count ", (uintptr_t)*(const unsigned *)manager);
                debug_hex("[hyrule] pause table ", (uintptr_t)pointer(manager + 8));
                uintptr_t table = pointer(manager + 8);
                unsigned count = *(const unsigned *)manager;
                if (table && count && count <= 128 && mapped(table, count * 0x20, READ)) {
                    for (unsigned off = 0; off < count * 0x20; off += 4) {
                        if (*(const uint32_t *)(table + off) == game_pause)
                            debug_hex("[hyrule] game_pause found at off ", (uintptr_t)off);
                    }
                    for (unsigned i = 0; i < count; ++i) {
                        const uint32_t *words = (const uint32_t *)(table + i * 0x20);
                        char line[160];
                        size_t at = 0;
                        static const char prefix[] = "[hyrule] pause tbl ";
                        while (prefix[at]) { line[at] = prefix[at]; ++at; }
                        append_decimal(line, &at, i);
                        line[at++] = ' ';
                        for (unsigned w = 0; w < 8; ++w) {
                            append_hex32(line, &at, words[w]);
                            line[at++] = w == 7 ? (char)10 : ' ';
                        }
                        line[at] = 0;
                        debug_log(line);
                    }
                } else {
                    debug_hex("[hyrule] pause table mapped ", (uintptr_t)(table && count && count <= 128 && mapped(table, count * 0x20, READ)));
                }
            }
            if (entry) {
                for (int i = 0; i < 6; ++i) debug_hex("[hyrule] pause entry[] ", (uintptr_t)entry[i]);
            }
        }
        unsigned reqrc = ((unsigned (*)(uint32_t))game(GAME_request_pause))(game_pause);
        debug_hex("[hyrule] pause request key ", (uintptr_t)game_pause);
        debug_hex("[hyrule] pause request rc ", (uintptr_t)reqrc);
#if HCM_DIAG || HCM_PM_WATCH
        debug_hex("[hyrule] pause start pad ", (uintptr_t)pad_ticks);
        debug_hex("[hyrule] pause start gfx ", (uintptr_t)overlay_present_ticks);
#endif
        if (!reqrc) return false;
        held_pause = manager;
        pause_start_ms = monotonic_ms();
        pause_start_present = overlay_present_ticks;
        pause_verified_log = 0;
        __atomic_store_n(&held_native_pause, true, __ATOMIC_RELEASE);
        debug_log("[hyrule] menu opened, native PLUS pause active\n");
    } else {
        if (held_pause && manager == held_pause && __atomic_load_n(&held_native_pause, __ATOMIC_ACQUIRE)) {
            unsigned relrc = ((unsigned (*)(uint32_t))game(GAME_release_pause))(game_pause);
            debug_hex("[hyrule] pause release rc ", (uintptr_t)relrc);
        }
        held_pause = 0;
        __atomic_store_n(&held_native_pause, false, __ATOMIC_RELEASE);
        debug_log("[hyrule] menu closed, native PLUS pause released\n");
    }
    return true;
}

static unsigned detect_system_language(void) {
    uint64_t (*get_lang)(void) = (void *)runtime_symbol("_ZN2nn2oe18GetDesiredLanguageEv");
    if (!get_lang) return LANG_EN;
    uint64_t code = get_lang();
    const char *s = (const char *)&code;
    if (s[0] == 'z' && s[1] == 'h' && s[2] == '-') {
        if (s[3] == 'C' && s[4] == 'N') return LANG_ZH_CN;
        if (s[3] == 'T' && s[4] == 'W') return LANG_ZH_TW;
        if (s[3] == 'H' && s[4] == 'a' && s[5] == 'n') {
            if (s[6] == 's') return LANG_ZH_CN;
            if (s[6] == 't') return LANG_ZH_TW;
        }
    }
    return LANG_EN;
}

static bool not_loading(uintptr_t data) {
    uint8_t loading = 1;
    return data && ((unsigned (*)(uintptr_t, uint8_t *, uint32_t))game(GAME_read_bool))(
               data, &loading, 0xef2b60c2) && !loading;
}

bool world_safe(void) {
    uintptr_t event = singleton(0x84C9E090), data = singleton(0x84C9E180);
    return event && !((unsigned (*)(uintptr_t, unsigned))game(GAME_event_running))(event, 0) &&
           not_loading(data);
}

unsigned save_epoch(void) {
    return __atomic_load_n(&save_generation, __ATOMIC_ACQUIRE);
}

#include "guest_resources.inc"

static bool plausible_user_pointer(uintptr_t address) {
    return address >= 0x10000 && address < (1ull << 39) && !(address & 7);
}

static bool is_link_life(uintptr_t life) {
    // Do not use svcQueryMemory in this hot hook: the first transitional invocation
    // can carry a null/invalid component, and low or unmapped addresses make the
    // query path unreliable here. Cheap shape checks reject the dangerous inputs
    // before any dereference, while preserving normal Link identification.
    if (!plausible_user_pointer(life)) return false;
    static int nonzero_log;
    if (!nonzero_log) {
        nonzero_log = 1;
        debug_hex("[hyrule] life plausible arg ", life);
    }
    uintptr_t physics = pointer(life + 0x18);
    if (!plausible_user_pointer(physics) || pointer(physics) != game(0x84B45E18)) return false;
    uintptr_t components = pointer(physics + 0x270);
    if (!plausible_user_pointer(components)) return false;
    uintptr_t movement = pointer(components + 0x320);
    if (!plausible_user_pointer(movement) || pointer(movement + 0x18) != physics) return false;
    uintptr_t player = movement - 0x1d50;
    if (!plausible_user_pointer(player) || pointer(player) != game(0x84B6C460)) return false;
    uintptr_t name = pointer(player + 0x10);
    if (!plausible_user_pointer(name)) return false;
    const char *a = (const char *)(name + 0x58);
    return a[0] == 'P' && a[1] == 'l' && a[2] == 'a' && a[3] == 'y' &&
           a[4] == 'e' && a[5] == 'r' && a[6] == 0;
}

static void life_update(uintptr_t life, uintptr_t update_context) {
    HOOK_FIRED("life_update");
    unsigned generation = save_epoch();
    if (is_link_life(life) && generation == save_epoch()) {
        static bool reported;
        if (!__atomic_exchange_n(&reported, true, __ATOMIC_RELAXED))
            debug_log("[hyrule] Link life component identified\n");
        __atomic_store_n(&last_life, life, __ATOMIC_RELAXED);
        __atomic_store_n(&last_link_ms, monotonic_ms(), __ATOMIC_RELEASE);
        uintptr_t guard = __atomic_load_n((uintptr_t *)game(LIFE_SLOT), __ATOMIC_ACQUIRE);
        if (guard && pointer(life + 0x1c10) + 8 == guard &&
            generation == __atomic_load_n(&life_generation, __ATOMIC_RELAXED))
            refill_life(life, generation);
        if (generation != save_epoch())
            __atomic_store_n(&last_link_ms, 0, __ATOMIC_RELEASE);
    }
    ((void (*)(uintptr_t, uintptr_t))game(ORIGINAL_life_update))(life, update_context);
}

static void reset_for_save(void) {
    // Invalidate in-flight native getters/jobs before clearing their publications.
    unsigned generation = __atomic_add_fetch(&save_generation, 1, __ATOMIC_ACQ_REL);
    wallet_reset();
    combat_reset();
    free_camera_reset();
    inventory_reset();
    ammo_set_owner(0, generation);
    clear_life_guard();
    __atomic_store_n(&magic_owner, 0, __ATOMIC_RELEASE);
    __atomic_store_n(&speed_owner, 0, __ATOMIC_RELEASE);
    __atomic_store_n(&last_link_ms, 0, __ATOMIC_RELEASE);
    __atomic_store_n(&last_life, 0, __ATOMIC_RELEASE);
}

static void save_load(uintptr_t command) {
    HOOK_FIRED("save_load");
    reset_for_save();
    ((void (*)(uintptr_t))game(ORIGINAL_save_load))(command);
}

static void save_ready(uintptr_t command) {
    reset_for_save();
    ((void (*)(uintptr_t))game(ORIGINAL_save_ready))(command);
}

static void save_from_game_over(uintptr_t command) {
    reset_for_save();
    ((void (*)(uintptr_t))game(ORIGINAL_save_from_game_over))(command);
}

static bool capture_feature_scene(TravelAnchor *anchor, uintptr_t data, unsigned generation) {
    anchor->valid = false;
    const char *name = 0;
    if (!data || !((unsigned (*)(uintptr_t, const char **, uint32_t))game(GAME_read_text))(
            data, &name, 0x1d6189da) || !mapped((uintptr_t)name, sizeof anchor->scene, READ)) return false;
    unsigned i = 0;
    while (name[i] && i + 1 < sizeof anchor->scene) { anchor->scene[i] = name[i]; ++i; }
    anchor->scene[i] = 0;
    anchor->valid = i && !name[i] && generation == save_epoch();
    return anchor->valid;
}

typedef struct {
    uint64_t sample, buttons;
    int32_t lx, ly, rx, ry;
    uint32_t attributes, padding;
} Pad;

_Static_assert(sizeof(Pad) == 0x28, "Npad ABI");

static int pad_read(uintptr_t original, Pad *states, int count, const uint32_t *id) {
    ++pad_ticks;
    int result = ((int (*)(Pad *, int, const uint32_t *))game(original))(states, count, id);
    HOOK_FIRED("pad");
    graphics_retry();
    // This title is single player. Use player one, with handheld as the fallback.
    static bool primary;
    bool connected = result > 0 && (states[0].attributes & 1);
    if (*id == 0) primary = connected;
    else if (*id != 0x20 || primary) return result;
    uint64_t now = monotonic_ms();
    unsigned generation = __atomic_load_n(&save_generation, __ATOMIC_ACQUIRE);
    uintptr_t manager = pointer(game(0x84EB7E38));
    if (generation != active_save_generation) {
        if (held_pause) set_paused(manager, false);
        overlay_end_capture();
        opening_deadline = 0;
        menu_reset(&menu);
        travel_reset();
        flight_reset();
        noclip_reset();
        observed_ammo[0] = observed_ammo[1] = 0;
        next_ammo_check = 0;
        next_travel_access_check = next_inventory_check = 0;
        camera_exit_latched = camera_input_draining = false;
        camera_scene.valid = combat_scene.valid = false;
        active_save_generation = generation;
    }
    uint64_t last_seen = __atomic_load_n(&last_link_ms, __ATOMIC_ACQUIRE);
    bool was_open = menu.open;
    if ((experimental & (1u << TRAVEL)) && !travel_healthy()) {
        experimental &= ~((1u << TRAVEL) | (1u << FLY) | (1u << FLIGHT_SPEED) | (1u << NOCLIP));
        menu.enabled &= ~((1u << FLY) | (1u << NOCLIP));
        flight_reset();
        noclip_reset();
    }
    // Boot/save transitions are the crashing window on NS2. Until life_update
    // has identified Link in the new save generation, do not call back into
    // native world/event getters or follow pause-manager objects from this hook.
    static uint64_t first_link_ms;
    if (!last_seen) {
        first_link_ms = 0;
        static int waiting_link_log;
        if (!waiting_link_log) {
            waiting_link_log = 1;
            debug_log("[hyrule] pad native gate: waiting for Link life\n");
        }
        return result;
    }
    if (!first_link_ms) {
        first_link_ms = now;
        debug_hex("[hyrule] pad native gate: Link seen ", now);
        return result;
    }
    if (now - first_link_ms < 2000)
        return result;
    static int settle_log;
    if (!settle_log) {
        settle_log = 1;
        debug_hex("[hyrule] pad native gate opened after ms ", now - first_link_ms);
    }
    bool world_ready = world_safe();
    bool safe = world_ready && !travel_busy();
    bool gameplay_paused = manager && pause_active(manager);
    bool recent_link = last_seen && now - last_seen < 450;
#ifdef HCM_ITEMS_DIAG
    static bool recent_diag_state;
    static unsigned recent_diag_count;
    if (recent_link != recent_diag_state && recent_diag_count < 30) {
        ++recent_diag_count;
        recent_diag_state = recent_link;
        debug_hex("[hyrule] link recent state ", (uintptr_t)recent_link);
        debug_hex("[hyrule] link recent age ", last_seen ? now - last_seen : 0);
    }
#endif
    uintptr_t live = __atomic_load_n(&last_life, __ATOMIC_RELAXED);
    bool identified = (recent_link || held_pause) && is_link_life(live);
    uintptr_t actor = identified ? pointer(live + 0x18) : 0;
    static int pm_latch;
    if (identified) pm_latch = 1;
    int pm_gate = pm_latch;
    static uint32_t pm_seen[4];
    static uint32_t pm_refs[64];
    static int pm_init;
    if ((HCM_DIAG || HCM_PM_WATCH) && pm_gate && manager && mapped(manager, 0x50, READ)) {
        uint32_t mw[4];
        mw[0] = *(const uint32_t *)(manager + 0x30);
        mw[1] = *(const uint32_t *)(manager + 0x34);
        mw[2] = *(const uint32_t *)(manager + 0x38);
        mw[3] = *(const uint32_t *)(manager + 0x3c);
        if (!pm_init || mw[0] != pm_seen[0] || mw[1] != pm_seen[1] || mw[2] != pm_seen[2] || mw[3] != pm_seen[3]) {
            char line[128];
            size_t at = 0;
            static const char prefix[] = "[hyrule] pm mask ";
            while (prefix[at]) { line[at] = prefix[at]; ++at; }
            for (unsigned w = 0; w < 4; ++w) {
                append_hex32(line, &at, mw[w]);
                line[at++] = w == 3 ? (char)10 : ' ';
            }
            line[at] = 0;
            debug_log(line);
            pm_seen[0] = mw[0]; pm_seen[1] = mw[1]; pm_seen[2] = mw[2]; pm_seen[3] = mw[3];
        }
        unsigned pcount = *(const unsigned *)manager;
        uintptr_t ptable = pointer(manager + 8);
        if (ptable && pcount && pcount <= 64 && mapped(ptable, pcount * 0x20, READ)) {
            int refs_changed = !pm_init;
            if (!refs_changed) {
                for (unsigned i = 0; i < pcount; ++i) {
                    if (*(const uint32_t *)(ptable + i * 0x20 + 0x1c) != pm_refs[i]) { refs_changed = 1; break; }
                }
            }
            if (refs_changed) {
                for (unsigned i = 0; i < pcount; ++i) {
                    uint32_t rc = *(const uint32_t *)(ptable + i * 0x20 + 0x1c);
                    if (!pm_init || rc != pm_refs[i]) {
                        char line[128];
                        size_t at = 0;
                        static const char prefix[] = "[hyrule] pm ref ";
                        while (prefix[at]) { line[at] = prefix[at]; ++at; }
                        append_decimal(line, &at, i);
                        line[at++] = ' ';
                        append_hex32(line, &at, *(const uint32_t *)(ptable + i * 0x20 + 8));
                        line[at++] = ' ';
                        append_hex32(line, &at, rc);
                        line[at++] = (char)10;
                        line[at] = 0;
                        debug_log(line);
                    }
                    pm_refs[i] = rc;
                }
            }
        }
        pm_init = 1;
    }

    if (__atomic_load_n(&held_native_pause, __ATOMIC_ACQUIRE)) {
        unsigned cur_gfx = overlay_present_ticks;
        if (!pause_verified_log && cur_gfx != pause_start_present) {
            pause_verified_log = 1;
#if HCM_DIAG || HCM_PM_WATCH
            debug_hex("[hyrule] native pause verified gfx+ ", (uintptr_t)(cur_gfx - pause_start_present));
#endif
        } else if (cur_gfx == pause_start_present && now - pause_start_ms >= 1500) {
            debug_log("[hyrule] native pause watchdog: present stalled, releasing\n");
            set_paused(manager, false);
            overlay_end_capture();
            menu.open = false;
            menu.alpha = 0;
            gameplay_paused = manager && pause_active(manager);
        }
    }
    // Link's life job can sleep while camera controls leave Link idle. A camera
    // already owned by this save/scene keeps its independently checked Link;
    // resource and inventory identification retain the original heartbeat gate.
    bool camera_context = free_camera_active() && safe && travel_same_scene(&camera_scene);
    uintptr_t camera_actor = actor;
    if (!camera_actor && camera_context && mapped(live, 0x1c20, READ) && is_link_life(live))
        camera_actor = pointer(live + 0x18);
    bool can_open = (recent_link || (camera_context && camera_actor)) && safe && !noclip_busy() &&
                    manager && !gameplay_paused && overlay_ready();
    if (actor && world_ready && !menu.preferences_loaded) {
        menu_initialize(&menu);
        bool loaded_sd = storage_load(&menu.preferences) && menu.preferences.generation > 0;
        if (!loaded_sd) menu.preferences.language = detect_system_language();
        menu.flight_speed = menu.preferences.flight_speed;
        menu.age = !((unsigned (*)(uintptr_t))game(GAME_child_link))(actor);
        menu.preferences_loaded = true;
    }
    uintptr_t pouch = pointer(game(0x84E98E28));
    uintptr_t data = singleton(0x84C9E180);
    // Read existing membership and the guard's quest condition without grants.
    // Both the pouch getter and live quest-order layout must be verified.
    if (safe && (recent_link || held_pause) && pouch &&
        (experimental & (1u << ITEMS)) && (experimental & (1u << TRAVEL))) {
        if (now >= next_travel_access_check) {
            destination_set_gerudo_access(gerudo_admission(pouch, data, active_save_generation));
            next_travel_access_check = now + 80;
        }
    } else {
        destination_set_gerudo_access(false);
        next_travel_access_check = 0;
    }
    int magic = 0, magic_cap = 0;
    bool magic_unlocked = (experimental & (1u << MAGIC)) && safe && (recent_link || held_pause) &&
                          magic_levels(pouch, data, &magic, &magic_cap, generation);
    unsigned available = magic_unlocked ? experimental : experimental & ~(1u << MAGIC);
    bool flight_ready = (experimental & (1u << TRAVEL)) &&
                        flight_available(&menu, actor, safe);
    if (!flight_ready) available &= ~((1u << FLY) | (1u << FLIGHT_SPEED));
    if (!(experimental & (1u << NOCLIP)) || !noclip_available(&menu, actor, safe))
        available &= ~(1u << NOCLIP);
    if (!(experimental & (1u << FREE_CAMERA)) || !safe || !camera_actor ||
        !free_camera_available(generation, gameplay_paused || menu.open || held_pause))
        available &= ~(1u << FREE_CAMERA);
    if (inventory_busy()) {
        enum InventoryResult acknowledged = inventory_poll(pouch, actor, generation);
        if (acknowledged != INV_PENDING) {
            menu.notice = inventory_result_text(acknowledged);
            menu.item_edit_index = INVENTORY_COUNT;
            next_inventory_check = 0;
        }
    }
    if ((experimental & (1u << INVENTORY)) && safe && identified && pouch &&
        !menu.item_prompt && !menu.item_request && now >= next_inventory_check) {
        inventory_read(pouch, actor, generation, &menu.inventory);
        next_inventory_check = now + 80;
    }
    if (!safe || !identified || !menu.inventory.valid) available &= ~(1u << INVENTORY);
    if (inventory_busy()) available &= ~((1u << INVENTORY) | (1u << TRAVEL) | (1u << ITEMS));
    // Native availability getters may have entered a save load. The following
    // menu and movement operations must keep the original invocation's epoch.
    if (generation != save_epoch()) return result;
    uint32_t buttons = connected ? (uint32_t)states[0].buttons : 0;
    static uint32_t prev_buttons_log;
    if (HCM_DIAG && buttons != prev_buttons_log) {
        prev_buttons_log = buttons;
        if (buttons) debug_hex("[hyrule] pad buttons ", buttons);
    }
    // Emergency exit is handled before menu routing, including when the menu is closed.
    if ((menu.enabled & (1u << FREE_CAMERA)) && (buttons & (R3 | BACK)) == (R3 | BACK)) {
        menu.enabled &= ~(1u << FREE_CAMERA);
        free_camera_reset();
        camera_exit_latched = true;
        menu.notice = "Free Camera OFF. Native camera restored.";
    }
    if (camera_exit_latched) {
        if (!(buttons & (R3 | BACK))) camera_exit_latched = false;
        else buttons &= ~(R3 | BACK);
    }
    if ((buttons & R3) && !(menu.previous & R3) && !can_open && !held_pause) {
        if (!recent_link) debug_log("[hyrule] R3 blocked: Link life unavailable\n");
        if (!safe) debug_log("[hyrule] R3 blocked: world unsafe\n");
        if (!manager || pause_active(manager)) debug_log("[hyrule] R3 blocked: pause manager busy\n");
        if (!overlay_ready()) debug_log("[hyrule] R3 blocked: UI target unavailable\n");
    }
    {
        static int open_logged;
        if (HCM_DIAG && (buttons & R3) && !(menu.previous & R3)) {
            debug_hex("[hyrule] R3 edge can_open ", (uintptr_t)can_open);
            debug_hex("[hyrule] R3 edge overlay_ready ", (uintptr_t)overlay_ready());
        }
        if (menu.open && !open_logged) { open_logged = 1; debug_log("[hyrule] menu opened\n"); }
        if (!menu.open) open_logged = 0;
    }
    menu_input(&menu, now, connected, buttons, can_open || held_pause, available, support);
    {
        static int open_logged2;
        if (HCM_DIAG && menu.open && !open_logged2) { open_logged2 = 1; debug_log("[hyrule] menu open after input\n"); }
        if (!menu.open) open_logged2 = 0;
    }
    grass_luck_publish(generation, (available & menu.enabled & (1u << INCREASED_LUCK)) != 0);
    if (menu.item_request) {
        menu.item_request = false;
        enum InventoryResult changed = inventory_apply(pouch, actor, generation, &menu.inventory,
            menu.item_prompt_index, menu.item_action, menu.item_prompt_quantity, true,
            (menu.enabled & (1u << ITEMS)) != 0);
        menu.notice = inventory_result_text(changed);
        menu.item_edit_index = INVENTORY_COUNT;
        inventory_read(pouch, actor, generation, &menu.inventory);
        next_inventory_check = now + 80;
        if (inventory_busy()) available &= ~((1u << INVENTORY) | (1u << TRAVEL) | (1u << ITEMS));
    }
    // Safety recovery may reopen the menu after the previous input poll's
    // capture branch. Capture every unpaused opening, including that path.
    if (menu.open && !held_pause && !opening_deadline) {
        overlay_begin_capture();
        opening_deadline = now + 450;
    }
    bool captured = opening_deadline && overlay_captured();
    if (opening_deadline && (!menu.open || now >= opening_deadline || captured)) {
        if (menu.open) {
            int sprc = 0;
            if (captured && can_open) sprc = set_paused(manager, true);
            static unsigned close_eval_diag;
            if (close_eval_diag < 12) {
                ++close_eval_diag;
                debug_hex("[hyrule] close eval captured ", (uintptr_t)captured);
                debug_hex("[hyrule] close eval can_open ", (uintptr_t)can_open);
                debug_hex("[hyrule] close eval set_paused ", (uintptr_t)sprc);
            }
            if (!captured || !can_open || !sprc) menu.open = false;
        }
        if (!menu.open) overlay_end_capture();
        opening_deadline = 0;
    }
    if (held_pause && !menu.open && !menu.alpha) {
        set_paused(manager, false);
        overlay_end_capture();
    }
    // Re-read after releasing our pause so flight triggers remain consumed on
    // the very first resumed frame, while stock paused menus keep their inputs.
    gameplay_paused = manager && pause_active(manager);
    if (generation != save_epoch()) return result;
    FreeCameraInput camera_input = {0};
    if (connected) camera_input = (FreeCameraInput){states[0].lx, states[0].ly,
        states[0].rx, states[0].ry, buttons};
    bool camera_requested = (menu.enabled & (1u << FREE_CAMERA)) != 0;
    if (camera_requested && !free_camera_active() && !capture_feature_scene(&camera_scene, data, generation))
        available &= ~(1u << FREE_CAMERA);
    bool camera_allowed = (available & (1u << FREE_CAMERA)) && safe &&
        travel_same_scene(&camera_scene) && !menu.travel_request &&
        !noclip_busy() && connected && !camera_exit_latched;
    bool camera_active = free_camera_update(camera_requested, camera_actor, generation, camera_allowed,
        gameplay_paused || menu.open || menu.alpha || held_pause, &camera_input);
    if (camera_requested && !camera_active) {
        menu.enabled &= ~(1u << FREE_CAMERA);
        menu.notice = "Free Camera stopped for a safe native transition.";
    }
    if (camera_active || camera_requested) camera_input_draining = true;
    bool combat_requested = (menu.enabled & (1u << ONE_HIT)) || menu.damage;
    if (!combat_requested) combat_scene.valid = false;
    else if (actor && safe && !travel_same_scene(&combat_scene))
        capture_feature_scene(&combat_scene, data, generation);
    uintptr_t combat_actor = actor;
    if (!combat_actor && combat_requested && safe && travel_same_scene(&combat_scene) &&
        mapped(live, 0x1c20, READ) && is_link_life(live)) combat_actor = pointer(live + 0x18);
    combat_publish(combat_actor, generation, (available & menu.enabled & (1u << ONE_HIT)) != 0,
        available & (1u << DAMAGE) ? menu.damage : 0,
        safe && combat_actor && travel_same_scene(&combat_scene) &&
        !menu.open && !gameplay_paused && !menu.travel_request);
    if (experimental & (1u << NOCLIP)) noclip_update(&menu, actor, safe, generation);
    if (experimental & (1u << FLY))
        flight_update(&menu, actor, safe, gameplay_paused || noclip_busy(), connected && !camera_active && !camera_input_draining ? states[0].lx : 0,
                      connected && !camera_active && !camera_input_draining ? states[0].ly : 0,
                      camera_active || camera_input_draining ? 0 : buttons, generation);
    // A movement getter can begin a load while queuing native recovery.
    if (generation != save_epoch()) return result;
    travel_update(&menu, actor, world_ready, held_pause != 0, experimental & (1u << TRAVEL));
    if (was_open && !menu.open && menu.preferences_dirty) {
        // Keep failed writes pending so the next menu close retries them.
        menu.preferences_dirty = !storage_save(&menu.preferences);
    }
    uint64_t native_buttons = connected ? states[0].buttons : 0;
    bool cancel_save = save_guard_filter(data, native_buttons) != native_buttons;
    if (cancel_save) menu.notice = "Save held during movement, travel or item update.";
    overlay_publish(&menu, available, 0);

    bool wallet_enabled = (available & menu.enabled & (1u << RUPEES)) != 0;
    bool wallet_loaded = wallet_enabled && !travel_busy() && (world_ready || not_loading(data));
    wallet_update(pouch, data, active_save_generation, wallet_enabled,
                  safe && identified, wallet_loaded);
    if (generation == save_epoch() && safe && (recent_link || held_pause)) {
        uintptr_t life = __atomic_load_n(&last_life, __ATOMIC_RELAXED);
        bool apply_speed = menu.speed && (available & (1u << SPEED)) && !menu.open &&
                           !camera_active && !camera_input_draining &&
                           !(menu.enabled & (1u << FLY)) &&
                           manager && !pause_active(manager);
        bool check_items = (available & (1u << ITEMS)) && now >= next_ammo_check;
        bool protect_items = (available & menu.enabled & (1u << ITEMS)) != 0;
        bool need_life = apply_speed || check_items || protect_items ||
                         (menu.enabled & ((1u << GOD) | (1u << MAGIC)));
#ifdef HCM_ITEMS_DIAG
        bool life_mapped = need_life && mapped(life, 0x1c20, READ);
#endif
        bool life_shape = need_life && is_link_life(life);
        bool valid_life = need_life && life_shape;
#ifdef HCM_ITEMS_DIAG
        static unsigned life_diag;
        bool life_diag_wanted = (menu.enabled & ((1u << GOD) | (1u << ITEMS) | (1u << MAGIC))) != 0;
        if (life_diag_wanted && life_diag < 4) {
            ++life_diag;
            debug_hex("[hyrule] life diag life ", life);
            debug_hex("[hyrule] life diag recent/held ", (uintptr_t)(recent_link * 2 + (held_pause != 0)));
            debug_hex("[hyrule] life diag mapped ", (uintptr_t)life_mapped);
            debug_hex("[hyrule] life diag shape ", (uintptr_t)life_shape);
            debug_hex("[hyrule] life diag valid ", (uintptr_t)valid_life);
            MemoryInfo mi = {0};
            bool qok = life && query_memory(life, &mi);
            debug_hex("[hyrule] life diag qok ", (uintptr_t)qok);
            debug_hex("[hyrule] life diag qperm ", (uintptr_t)mi.permissions);
            debug_hex("[hyrule] life diag qbase ", (uintptr_t)mi.address);
            debug_hex("[hyrule] life diag qsize ", (uintptr_t)mi.size);
            if (valid_life) {
                uintptr_t current = pointer(life + 0x1c10);
                uintptr_t maximum = pointer(life + 0x1c18);
                debug_hex("[hyrule] life diag current ", current);
                debug_hex("[hyrule] life diag maximum ", maximum);
                if (plausible_user_pointer(current)) debug_hex("[hyrule] life diag health ", (uintptr_t)*(const unsigned *)(current + 8));
                if (plausible_user_pointer(maximum)) debug_hex("[hyrule] life diag capacity ", (uintptr_t)*(const unsigned *)(maximum + 8));
            }
        }
#endif
        uintptr_t actor = valid_life ? pointer(life + 0x18) : 0;
        ammo_set_owner(protect_items ? actor : 0, active_save_generation);
        publish_speed(apply_speed && actor && !(actor & 3) ? actor | menu.speed : 0, generation);
        if (check_items && valid_life) {
            items_update(pouch, actor, observed_ammo, (menu.enabled & (1u << ITEMS)) != 0,
                         active_save_generation);
            next_ammo_check = now + 80;
        }
        if (valid_life && magic_unlocked && (menu.enabled & (1u << MAGIC)))
            fill_magic(life, pouch, data, magic, magic_cap, generation);
        else __atomic_store_n(&magic_owner, 0, __ATOMIC_RELEASE);
        if (valid_life && (menu.enabled & (1u << GOD))) {
            uintptr_t current = pointer(life + 0x1c10);
            publish_life_guard(current, generation);
            if (held_pause) refill_life(life, generation);
        } else clear_life_guard();
    } else {
        ammo_set_owner(0, active_save_generation);
        clear_life_guard();
        __atomic_store_n(&magic_owner, 0, __ATOMIC_RELEASE);
        __atomic_store_n(&speed_owner, 0, __ATOMIC_RELEASE);
    }

    if (camera_input_draining && !camera_active && !camera_exit_latched && !buttons &&
        (!connected || (states[0].lx >= -4915 && states[0].lx <= 4915 &&
                        states[0].ly >= -4915 && states[0].ly <= 4915 &&
                        states[0].rx >= -4915 && states[0].rx <= 4915 &&
                        states[0].ry >= -4915 && states[0].ry <= 4915)))
        camera_input_draining = false;
    bool suppress = was_open || menu.open || menu.alpha || held_pause || noclip_busy() ||
                    camera_active || camera_exit_latched || camera_input_draining;
    if (suppress) drained_buttons = true;
    if (!suppress && drained_buttons && !buttons) drained_buttons = false;
    for (int i = 0; i < result && i < count && i < 16; ++i) {
        if (cancel_save && (states[i].buttons & CONFIRM))
            states[i].buttons = (states[i].buttons & ~(uint64_t)CONFIRM) | BACK;
        if ((menu.enabled & (1u << FLY)) && !gameplay_paused) {
            states[i].buttons &= ~((uint64_t)(1u << 8) | (1u << 9));
            states[i].lx = states[i].ly = 0;
        }
        if (suppress || drained_buttons) {
            states[i].buttons = 0;
            states[i].lx = states[i].ly = states[i].rx = states[i].ry = 0;
        }
    }
    return result;
}

static int pad_dual(Pad *s, int n, const uint32_t *id) { return pad_read(0x83C627F0, s, n, id); }
static int pad_full(Pad *s, int n, const uint32_t *id) { return pad_read(0x83C62800, s, n, id); }
static int pad_left(Pad *s, int n, const uint32_t *id) { return pad_read(0x83C62810, s, n, id); }
static int pad_right(Pad *s, int n, const uint32_t *id) { return pad_read(0x83C62820, s, n, id); }
static int pad_handheld(Pad *s, int n, const uint32_t *id) { return pad_read(0x83C62830, s, n, id); }

static unsigned autosave_gate(uintptr_t manager, unsigned reason, uintptr_t context) {
    if (travel_holds_saves() || flight_holds_saves() || noclip_holds_saves() || inventory_busy()) return 0;
    return ((unsigned (*)(uintptr_t, unsigned, uintptr_t))game(ORIGINAL_autosave_gate))(
        manager, reason, context);
}

void hyrule_init(void) {
    debug_log("[hyrule] init entered\n");
    debug_hex("[hyrule] hcm self ", (uintptr_t)_start);
    if (!(main_base = find_main())) {
        debug_log("[hyrule] unsupported main layout\n");
        return;
    }
    ORACLE_POINT(1);
    debug_hex("[hyrule] main base ", main_base);
    debug_hex("[hyrule] main readable ", main_code_readable);
    g_hcm_memlog.main_base = main_base;
    if (main_code_readable) {
    for (unsigned i = 0; i < sizeof signatures / sizeof *signatures; ++i) {
        const struct Signature *s = &signatures[i];
        const uint32_t *words = (const uint32_t *)game(s->address);
        for (unsigned j = 0; j < s->count; ++j) {
            if (words[j] != s->words[j]) {
                if (!s->features) {
                    debug_log("[hyrule] core signature mismatch; hooks inactive\n");
                    return;
                }
                experimental &= ~s->features;
                debug_log("[hyrule] cheat signature mismatch; affected row disabled\n");
                break;
            }
        }
    }
    } else {
        debug_log("[hyrule] execute-only main; offline-patched profile accepted\n");
    }
#ifdef HCM_CORE_ONLY
    experimental = 0;
    debug_hex("[hyrule] core-only experimental ", (uintptr_t)experimental);
#endif
    ORACLE_POINT(2);
    if (!(experimental & (1u << TRAVEL)))
        experimental &= ~((1u << FLY) | (1u << FLIGHT_SPEED) | (1u << NOCLIP));
    debug_hex("[hyrule] bridge table start ", game(TABLE));
    debug_hex("[hyrule] bridge table bytes ", LIFE_SLOT - TABLE + 8);
    if (!writable_range_debug(game(TABLE), LIFE_SLOT - TABLE + 8)) {
        debug_hex("[hyrule] bridge table not writable at ", game(TABLE));
        return;
    }
    ORACLE_POINT(3);
    for (uintptr_t slot = TABLE; slot <= LIFE_SLOT; slot += 8) {
        if (pointer(game(slot))) {
            debug_log("[hyrule] bridge table occupied; hooks inactive\n");
            return;
        }
    }
    ORACLE_POINT(4);
    #define INSTALL(name) __atomic_store_n((uintptr_t *)game(SLOT_##name), (uintptr_t)&name, __ATOMIC_RELEASE)
#ifndef HCM_NO_GRAPHICS_HOOK
    INSTALL(graphics_load);
#endif
#ifndef HCM_NO_SAVE_HOOKS
    INSTALL(save_load);
    INSTALL(save_ready);
    INSTALL(save_from_game_over);
#endif
#ifndef HCM_NO_LIFE_HOOK
    INSTALL(life_update);
#endif
    if (experimental & ((1u << ONE_HIT) | (1u << DAMAGE))) {
        combat_hook_resume = game(ORIGINAL_combat_hook);
        INSTALL(combat_hook);
    }
    if (experimental & (1u << FREE_CAMERA)) {
        free_camera_init();
        INSTALL(free_camera_hook);
    }
    if (experimental & (1u << INCREASED_LUCK)) INSTALL(grass_drop);
    if (experimental & ((1u << TRAVEL) | (1u << INVENTORY))) INSTALL(autosave_gate);
    if (experimental & (1u << FLY)) {
        INSTALL(flight_step); INSTALL(flight_job); INSTALL(flight_fall_damage);
    }
    if (experimental & (1u << NOCLIP)) INSTALL(noclip_move);
    if (experimental & (1u << MAGIC)) INSTALL(consume_magic);
    if (experimental & (1u << ITEMS)) { INSTALL(ammo_use); INSTALL(ammo_nut_use); }
    if (experimental & (1u << SPEED)) {
        INSTALL(ground_motion);
        INSTALL(swim_motion);
        INSTALL(climb_motion);
    }
#ifndef HCM_NO_PAD_HOOKS
    INSTALL(pad_dual);
    INSTALL(pad_full);
    INSTALL(pad_left);
    INSTALL(pad_right);
    INSTALL(pad_handheld);
#endif
    ORACLE_POINT(5);
    debug_log("[hyrule] 1.1.1 signatures matched; controller and renderer hooks armed\n");
    worker_start();
}
