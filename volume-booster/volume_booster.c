#ifndef VB_UNIT_TEST
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <limits.h>

#define VOL_CAP              200.0f
#define BOOSTED_FLOOR        199.9f
#define MAX_BOOSTS           512
#define MAX_SOURCE_GAIN      32.0f
#define FALLBACK_SOURCE_GAIN 5.0f

typedef struct {
    uint64_t user_id;
    uint8_t is_stream;
    float amplitude; /* slider percentage in (200.0, 1000.0] */
} BoostEntry;

static BoostEntry g_boosts[MAX_BOOSTS];
static size_t g_boost_len = 0;

static float perc_to_source_gain(float perc, int mix_unlocked) {
    if (!isfinite(perc) || perc <= VOL_CAP) return 1.0f;
    if (perc > 1000.0f) perc = 1000.0f;
    float db_above_200 = (perc <= 400.0f)
        ? ((perc - 200.0f) * 0.06f)            /* +6 dB / 100% (exact Vencord) */
        : (12.0f + (perc - 400.0f) * 0.03f);   /* +3 dB / 100% from 400%..1000% */
    float gain = powf(10.0f, db_above_200 / 20.0f);
    float cap = mix_unlocked ? MAX_SOURCE_GAIN : FALLBACK_SOURCE_GAIN;
    if (!isfinite(gain) || gain < 1.0f) gain = 1.0f;
    if (gain > cap) gain = cap;
    return gain;
}

static uint64_t parse_user_str(const uint8_t* ptr, size_t len) {
    if (!ptr || len == 0 || len > 20) return 0;
    uint64_t v = 0;
    for (size_t i = 0; i < len; i++) {
        uint8_t c = ptr[i];
        if (c < '0' || c > '9') return 0;
        uint64_t d = (uint64_t)(c - '0');
        if (v > (UINT64_MAX - d) / 10ULL) return 0;
        v = v * 10ULL + d;
    }
    return v;
}

static float get_boost_locked(uint64_t uid, uint8_t is_stream) {
    uint8_t st = is_stream ? 1 : 0;
    for (size_t i = 0; i < g_boost_len; i++) {
        if (g_boosts[i].user_id == uid && g_boosts[i].is_stream == st) {
            return g_boosts[i].amplitude;
        }
    }
    return 0.0f;
}

static bool set_boost_locked(uint64_t uid, uint8_t is_stream, float amp) {
    uint8_t st = is_stream ? 1 : 0;
    if (amp > VOL_CAP) {
        for (size_t i = 0; i < g_boost_len; i++) {
            if (g_boosts[i].user_id == uid && g_boosts[i].is_stream == st) {
                if (fabsf(g_boosts[i].amplitude - amp) < 0.05f) return false;
                g_boosts[i].amplitude = amp;
                return true;
            }
        }
        size_t idx = (g_boost_len < MAX_BOOSTS) ? g_boost_len++ : (MAX_BOOSTS - 1);
        g_boosts[idx].user_id = uid;
        g_boosts[idx].is_stream = st;
        g_boosts[idx].amplitude = amp;
        return true;
    } else {
        for (size_t i = 0; i < g_boost_len; i++) {
            if (g_boosts[i].user_id == uid && g_boosts[i].is_stream == st) {
                if (i + 1 < g_boost_len) {
                    memmove(&g_boosts[i], &g_boosts[i + 1], (g_boost_len - i - 1) * sizeof(BoostEntry));
                }
                g_boost_len--;
                return true;
            }
        }
        return false;
    }
}

static void count_boosts_locked(size_t* out_users, size_t* out_streams) {
    size_t u = 0, s = 0;
    for (size_t i = 0; i < g_boost_len; i++) {
        if (g_boosts[i].is_stream) s++;
        else u++;
    }
    if (out_users) *out_users = u;
    if (out_streams) *out_streams = s;
}

static size_t serialize_boosts_buf(char* out, size_t cap) {
    if (!out || cap < 3) return 0;
    size_t pos = 0;
    out[pos++] = '{';
    for (size_t i = 0; i < g_boost_len; i++) {
        char item[64];
        int n;
        if (g_boosts[i].is_stream) {
            n = snprintf(item, sizeof(item), "%s\"s:%llu\":%.2f",
                         i > 0 ? "," : "",
                         (unsigned long long)g_boosts[i].user_id,
                         (double)g_boosts[i].amplitude);
        } else {
            n = snprintf(item, sizeof(item), "%s\"%llu\":%.2f",
                         i > 0 ? "," : "",
                         (unsigned long long)g_boosts[i].user_id,
                         (double)g_boosts[i].amplitude);
        }
        if (n <= 0 || (size_t)n >= sizeof(item)) continue;
        if (pos + (size_t)n + 2 > cap) break;
        memcpy(out + pos, item, (size_t)n);
        pos += (size_t)n;
    }
    out[pos++] = '}';
    out[pos] = '\0';
    return pos;
}

static void deserialize_boosts_buf(const char* buf) {
    g_boost_len = 0;
    if (!buf) return;
    const char* p = buf;
    while (*p && g_boost_len < MAX_BOOSTS) {
        const char* q1 = strchr(p, '"');
        if (!q1) break;
        q1++;
        const char* q2 = strchr(q1, '"');
        if (!q2) break;
        char idbuf[32];
        size_t idlen = (size_t)(q2 - q1);
        const char* col = strchr(q2 + 1, ':');
        if (!col) break;
        char* end = NULL;
        float amp = (float)strtod(col + 1, &end);
        if (end && end != col + 1) {
            p = end;
        } else {
            p = col + 1;
            continue;
        }
        if (idlen == 0 || idlen >= sizeof(idbuf)) continue;
        memcpy(idbuf, q1, idlen);
        idbuf[idlen] = '\0';

        uint8_t is_stream = 0;
        const char* num = idbuf;
        if ((idbuf[0] == 's' || idbuf[0] == 'S') && idbuf[1] == ':') {
            is_stream = 1;
            num = idbuf + 2;
        }
        size_t nlen = strlen(num);
        uint64_t uid = parse_user_str((const uint8_t*)num, nlen);
        if (uid >= (1ULL << 40) && isfinite(amp) && amp > VOL_CAP && amp <= 1000.0f) {
            set_boost_locked(uid, is_stream, amp);
        }
    }
}

#ifndef VB_UNIT_TEST

typedef void (*SunbirdReply)(void* slot, const uint8_t* bytes, size_t len);
typedef void (*SunbirdDrawCb)(uintptr_t renderer, int32_t entering);

typedef struct SunbirdApi {
    uint32_t version;
    uintptr_t context;
    void (*log)(uintptr_t context, uint32_t level, const uint8_t* text, size_t len);
    int32_t (*hook)(uintptr_t context, void* target, void* detour, void** original);
    int32_t (*unhook)(uintptr_t context, void* target);
    int32_t (*query)(uintptr_t context, const uint8_t* what, size_t len, SunbirdReply reply, void* slot);
    int32_t (*observe_draw)(uintptr_t context, SunbirdDrawCb cb);
    void (*redraw)(uintptr_t context);
    const void* (*index)(uintptr_t context);
    int32_t (*cached)(uintptr_t context, const uint8_t* name, size_t len, SunbirdReply reply, void* slot);
    int32_t (*cache)(uintptr_t context, const uint8_t* name, size_t len, const uint8_t* value, size_t value_len);
    int32_t (*keep_frames)(uintptr_t context, int32_t on);
    void (*present_again)(uintptr_t context, int32_t pace_with_display);
    int32_t (*backdrop)(uintptr_t context, int32_t drawing, const uint8_t* reason, size_t len);
} SunbirdApi;

typedef void* (*SliderNewFn)(void* sret, float min_v, float max_v, float val);
typedef float (*GetVolFn)(uintptr_t store, uint64_t user);
typedef void  (*SetVolFn)(uintptr_t store, uintptr_t flag, uint64_t user, float amplitude);
typedef float (*PercToAmpFn)(float perc);
typedef void  (*ConnectUserFn)(uintptr_t self, const uint8_t* ptr, size_t len,
                               uintptr_t ssrc, uintptr_t video_ptr, uintptr_t videos_len,
                               uintptr_t flag, float volume);
typedef void  (*ConnValueFn)(uintptr_t self, const uint8_t* ptr, size_t len, float val);

/* Discord.exe (2.0.36116.0) */
#define MENU_RVA             0x058D6820ULL
#define BUILDER_START_RVA    0x0574BBA7ULL
#define BUILDER_END_RVA      0x0574BD97ULL
#define SLIDER_RVA           0x096BB3F0ULL
#define GET_RVA              0x0C581F20ULL
#define GET_STREAM_VOL_RVA   0x0C583210ULL
#define SET_RVA              0x0C5842A0ULL
#define SET_STREAM_VOL_RVA   0x0C585CE0ULL
#define PERC_TO_AMP_RVA      0x08F08C8CULL
#define CONN_USER_RVA        0x0EFB52B0ULL
#define CONN_VOL_RVA         0x0EFB5790ULL
#define CONN_GAIN_RVA        0x0EFB5F60ULL

/* discord_media_core.dll */
#define MEDIA_CONN_USER_RVA  0x005AB750ULL
#define MEDIA_CONN_VOL_RVA   0x005AC1B0ULL
#define MEDIA_CONN_GAIN_RVA  0x005AE390ULL

/* 10.0f clamp sites (minss opcode 0x5D at +10 -> movss opcode 0x10) */
#define MEDIA_SRC_CLAMP_RVA  0x0131A06CULL
#define MEDIA_MIX_CLAMP1_RVA 0x013261DEULL
#define MEDIA_MIX_CLAMP2_RVA 0x0132B00CULL

static const uint8_t g_sig_src_clamp[16] = {
    0xF3,0x0F,0x10,0x05,0x78,0x37,0x0C,0x02,0xF3,0x0F,0x5D,0xC2,0xF3,0x0F,0x11,0x81
};
static const uint8_t g_sig_mix_clamp1[16] = {
    0xF3,0x0F,0x10,0x05,0x06,0x76,0x0B,0x02,0xF3,0x0F,0x5D,0xC1,0x0F,0x29,0x85,0x90
};
static const uint8_t g_sig_mix_clamp2[16] = {
    0xF3,0x0F,0x10,0x35,0xD8,0x27,0x0B,0x02,0xF3,0x0F,0x5D,0xF1,0x49,0x8B,0xBA,0x20
};

static SunbirdApi g_api;
static volatile LONG g_live = 0;
static SRWLOCK g_lock = SRWLOCK_INIT;

static int g_cfg_enabled = 1;
static int g_cfg_boost_streams = 1;
static float g_cfg_multiplier = 5.0f;
static int g_cap_toggle = 0;

static char g_storage_path[MAX_PATH] = {0};
static char g_last_diag[128] = "none";

static uintptr_t g_base = 0;
static size_t g_img_size = 0;
static uintptr_t g_builder_start = 0;
static uintptr_t g_builder_end = 0;

/* Referenced from naked menu_shim via RIP-relative addressing */
__attribute__((used)) void* g_orig_menu = NULL;
__attribute__((used)) volatile LONG g_item_get_kind = 0;    /* 0=none, 1=user, 2=stream */
__attribute__((used)) volatile LONG g_item_slider_kind = 0; /* 0=none, 1=user, 2=stream */
__attribute__((used)) volatile LONG g_slider_value_bits = 0;

static SliderNewFn g_orig_slider = NULL;
static GetVolFn g_orig_get = NULL;
static GetVolFn g_orig_get_stream = NULL;
static SetVolFn g_orig_set = NULL;
static SetVolFn g_orig_set_stream = NULL;
static PercToAmpFn g_orig_perc_to_amp = NULL;
static ConnectUserFn g_orig_connect = NULL;
static ConnValueFn g_orig_conn_vol = NULL;
static ConnValueFn g_conn_gain = NULL;

static ConnectUserFn g_orig_media_connect = NULL;
static ConnValueFn g_orig_media_vol = NULL;
static ConnValueFn g_media_gain = NULL;
static uintptr_t g_media_base = 0;
static size_t g_media_img_size = 0;
static volatile LONG g_media_hooked = 0;
static volatile LONG g_media_init_busy = 0;
static volatile LONG g_mix_patched = 0;

static void sb_log(uint32_t level, const char* msg) {
    if (g_api.log && msg) g_api.log(g_api.context, level, (const uint8_t*)msg, strlen(msg));
}

typedef struct {
    char buf[MAX_PATH];
    size_t len;
} QueryBuf;

static void on_home_reply(void* slot, const uint8_t* bytes, size_t len) {
    QueryBuf* qb = (QueryBuf*)slot;
    if (!qb || !bytes || len == 0) return;
    size_t n = len < sizeof(qb->buf) - 1 ? len : sizeof(qb->buf) - 1;
    memcpy(qb->buf, bytes, n);
    qb->buf[n] = '\0';
    qb->len = n;
}

static bool check_sig_n(uintptr_t base, size_t img_size, uintptr_t rva, const uint8_t* sig, size_t slen) {
    if (rva + slen > img_size) return false;
    return memcmp((const void*)(base + rva), sig, slen) == 0;
}

static bool check_sig16(uintptr_t addr, const uint8_t sig[16]) {
    if (addr < g_base) return false;
    return check_sig_n(g_base, g_img_size, addr - g_base, sig, 16);
}

static bool resolve_image(void) {
    HMODULE mod = GetModuleHandleW(NULL);
    if (!mod) return false;
    g_base = (uintptr_t)mod;
    const IMAGE_DOS_HEADER* dos = (const IMAGE_DOS_HEADER*)g_base;
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return false;
    const IMAGE_NT_HEADERS64* nt = (const IMAGE_NT_HEADERS64*)(g_base + (uintptr_t)dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) return false;
    g_img_size = (size_t)nt->OptionalHeader.SizeOfImage;
    return g_img_size > 0x100000;
}

static void init_storage_path(void) {
    g_storage_path[0] = '\0';
    if (!g_api.query) return;
    QueryBuf qb;
    memset(&qb, 0, sizeof(qb));
    if (g_api.query(g_api.context, (const uint8_t*)"home", 4, on_home_reply, &qb) == 0 && qb.len > 0) {
        char dir[MAX_PATH];
        snprintf(dir, sizeof(dir), "%s\\storage", qb.buf);
        CreateDirectoryA(dir, NULL);
        snprintf(g_storage_path, sizeof(g_storage_path), "%s\\volume-booster-users.json", dir);
    }
}

static void save_boosts_locked(void) {
    if (g_storage_path[0] == '\0') return;
    char* buf = (char*)malloc(32768);
    if (!buf) return;
    size_t n = serialize_boosts_buf(buf, 32768);
    FILE* f = fopen(g_storage_path, "wb");
    if (f) {
        if (n > 0) fwrite(buf, 1, n, f);
        fclose(f);
    }
    free(buf);
}

static void load_boosts_locked(void) {
    g_boost_len = 0;
    if (g_storage_path[0] == '\0') return;
    FILE* f = fopen(g_storage_path, "rb");
    if (!f) return;
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (sz <= 0 || sz > 65536) { fclose(f); return; }
    char* buf = (char*)malloc((size_t)sz + 1);
    if (!buf) { fclose(f); return; }
    size_t rd = fread(buf, 1, (size_t)sz, f);
    fclose(f);
    buf[rd] = '\0';
    deserialize_boosts_buf(buf);
    free(buf);
}

/*
 * Win64 menu item builder args:
 *   rcx = sret, rdx = user_id (u64), r8b = is_stream (0 = User Volume, 1 = Stream Volume)
 * Mark g_item_get_kind & g_item_slider_kind = 1 for User Volume, 2 for Stream Volume,
 * clear g_slider_value_bits, and tail-jump directly to g_orig_menu preserving all stack args.
 */
__attribute__((naked)) static void menu_shim(void) {
    __asm__(
        "movl %r8d, %r10d\n\t"
        "andl $1, %r10d\n\t"
        "addl $1, %r10d\n\t"
        "movl %r10d, g_item_get_kind(%rip)\n\t"
        "movl %r10d, g_item_slider_kind(%rip)\n\t"
        "movl $0, g_slider_value_bits(%rip)\n\t"
        "jmp *g_orig_menu(%rip)"
    );
}

static void* slider_detour(void* sret, float min_v, float max_v, float val) {
    uintptr_t ra = (uintptr_t)__builtin_return_address(0);
    if (InterlockedCompareExchange(&g_live, 0, 0) != 0 &&
        ra >= g_builder_start && ra < g_builder_end) {
        LONG kind = InterlockedExchange(&g_item_slider_kind, 0);
        if ((kind == 1 || kind == 2) && fabsf(max_v - VOL_CAP) < 0.01f) {
            AcquireSRWLockShared(&g_lock);
            int en = g_cfg_enabled;
            int streams = g_cfg_boost_streams;
            float mult = g_cfg_multiplier;
            ReleaseSRWLockShared(&g_lock);
            int active = en && (mult > 1.0f) && (kind == 1 || streams);
            LONG bits = InterlockedExchange(&g_slider_value_bits, 0);
            if (active) {
                max_v = VOL_CAP * mult;
                if (bits != 0) {
                    float boosted_pos = 0.0f;
                    memcpy(&boosted_pos, &bits, sizeof(boosted_pos));
                    if (boosted_pos > max_v) boosted_pos = max_v;
                    if (boosted_pos > val) val = boosted_pos;
                }
            }
        }
    }
    return g_orig_slider(sret, min_v, max_v, val);
}

static void try_hook_media_core(void);

static float handle_get_vol(uintptr_t store, uint64_t user, GetVolFn orig_fn,
                            LONG expected_kind, uint8_t is_stream) {
    if (InterlockedCompareExchange(&g_media_hooked, 0, 0) == 0) {
        try_hook_media_core();
    }
    float stored = orig_fn(store, user);
    if (InterlockedCompareExchange(&g_live, 0, 0) != 0 &&
        InterlockedCompareExchange(&g_item_get_kind, 0, expected_kind) == expected_kind) {
        AcquireSRWLockShared(&g_lock);
        int en = g_cfg_enabled;
        int streams = g_cfg_boost_streams;
        float mult = g_cfg_multiplier;
        int active = en && (mult > 1.0f) && (!is_stream || streams);
        float boost = (active && stored >= BOOSTED_FLOOR) ? get_boost_locked(user, is_stream) : 0.0f;
        ReleaseSRWLockShared(&g_lock);

        if (active && boost > VOL_CAP) {
            float max_v = VOL_CAP * mult;
            float pos = boost > max_v ? max_v : boost;
            LONG bits = 0;
            memcpy(&bits, &pos, sizeof(bits));
            InterlockedExchange(&g_slider_value_bits, bits);
        } else {
            InterlockedExchange(&g_slider_value_bits, 0);
        }
    }
    return stored;
}

static float get_detour(uintptr_t store, uint64_t user) {
    return handle_get_vol(store, user, g_orig_get, 1, 0);
}

static float get_stream_detour(uintptr_t store, uint64_t user) {
    return handle_get_vol(store, user, g_orig_get_stream, 2, 1);
}

static void handle_set_vol(uintptr_t store, uintptr_t flag, uint64_t user,
                           float amplitude, uint8_t is_stream, SetVolFn orig_fn) {
    if (InterlockedCompareExchange(&g_media_hooked, 0, 0) == 0) {
        try_hook_media_core();
    }
    if (InterlockedCompareExchange(&g_live, 0, 0) != 0 && isfinite(amplitude)) {
        AcquireSRWLockExclusive(&g_lock);
        int active = g_cfg_enabled && (g_cfg_multiplier > 1.0f) && (!is_stream || g_cfg_boost_streams);
        if (active) {
            float max_amp = VOL_CAP * g_cfg_multiplier;
            if (amplitude > max_amp) amplitude = max_amp;
            if (set_boost_locked(user, is_stream, amplitude)) {
                save_boosts_locked();
            }
            if (amplitude > VOL_CAP) {
                g_cap_toggle ^= 1;
                amplitude = g_cap_toggle ? 199.95f : VOL_CAP;
            }
        } else if (amplitude <= VOL_CAP) {
            if (set_boost_locked(user, is_stream, amplitude)) {
                save_boosts_locked();
            }
        }
        ReleaseSRWLockExclusive(&g_lock);
    }
    orig_fn(store, flag, user, amplitude);
}

static void set_detour(uintptr_t store, uintptr_t flag, uint64_t user, float amplitude) {
    handle_set_vol(store, flag, user, amplitude, 0, g_orig_set);
}

static void set_stream_detour(uintptr_t store, uintptr_t flag, uint64_t user, float amplitude) {
    handle_set_vol(store, flag, user, amplitude, 1, g_orig_set_stream);
}

static float perc_to_amp_detour(float perc) {
    if (InterlockedCompareExchange(&g_live, 0, 0) != 0 && isfinite(perc) && perc > VOL_CAP) {
        AcquireSRWLockShared(&g_lock);
        int en = g_cfg_enabled;
        float mult = g_cfg_multiplier;
        ReleaseSRWLockShared(&g_lock);
        if (en && mult > 1.0f) {
            float max_amp = VOL_CAP * mult;
            return perc > max_amp ? max_amp : perc;
        }
    }
    return g_orig_perc_to_amp(perc);
}

static uint8_t connection_is_stream(uintptr_t self) {
    if (!self) return 0;
    const char* kind_ptr = *(const char* const*)(self + 0x00);
    size_t kind_len = *(const size_t*)(self + 0x08);
    uintptr_t kp = (uintptr_t)kind_ptr;
    if (g_media_base && kp >= g_media_base && kind_len <= 16 &&
        kp + kind_len <= g_media_base + g_media_img_size) {
        if (kind_len == 6 && memcmp(kind_ptr, "stream", 6) == 0) return 1;
        if (kind_len == 5 && memcmp(kind_ptr, "voice", 5) == 0) return 0;
    }
    return (*(const uint8_t*)(self + 0x280)) ? 1 : 0;
}

static float lookup_effective_boost(const uint8_t* ptr, size_t len, float volume, uint8_t is_stream) {
    if (InterlockedCompareExchange(&g_live, 0, 0) == 0 || volume < BOOSTED_FLOOR) return 0.0f;
    uint64_t uid = parse_user_str(ptr, len);
    if (uid == 0) return 0.0f;
    AcquireSRWLockShared(&g_lock);
    int active = g_cfg_enabled && (g_cfg_multiplier > 1.0f) && (!is_stream || g_cfg_boost_streams);
    float boost = active ? get_boost_locked(uid, is_stream) : 0.0f;
    float mult = g_cfg_multiplier;
    ReleaseSRWLockShared(&g_lock);
    float max_amp = VOL_CAP * mult;
    if (boost > max_amp) boost = max_amp;
    return (boost > VOL_CAP) ? boost : 0.0f;
}

static void apply_connect_boost(uintptr_t self, const uint8_t* ptr, size_t len,
                                uint8_t is_stream, float boost, ConnValueFn gain_fn, const char* tag) {
    if (boost > VOL_CAP && gain_fn) {
        int mix_ok = InterlockedCompareExchange(&g_mix_patched, 0, 0) != 0;
        float gain = perc_to_source_gain(boost, mix_ok);
        float total = 2.0f * gain;
        gain_fn(self, ptr, len, gain);
        AcquireSRWLockExclusive(&g_lock);
        snprintf(g_last_diag, sizeof(g_last_diag), "%s[%c] perc=%.0f gain=%.2fx(%.1fx)",
                 tag, is_stream ? 'S' : 'U', (double)boost, (double)gain, (double)total);
        ReleaseSRWLockExclusive(&g_lock);
    }
}

static void apply_volume_boost(uintptr_t self, const uint8_t* ptr, size_t len,
                               uint8_t is_stream, float volume, float boost,
                               ConnValueFn gain_fn, const char* prefix) {
    if (InterlockedCompareExchange(&g_live, 0, 0) != 0 && gain_fn) {
        AcquireSRWLockShared(&g_lock);
        int en = g_cfg_enabled;
        ReleaseSRWLockShared(&g_lock);
        if (en) {
            int mix_ok = InterlockedCompareExchange(&g_mix_patched, 0, 0) != 0;
            float gain = (boost > VOL_CAP) ? perc_to_source_gain(boost, mix_ok) : 1.0f;
            float total = (boost > VOL_CAP) ? (2.0f * gain) : (volume / 100.0f);
            gain_fn(self, ptr, len, gain);
            AcquireSRWLockExclusive(&g_lock);
            snprintf(g_last_diag, sizeof(g_last_diag), "%s[%c]=%.0f perc=%.0f gain=%.2fx(%.1fx)",
                     prefix, is_stream ? 'S' : 'U', (double)volume, (double)boost,
                     (double)gain, (double)total);
            ReleaseSRWLockExclusive(&g_lock);
        }
    }
}

static void connect_detour(uintptr_t self, const uint8_t* ptr, size_t len,
                           uintptr_t ssrc, uintptr_t video_ptr, uintptr_t videos_len,
                           uintptr_t flag, float volume) {
    float boost = lookup_effective_boost(ptr, len, volume, 0);
    g_orig_connect(self, ptr, len, ssrc, video_ptr, videos_len, flag, volume);
    apply_connect_boost(self, ptr, len, 0, boost, g_conn_gain, "conn");
}

static void volume_detour(uintptr_t self, const uint8_t* ptr, size_t len, float volume) {
    float boost = lookup_effective_boost(ptr, len, volume, 0);
    g_orig_conn_vol(self, ptr, len, volume);
    apply_volume_boost(self, ptr, len, 0, volume, boost, g_conn_gain, "vol");
}

static void media_connect_detour(uintptr_t self, const uint8_t* ptr, size_t len,
                                 uintptr_t ssrc, uintptr_t video_ptr, uintptr_t videos_len,
                                 uintptr_t flag, float volume) {
    uint8_t is_stream = connection_is_stream(self);
    float boost = lookup_effective_boost(ptr, len, volume, is_stream);
    g_orig_media_connect(self, ptr, len, ssrc, video_ptr, videos_len, flag, volume);
    apply_connect_boost(self, ptr, len, is_stream, boost, g_media_gain, "mconn");
}

static void media_volume_detour(uintptr_t self, const uint8_t* ptr, size_t len, float volume) {
    uint8_t is_stream = connection_is_stream(self);
    float boost = lookup_effective_boost(ptr, len, volume, is_stream);
    g_orig_media_vol(self, ptr, len, volume);
    apply_volume_boost(self, ptr, len, is_stream, volume, boost, g_media_gain, "mvol");
}

static bool patch_single_clamp_byte(uintptr_t base, size_t img_size, uintptr_t sig_rva,
                                    const uint8_t sig[16], uint8_t new_opcode) {
    if (!base || sig_rva + 16 > img_size) return false;
    const uint8_t* code = (const uint8_t*)(base + sig_rva);
    for (size_t i = 0; i < 16; i++) {
        if (i == 10) {
            if (code[i] != 0x5D && code[i] != 0x10) return false;
        } else if (code[i] != sig[i]) {
            return false;
        }
    }
    uint8_t* p = (uint8_t*)(base + sig_rva + 10);
    if (*p == new_opcode) return true;
    DWORD old_prot = 0;
    if (!VirtualProtect(p, 1, PAGE_EXECUTE_READWRITE, &old_prot)) return false;
    *p = new_opcode;
    FlushInstructionCache(GetCurrentProcess(), p, 1);
    DWORD dummy = 0;
    VirtualProtect(p, 1, old_prot, &dummy);
    return true;
}

static void apply_media_clamp_patches(uintptr_t base, size_t img_size, int unlock) {
    if (!base || img_size == 0) {
        InterlockedExchange(&g_mix_patched, 0);
        return;
    }
    uint8_t op = unlock ? 0x10 : 0x5D;
    bool ok0 = patch_single_clamp_byte(base, img_size, (uintptr_t)MEDIA_SRC_CLAMP_RVA, g_sig_src_clamp, op);
    bool ok1 = patch_single_clamp_byte(base, img_size, (uintptr_t)MEDIA_MIX_CLAMP1_RVA, g_sig_mix_clamp1, op);
    bool ok2 = patch_single_clamp_byte(base, img_size, (uintptr_t)MEDIA_MIX_CLAMP2_RVA, g_sig_mix_clamp2, op);
    if (unlock) {
        if (ok0 && ok1 && ok2) {
            InterlockedExchange(&g_mix_patched, 1);
            sb_log(2, "volume-booster v1.2.0: unlocked 10x clamps in discord_media_core.dll");
        } else {
            if (ok0) patch_single_clamp_byte(base, img_size, (uintptr_t)MEDIA_SRC_CLAMP_RVA, g_sig_src_clamp, 0x5D);
            if (ok1) patch_single_clamp_byte(base, img_size, (uintptr_t)MEDIA_MIX_CLAMP1_RVA, g_sig_mix_clamp1, 0x5D);
            if (ok2) patch_single_clamp_byte(base, img_size, (uintptr_t)MEDIA_MIX_CLAMP2_RVA, g_sig_mix_clamp2, 0x5D);
            InterlockedExchange(&g_mix_patched, 0);
            sb_log(1, "volume-booster v1.2.0: mixer clamp patch skipped (fallback max 10x)");
        }
    } else {
        InterlockedExchange(&g_mix_patched, 0);
    }
}

static void try_hook_media_core(void) {
    if (InterlockedCompareExchange(&g_media_hooked, 0, 0) != 0) return;
    if (InterlockedCompareExchange(&g_live, 0, 0) == 0) return;
    if (InterlockedCompareExchange(&g_media_init_busy, 1, 0) != 0) return;

    if (InterlockedCompareExchange(&g_media_hooked, 0, 0) == 0) {
        HMODULE mod = GetModuleHandleW(L"discord_media_core.dll");
        if (mod) {
            uintptr_t base = (uintptr_t)mod;
            const IMAGE_DOS_HEADER* dos = (const IMAGE_DOS_HEADER*)base;
            if (dos->e_magic == IMAGE_DOS_SIGNATURE) {
                const IMAGE_NT_HEADERS64* nt = (const IMAGE_NT_HEADERS64*)(base + (uintptr_t)dos->e_lfanew);
                if (nt->Signature == IMAGE_NT_SIGNATURE) {
                    size_t img_size = (size_t)nt->OptionalHeader.SizeOfImage;
                    static const uint8_t sig_muser[16] = {
                        0x55,0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x56,0x57,0x53,0x48,0x81,0xEC,0xD8
                    };
                    static const uint8_t sig_mvol[16] = {
                        0x56,0x57,0x53,0x48,0x83,0xEC,0x20,0x0F,0x28,0xC3,0x4C,0x89,0xC6,0x48,0x89,0xD7
                    };
                    static const uint8_t sig_mgain[12] = {
                        0x48,0x8B,0x89,0xA0,0x00,0x00,0x00,0x48,0x83,0xC1,0x10,0xE9
                    };
                    if (check_sig_n(base, img_size, (uintptr_t)MEDIA_CONN_USER_RVA, sig_muser, sizeof(sig_muser)) &&
                        check_sig_n(base, img_size, (uintptr_t)MEDIA_CONN_VOL_RVA, sig_mvol, sizeof(sig_mvol)) &&
                        check_sig_n(base, img_size, (uintptr_t)MEDIA_CONN_GAIN_RVA, sig_mgain, sizeof(sig_mgain))) {
                        g_media_base = base;
                        g_media_img_size = img_size;
                        g_media_gain = (ConnValueFn)(base + (uintptr_t)MEDIA_CONN_GAIN_RVA);
                        void* orig = NULL;
                        if (g_api.hook(g_api.context, (void*)(base + (uintptr_t)MEDIA_CONN_USER_RVA), (void*)media_connect_detour, &orig) == 0 && orig) {
                            g_orig_media_connect = (ConnectUserFn)orig;
                            orig = NULL;
                            if (g_api.hook(g_api.context, (void*)(base + (uintptr_t)MEDIA_CONN_VOL_RVA), (void*)media_volume_detour, &orig) == 0 && orig) {
                                g_orig_media_vol = (ConnValueFn)orig;
                                apply_media_clamp_patches(base, img_size, 1);
                                InterlockedExchange(&g_media_hooked, 1);
                                sb_log(2, "volume-booster v1.2.0: hooked discord_media_core.dll (in-process)");
                            }
                        }
                    } else {
                        sb_log(1, "volume-booster v1.2.0: discord_media_core.dll signature mismatch");
                        InterlockedExchange(&g_media_hooked, -1);
                    }
                }
            }
        }
    }

    InterlockedExchange(&g_media_init_busy, 0);
}

static DWORD WINAPI media_watch_thread(LPVOID param) {
    (void)param;
    for (int i = 0; i < 300; i++) {
        if (InterlockedCompareExchange(&g_live, 0, 0) == 0) break;
        if (InterlockedCompareExchange(&g_media_hooked, 0, 0) != 0) break;
        try_hook_media_core();
        if (InterlockedCompareExchange(&g_media_hooked, 0, 0) != 0) break;
        Sleep(400);
    }
    return 0;
}

__declspec(dllexport) int32_t sunbird_native_init(const SunbirdApi* api) {
    if (!api || api->version < 1) return -1;
    g_api = *api;
    if (!resolve_image()) return -2;

    static const uint8_t sig_menu[16]     = {0x55,0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x56,0x57,0x53,0x48,0x81,0xEC,0x18};
    static const uint8_t sig_builder[16]  = {0x55,0x41,0x56,0x56,0x57,0x53,0x48,0x81,0xEC,0x10,0x01,0x00,0x00,0x48,0x8D,0xAC};
    static const uint8_t sig_slider[16]   = {0x48,0x83,0xEC,0x48,0x0F,0x28,0xC1,0xF3,0x0F,0xC2,0xC1,0x03,0x0F,0x28,0xE0,0x0F};
    static const uint8_t sig_get[16]      = {0x55,0x56,0x57,0x48,0x83,0xEC,0x60,0x48,0x8D,0x6C,0x24,0x60,0x0F,0x29,0x75,0xF0};
    static const uint8_t sig_get_st[16]   = {0x55,0x56,0x57,0x48,0x83,0xEC,0x60,0x48,0x8D,0x6C,0x24,0x60,0x0F,0x29,0x75,0xF0};
    static const uint8_t sig_set[16]      = {0x55,0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x56,0x57,0x53,0x48,0x81,0xEC,0xD8};
    static const uint8_t sig_set_st[16]   = {0x55,0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x56,0x57,0x53,0x48,0x81,0xEC,0xC8};
    static const uint8_t sig_perc[16]     = {0x48,0x83,0xEC,0x28,0x0F,0x28,0xC8,0x0F,0x57,0xC0,0x0F,0x2E,0xC1,0x73,0x5D,0xF3};
    static const uint8_t sig_cuser[16]    = {0x55,0x41,0x57,0x41,0x56,0x41,0x54,0x56,0x57,0x53,0x48,0x81,0xEC,0xC0,0x00,0x00};
    static const uint8_t sig_cvol[16]     = {0x56,0x57,0x48,0x81,0xEC,0xA8,0x00,0x00,0x00,0x0F,0x29,0xB4,0x24,0x90,0x00,0x00};
    static const uint8_t sig_cgain[16]    = {0x56,0x57,0x48,0x81,0xEC,0xA8,0x00,0x00,0x00,0x0F,0x29,0xB4,0x24,0x90,0x00,0x00};

    uintptr_t p_menu    = g_base + (uintptr_t)MENU_RVA;
    uintptr_t p_bstart  = g_base + (uintptr_t)BUILDER_START_RVA;
    uintptr_t p_bend    = g_base + (uintptr_t)BUILDER_END_RVA;
    uintptr_t p_slider  = g_base + (uintptr_t)SLIDER_RVA;
    uintptr_t p_get     = g_base + (uintptr_t)GET_RVA;
    uintptr_t p_get_st  = g_base + (uintptr_t)GET_STREAM_VOL_RVA;
    uintptr_t p_set     = g_base + (uintptr_t)SET_RVA;
    uintptr_t p_set_st  = g_base + (uintptr_t)SET_STREAM_VOL_RVA;
    uintptr_t p_perc    = g_base + (uintptr_t)PERC_TO_AMP_RVA;
    uintptr_t p_cuser   = g_base + (uintptr_t)CONN_USER_RVA;
    uintptr_t p_cvol    = g_base + (uintptr_t)CONN_VOL_RVA;
    uintptr_t p_cgain   = g_base + (uintptr_t)CONN_GAIN_RVA;

    if (!check_sig16(p_menu, sig_menu) ||
        !check_sig16(p_bstart, sig_builder) ||
        !check_sig16(p_slider, sig_slider) ||
        !check_sig16(p_get, sig_get) ||
        !check_sig16(p_get_st, sig_get_st) ||
        !check_sig16(p_set, sig_set) ||
        !check_sig16(p_set_st, sig_set_st) ||
        !check_sig16(p_perc, sig_perc)) {
        sb_log(0, "volume-booster v1.2.0: binary signature mismatch (Discord updated?)");
        return -3;
    }

    bool have_legacy_conn =
        check_sig16(p_cuser, sig_cuser) &&
        check_sig16(p_cvol, sig_cvol) &&
        check_sig16(p_cgain, sig_cgain);

    g_builder_start = p_bstart;
    g_builder_end = p_bend;
    g_conn_gain = have_legacy_conn ? (ConnValueFn)p_cgain : NULL;

    init_storage_path();
    AcquireSRWLockExclusive(&g_lock);
    load_boosts_locked();
    size_t u_cnt = 0, s_cnt = 0;
    count_boosts_locked(&u_cnt, &s_cnt);
    ReleaseSRWLockExclusive(&g_lock);

    void* orig = NULL;
    if (g_api.hook(g_api.context, (void*)p_menu, (void*)menu_shim, &orig) != 0 || !orig) return -4;
    g_orig_menu = orig;

    orig = NULL;
    if (g_api.hook(g_api.context, (void*)p_slider, (void*)slider_detour, &orig) != 0 || !orig) return -5;
    g_orig_slider = (SliderNewFn)orig;

    orig = NULL;
    if (g_api.hook(g_api.context, (void*)p_get, (void*)get_detour, &orig) != 0 || !orig) return -6;
    g_orig_get = (GetVolFn)orig;

    orig = NULL;
    if (g_api.hook(g_api.context, (void*)p_set, (void*)set_detour, &orig) != 0 || !orig) return -7;
    g_orig_set = (SetVolFn)orig;

    orig = NULL;
    if (g_api.hook(g_api.context, (void*)p_perc, (void*)perc_to_amp_detour, &orig) != 0 || !orig) return -8;
    g_orig_perc_to_amp = (PercToAmpFn)orig;

    orig = NULL;
    if (g_api.hook(g_api.context, (void*)p_get_st, (void*)get_stream_detour, &orig) != 0 || !orig) return -9;
    g_orig_get_stream = (GetVolFn)orig;

    orig = NULL;
    if (g_api.hook(g_api.context, (void*)p_set_st, (void*)set_stream_detour, &orig) != 0 || !orig) return -10;
    g_orig_set_stream = (SetVolFn)orig;

    int hooks_installed = 7;
    if (have_legacy_conn) {
        orig = NULL;
        if (g_api.hook(g_api.context, (void*)p_cuser, (void*)connect_detour, &orig) == 0 && orig) {
            g_orig_connect = (ConnectUserFn)orig;
            hooks_installed++;
        }
        orig = NULL;
        if (g_api.hook(g_api.context, (void*)p_cvol, (void*)volume_detour, &orig) == 0 && orig) {
            g_orig_conn_vol = (ConnValueFn)orig;
            hooks_installed++;
        }
    }

    InterlockedExchange(&g_live, 1);

    try_hook_media_core();
    if (InterlockedCompareExchange(&g_media_hooked, 0, 0) == 0) {
        HANDLE th = CreateThread(NULL, 0, media_watch_thread, NULL, 0, NULL);
        if (th) CloseHandle(th);
    }

    char msg[192];
    snprintf(msg, sizeof(msg),
             "volume-booster v1.2.0: ready (%d hooks, media=%d, mix=%d, loaded u=%zu s=%zu)",
             hooks_installed,
             InterlockedCompareExchange(&g_media_hooked, 0, 0) > 0,
             InterlockedCompareExchange(&g_mix_patched, 0, 0) != 0,
             u_cnt, s_cnt);
    sb_log(2, msg);
    return 0;
}

__declspec(dllexport) void sunbird_native_unload(void) {
    InterlockedExchange(&g_live, 0);
    if (InterlockedExchange(&g_mix_patched, 0) != 0) {
        apply_media_clamp_patches(g_media_base, g_media_img_size, 0);
    }
}

__declspec(dllexport) void vb_set_config(const uint8_t* arg, size_t len, SunbirdReply reply, void* slot) {
    char buf[128];
    size_t n = len < sizeof(buf) - 1 ? len : sizeof(buf) - 1;
    memcpy(buf, arg, n);
    buf[n] = '\0';

    int en = 1;
    float mult = 5.0f;
    int streams = 1;
    int parsed = sscanf(buf, "%d,%f,%d", &en, &mult, &streams);
    if (parsed >= 2) {
        if (!isfinite(mult)) mult = 5.0f;
        if (mult < 1.0f) mult = 1.0f;
        if (mult > 5.0f) mult = 5.0f;
        AcquireSRWLockExclusive(&g_lock);
        g_cfg_enabled = en ? 1 : 0;
        g_cfg_multiplier = mult;
        if (parsed >= 3) {
            g_cfg_boost_streams = streams ? 1 : 0;
        }
        ReleaseSRWLockExclusive(&g_lock);
    }
    if (reply) reply(slot, (const uint8_t*)"ok", 2);
}

__declspec(dllexport) void vb_clear_boosts(const uint8_t* arg, size_t len, SunbirdReply reply, void* slot) {
    (void)arg; (void)len;
    AcquireSRWLockExclusive(&g_lock);
    g_boost_len = 0;
    save_boosts_locked();
    snprintf(g_last_diag, sizeof(g_last_diag), "cleared");
    ReleaseSRWLockExclusive(&g_lock);
    if (reply) reply(slot, (const uint8_t*)"ok", 2);
}

__declspec(dllexport) void vb_status(const uint8_t* arg, size_t len, SunbirdReply reply, void* slot) {
    (void)arg; (void)len;
    if (InterlockedCompareExchange(&g_media_hooked, 0, 0) == 0) {
        try_hook_media_core();
    }
    AcquireSRWLockShared(&g_lock);
    int en = g_cfg_enabled;
    int streams = g_cfg_boost_streams;
    float mult = g_cfg_multiplier;
    size_t u_cnt = 0, s_cnt = 0;
    count_boosts_locked(&u_cnt, &s_cnt);
    char diag[128];
    snprintf(diag, sizeof(diag), "%s", g_last_diag);
    ReleaseSRWLockShared(&g_lock);

    int media_ok = InterlockedCompareExchange(&g_media_hooked, 0, 0) > 0;
    int mix_ok = InterlockedCompareExchange(&g_mix_patched, 0, 0) != 0;
    char out[256];
    snprintf(out, sizeof(out),
             "v1.2.0 on=%d st=%d max=%.0f%% hooks=%d%d%d%d%d%d%d media=%d mix=%d u=%zu s=%zu | %s",
             en, streams, (double)(VOL_CAP * mult),
             g_orig_menu != NULL, g_orig_slider != NULL, g_orig_get != NULL,
             g_orig_get_stream != NULL, g_orig_set != NULL, g_orig_set_stream != NULL,
             g_orig_perc_to_amp != NULL, media_ok, mix_ok, u_cnt, s_cnt, diag);
    if (reply) reply(slot, (const uint8_t*)out, strlen(out));
}

#endif /* VB_UNIT_TEST */
