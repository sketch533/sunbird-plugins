#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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

typedef struct __attribute__((aligned(16))) { uint8_t b[256]; } RawDiv;
typedef struct __attribute__((aligned(8)))  { uint8_t b[32];  } RawAnyElement;
typedef struct __attribute__((aligned(16))) { uint8_t b[1536]; } RawImg;

typedef struct {
    const char* ptr;
    size_t len;
} RustStr;

typedef void* (*DivNewFn)(RawDiv* out, const void* caller_loc);
typedef void* (*DivMutFn)(RawDiv* out, RawDiv* div);
typedef uint8_t* (*DivStyleMutFn)(RawDiv* div);
typedef void* (*DivIntoAnyFn)(RawAnyElement* sret, RawDiv* div);
typedef void  (*DivPushAnyFn)(void* children, RawAnyElement* child);
typedef void* (*ImgNewCxFn)(RawImg* out, const char* ptr, size_t len, void* cx);
typedef void* (*ImgNewPlainFn)(RawImg* out, const char* ptr, size_t len);
typedef void* (*ImgIntoAnyFn)(RawAnyElement* sret, RawImg* img);

typedef void* (*PillRenderFn)(void* sret, void* self, void* window, void* cx);
typedef void* (*CountRenderFn)(RawAnyElement* sret, const uint8_t* self);

#define ALIGN_CENTER          4
#define MAX_AVATARS           6
#define MAX_HASH_MAP          512
#define MAX_CACHE             512
#define MAX_PENDING           128
#define MAX_EMOJI_KEY         96
#define MAX_URL_LEN           160
#define MIN_SNOWFLAKE         (1ULL << 40)

#define NORMAL_PILL_RVA       0x03846890ULL
#define BURST_PILL_RVA        0x038432A0ULL
#define NORMAL_COUNT_RVA      0x038240F0ULL

static inline uint64_t gpui_px(float px) {
    uint32_t bits = 0;
    memcpy(&bits, &px, sizeof(bits));
    return ((uint64_t)bits) << 32;
}

typedef struct {
    const void* caller_loc;
    DivNewFn div_new;
    DivMutFn div_flex;
    DivStyleMutFn div_style_mut;
    DivIntoAnyFn div_into_any;
    DivPushAnyFn div_push_any;
    uintptr_t img_new_addr;
    ImgIntoAnyFn img_into_any;
    size_t img_size;
    size_t img_style_box;
    bool img_takes_cx;
    size_t div_children;
    size_t style_bytes;
    size_t align_items;
    size_t flex_shrink;
    size_t corner_radii[4];
    size_t gap[2];
    size_t size[2];
    uintptr_t normal_pill_func;
    uintptr_t burst_pill_func;
    uintptr_t normal_count_func;
} GpuiSyms;

typedef struct {
    uint64_t hash_key;
    uint64_t msg_id;
    char emoji_key[MAX_EMOJI_KEY];
} HashEntry;

typedef struct {
    uint64_t msg_id;
    char emoji_key[MAX_EMOJI_KEY];
    uint8_t fetched;
    uint8_t in_flight;
    uint8_t count;
    char urls[MAX_AVATARS][MAX_URL_LEN];
} ReactorEntry;

typedef struct {
    uint64_t msg_id;
    char emoji_key[MAX_EMOJI_KEY];
} PendingItem;

static SunbirdApi g_api;
static GpuiSyms g_gpui;
static SRWLOCK g_lock = SRWLOCK_INIT;
static volatile LONG g_live = 0;

static PillRenderFn g_orig_normal_pill = NULL;
static PillRenderFn g_orig_burst_pill = NULL;
static CountRenderFn g_orig_normal_count = NULL;

static void* volatile g_ui_cx = NULL;

static int g_cfg_enabled = 1;
static int g_cfg_max_avatars = 5;
static float g_cfg_avatar_px = 16.0f;

static HashEntry g_hash_map[MAX_HASH_MAP];
static size_t g_hash_cursor = 0;

static ReactorEntry g_reactors[MAX_CACHE];
static size_t g_reactor_len = 0;
static size_t g_reactor_cursor = 0;

static PendingItem g_pending[MAX_PENDING];
static size_t g_pending_len = 0;

static volatile LONG64 g_stat_seen = 0;
static volatile LONG64 g_stat_injected = 0;

static void sb_log(uint32_t level, const char* msg) {
    if (g_api.log && msg) {
        g_api.log(g_api.context, level, (const uint8_t*)msg, strlen(msg));
    }
}

typedef struct { char buf[2048]; size_t len; } StrSlot;
static void reply_str(void* slot, const uint8_t* bytes, size_t len) {
    StrSlot* s = (StrSlot*)slot;
    size_t n = len < sizeof(s->buf) - 1 ? len : sizeof(s->buf) - 1;
    memcpy(s->buf, bytes, n);
    s->buf[n] = '\0';
    s->len = n;
}

static size_t skip_ws(const char* s, size_t p, size_t end) {
    while (p < end && (s[p] == ' ' || s[p] == '\t' || s[p] == '\r' || s[p] == '\n')) p++;
    return p;
}
static size_t skip_str(const char* s, size_t p, size_t end) {
    if (p >= end || s[p] != '"') return p;
    p++;
    while (p < end) {
        if (s[p] == '\\' && p + 1 < end) { p += 2; continue; }
        if (s[p] == '"') return p + 1;
        p++;
    }
    return end;
}
static size_t skip_value(const char* s, size_t p, size_t end) {
    p = skip_ws(s, p, end);
    if (p >= end) return end;
    if (s[p] == '"') return skip_str(s, p, end);
    if (s[p] == '{' || s[p] == '[') {
        int d = 0;
        while (p < end) {
            if (s[p] == '"') { p = skip_str(s, p, end); continue; }
            if (s[p] == '{' || s[p] == '[') d++;
            else if (s[p] == '}' || s[p] == ']') { d--; if (d == 0) return p + 1; }
            p++;
        }
        return end;
    }
    while (p < end && s[p] != ',' && s[p] != '}' && s[p] != ']' && s[p] != ' ' && s[p] != '\r' && s[p] != '\n' && s[p] != '\t') p++;
    return p;
}
static bool json_find_field(const char* s, size_t obj_s, size_t obj_e, const char* key, size_t* vs, size_t* ve) {
    size_t klen = strlen(key);
    size_t p = skip_ws(s, obj_s, obj_e);
    if (p >= obj_e || s[p] != '{') return false;
    p++;
    while (p < obj_e) {
        p = skip_ws(s, p, obj_e);
        if (p >= obj_e || s[p] == '}') return false;
        if (s[p] == ',') { p++; continue; }
        if (s[p] != '"') return false;
        size_t ks = p + 1;
        size_t ke_q = skip_str(s, p, obj_e);
        if (ke_q <= ks) return false;
        size_t ke = ke_q - 1;
        p = skip_ws(s, ke_q, obj_e);
        if (p >= obj_e || s[p] != ':') return false;
        p = skip_ws(s, p + 1, obj_e);
        size_t val_s = p;
        size_t val_e = skip_value(s, p, obj_e);
        if (ke - ks == klen && memcmp(s + ks, key, klen) == 0) {
            *vs = val_s; *ve = val_e; return true;
        }
        p = val_e;
    }
    return false;
}
static bool json_get_u64(const char* s, size_t os, size_t oe, const char* key, uint64_t* out) {
    size_t vs, ve;
    if (!json_find_field(s, os, oe, key, &vs, &ve)) return false;
    if (vs >= ve || s[vs] < '0' || s[vs] > '9') return false;
    char tmp[32];
    size_t n = ve - vs;
    if (n >= sizeof(tmp)) return false;
    memcpy(tmp, s + vs, n); tmp[n] = '\0';
    *out = strtoull(tmp, NULL, 10);
    return true;
}
static bool json_get_bool(const char* s, size_t os, size_t oe, const char* key, bool* out) {
    size_t vs, ve;
    if (!json_find_field(s, os, oe, key, &vs, &ve)) return false;
    size_t n = ve - vs;
    if (n == 4 && memcmp(s + vs, "true", 4) == 0) { *out = true; return true; }
    if (n == 5 && memcmp(s + vs, "false", 5) == 0) { *out = false; return true; }
    return false;
}
static bool json_get_u64_arr(const char* s, size_t os, size_t oe, const char* key, size_t* out, int count) {
    size_t vs, ve;
    if (!json_find_field(s, os, oe, key, &vs, &ve)) return false;
    if (vs >= ve || s[vs] != '[') return false;
    size_t p = vs + 1;
    for (int i = 0; i < count; i++) {
        p = skip_ws(s, p, ve);
        if (p >= ve || s[p] < '0' || s[p] > '9') return false;
        char* ep = NULL;
        out[i] = (size_t)strtoull(s + p, &ep, 10);
        p = (size_t)(ep - s);
        p = skip_ws(s, p, ve);
        if (i + 1 < count) {
            if (p >= ve || s[p] != ',') return false;
            p++;
        }
    }
    return true;
}

static bool load_locators(void) {
    StrSlot home = {0};
    if (g_api.query(g_api.context, (const uint8_t*)"home", 4, reply_str, &home) != 0 || home.len == 0) return false;
    char path_utf8[2100];
    snprintf(path_utf8, sizeof(path_utf8), "%s\\locators.json", home.buf);
    wchar_t path_w[2100];
    if (MultiByteToWideChar(CP_UTF8, 0, path_utf8, -1, path_w, 2100) <= 0) return false;

    HANDLE hf = CreateFileW(path_w, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (hf == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER fsz;
    if (!GetFileSizeEx(hf, &fsz) || fsz.QuadPart <= 0 || fsz.QuadPart > 8 * 1024 * 1024) { CloseHandle(hf); return false; }
    size_t len = (size_t)fsz.QuadPart;
    char* buf = (char*)malloc(len + 1);
    if (!buf) { CloseHandle(hf); return false; }
    DWORD rd = 0;
    bool ok_read = ReadFile(hf, buf, (DWORD)len, &rd, NULL) && rd == len;
    CloseHandle(hf);
    if (!ok_read) { free(buf); return false; }
    buf[len] = '\0';

    uintptr_t mod = (uintptr_t)GetModuleHandleW(NULL);
    IMAGE_DOS_HEADER* dos = (IMAGE_DOS_HEADER*)mod;
    IMAGE_NT_HEADERS64* nt = (IMAGE_NT_HEADERS64*)(mod + dos->e_lfanew);
    IMAGE_SECTION_HEADER* sec = IMAGE_FIRST_SECTION(nt);
    uintptr_t cur_base = mod + sec->VirtualAddress;
    uintptr_t img_end = mod + nt->OptionalHeader.SizeOfImage;

    uint64_t saved_base = 0;
    if (!json_get_u64(buf, 0, len, "base", &saved_base) || saved_base == 0) { free(buf); return false; }
    size_t res_s = 0, res_e = len;
    if (!json_find_field(buf, 0, len, "results", &res_s, &res_e)) { res_s = 0; res_e = len; }

    #define REBASE(val) ((uintptr_t)(cur_base + ((uint64_t)(val) - saved_base)))
    #define IN_IMG(ptr) ((ptr) >= mod && (ptr) < img_end)

    size_t s1, e1, ok_s, ok_e;
    uint64_t v = 0;
    bool ok = true;

    if (json_find_field(buf, res_s, res_e, "locate::gpui::gpui", &s1, &e1) &&
        json_find_field(buf, s1, e1, "Ok", &ok_s, &ok_e)) {
        ok &= json_get_u64(buf, ok_s, ok_e, "caller_loc", &v);     g_gpui.caller_loc    = (const void*)REBASE(v);
        ok &= json_get_u64(buf, ok_s, ok_e, "div_new", &v);        g_gpui.div_new       = (DivNewFn)REBASE(v);
        ok &= json_get_u64(buf, ok_s, ok_e, "div_flex", &v);       g_gpui.div_flex      = (DivMutFn)REBASE(v);
        ok &= json_get_u64(buf, ok_s, ok_e, "div_style_mut", &v);  g_gpui.div_style_mut = (DivStyleMutFn)REBASE(v);
        ok &= json_get_u64(buf, ok_s, ok_e, "div_into_any", &v);   g_gpui.div_into_any  = (DivIntoAnyFn)REBASE(v);
        ok &= json_get_u64(buf, ok_s, ok_e, "div_push_any", &v);   g_gpui.div_push_any  = (DivPushAnyFn)REBASE(v);
    } else ok = false;

    if (ok && json_find_field(buf, res_s, res_e, "gpui_layout::gpui_layouts", &s1, &e1) &&
        json_find_field(buf, s1, e1, "Ok", &ok_s, &ok_e)) {
        size_t ds, de, ss, se;
        if (json_find_field(buf, ok_s, ok_e, "div", &ds, &de) &&
            json_find_field(buf, ok_s, ok_e, "style", &ss, &se)) {
            ok &= json_get_u64(buf, ds, de, "children", &v);      g_gpui.div_children = (size_t)v;
            ok &= json_get_u64(buf, ss, se, "bytes", &v);         g_gpui.style_bytes  = (size_t)v;
            ok &= json_get_u64(buf, ss, se, "align_items", &v);   g_gpui.align_items  = (size_t)v;
            ok &= json_get_u64(buf, ss, se, "flex_shrink", &v);   g_gpui.flex_shrink  = (size_t)v;
            ok &= json_get_u64_arr(buf, ss, se, "corner_radii", g_gpui.corner_radii, 4);
            ok &= json_get_u64_arr(buf, ss, se, "gap", g_gpui.gap, 2);
            ok &= json_get_u64_arr(buf, ss, se, "size", g_gpui.size, 2);
        } else ok = false;
    } else ok = false;

    if (ok && json_find_field(buf, res_s, res_e, "image::img_builders", &s1, &e1) &&
        json_find_field(buf, s1, e1, "Ok", &ok_s, &ok_e)) {
        ok &= json_get_u64(buf, ok_s, ok_e, "new", &v);       g_gpui.img_new_addr  = REBASE(v);
        ok &= json_get_u64(buf, ok_s, ok_e, "into_any", &v);  g_gpui.img_into_any  = (ImgIntoAnyFn)REBASE(v);
        ok &= json_get_u64(buf, ok_s, ok_e, "size", &v);      g_gpui.img_size      = (size_t)v;
        ok &= json_get_u64(buf, ok_s, ok_e, "style_box", &v); g_gpui.img_style_box = (size_t)v;
        bool tcx = true;
        if (json_get_bool(buf, ok_s, ok_e, "takes_cx", &tcx)) g_gpui.img_takes_cx = tcx;
    } else ok = false;



    uintptr_t np_fn = mod + (uintptr_t)NORMAL_PILL_RVA;
    static const uint8_t np_sig[16] = {
        0x55,0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x56,0x57,0x53,0x48,0x81,0xEC,0xA8
    };
    if (IN_IMG(np_fn + sizeof(np_sig)) && memcmp((const void*)np_fn, np_sig, sizeof(np_sig)) == 0) {
        g_gpui.normal_pill_func = np_fn;
    }

    uintptr_t bp_fn = mod + (uintptr_t)BURST_PILL_RVA;
    static const uint8_t bp_sig[16] = {
        0x55,0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x56,0x57,0x53,0x48,0x81,0xEC,0x68
    };
    if (IN_IMG(bp_fn + sizeof(bp_sig)) && memcmp((const void*)bp_fn, bp_sig, sizeof(bp_sig)) == 0) {
        g_gpui.burst_pill_func = bp_fn;
    }

    uintptr_t nc_fn = mod + (uintptr_t)NORMAL_COUNT_RVA;
    static const uint8_t nc_sig[16] = {
        0x55,0x41,0x56,0x56,0x57,0x53,0x48,0x81,0xEC,0xC0,0x00,0x00,0x00,0x48,0x8D,0xAC
    };
    if (IN_IMG(nc_fn + sizeof(nc_sig)) && memcmp((const void*)nc_fn, nc_sig, sizeof(nc_sig)) == 0) {
        g_gpui.normal_count_func = nc_fn;
    }

    free(buf);
    return ok && IN_IMG((uintptr_t)g_gpui.div_new) && IN_IMG((uintptr_t)g_gpui.div_into_any) &&
           IN_IMG(g_gpui.img_new_addr) && IN_IMG((uintptr_t)g_gpui.img_into_any) &&
           g_gpui.img_size <= sizeof(RawImg);
}

static ReactorEntry* find_reactor_locked(uint64_t msg_id, const char* emoji_key) {
    for (size_t i = 0; i < g_reactor_len; i++) {
        if (g_reactors[i].msg_id == msg_id && strcmp(g_reactors[i].emoji_key, emoji_key) == 0) {
            return &g_reactors[i];
        }
    }
    return NULL;
}

static ReactorEntry* get_or_alloc_reactor_locked(uint64_t msg_id, const char* emoji_key) {
    ReactorEntry* e = find_reactor_locked(msg_id, emoji_key);
    if (e) return e;
    size_t idx = (g_reactor_len < MAX_CACHE) ? g_reactor_len++ : (g_reactor_cursor++ % MAX_CACHE);
    e = &g_reactors[idx];
    memset(e, 0, sizeof(*e));
    e->msg_id = msg_id;
    snprintf(e->emoji_key, sizeof(e->emoji_key), "%s", emoji_key);
    return e;
}

static void enqueue_pending_locked(uint64_t msg_id, const char* emoji_key) {
    for (size_t i = 0; i < g_pending_len; i++) {
        if (g_pending[i].msg_id == msg_id && strcmp(g_pending[i].emoji_key, emoji_key) == 0) return;
    }
    if (g_pending_len >= MAX_PENDING) return;
    g_pending[g_pending_len].msg_id = msg_id;
    snprintf(g_pending[g_pending_len].emoji_key, sizeof(g_pending[g_pending_len].emoji_key), "%s", emoji_key);
    g_pending_len++;
}

static void record_reaction_hash(uint64_t hash_key, uint64_t msg_id, const char* eptr, size_t elen) {
    if (hash_key == 0 || msg_id < MIN_SNOWFLAKE || !eptr || elen == 0 || elen >= MAX_EMOJI_KEY) return;
    char keybuf[MAX_EMOJI_KEY];
    memcpy(keybuf, eptr, elen);
    keybuf[elen] = '\0';

    AcquireSRWLockExclusive(&g_lock);
    bool updated = false;
    for (size_t i = 0; i < MAX_HASH_MAP; i++) {
        if (g_hash_map[i].hash_key == hash_key) {
            g_hash_map[i].msg_id = msg_id;
            memcpy(g_hash_map[i].emoji_key, keybuf, elen + 1);
            updated = true;
            break;
        }
    }
    if (!updated) {
        size_t idx = g_hash_cursor++ % MAX_HASH_MAP;
        g_hash_map[idx].hash_key = hash_key;
        g_hash_map[idx].msg_id = msg_id;
        memcpy(g_hash_map[idx].emoji_key, keybuf, elen + 1);
    }

    ReactorEntry* re = get_or_alloc_reactor_locked(msg_id, keybuf);
    if (!re->fetched && !re->in_flight) {
        enqueue_pending_locked(msg_id, keybuf);
    }
    ReleaseSRWLockExclusive(&g_lock);
    InterlockedIncrement64(&g_stat_seen);
}

static bool read_shared_string(const uint8_t* ss, const char** out_ptr, size_t* out_len) {
    if (!ss || !out_ptr || !out_len) return false;
    uint8_t tag = ss[0];
    if (tag == 0x19) {
        const uint8_t* arc = NULL;
        size_t slen = 0;
        memcpy(&arc, ss + 8, sizeof(arc));
        memcpy(&slen, ss + 16, sizeof(slen));
        if ((uintptr_t)arc < 0x10000ULL) return false;
        *out_ptr = (const char*)(arc + 0x10);
        *out_len = slen;
        return true;
    }
    if (tag == 0x18) {
        const char* sptr = NULL;
        size_t slen = 0;
        memcpy(&sptr, ss + 8, sizeof(sptr));
        memcpy(&slen, ss + 16, sizeof(slen));
        if ((uintptr_t)sptr < 0x10000ULL) return false;
        *out_ptr = sptr;
        *out_len = slen;
        return true;
    }
    if (tag <= 0x17) {
        *out_ptr = (const char*)(ss + 1);
        *out_len = (size_t)tag;
        return true;
    }
    return false;
}

static void extract_reaction_from_pill(const void* self) {
    if (!self) return;
    const uint8_t* p = (const uint8_t*)self;
    if (p[0x248] != 0x05) return;
    uint64_t hash_key = 0;
    memcpy(&hash_key, p + 0x250, sizeof(hash_key));
    if (hash_key == 0) return;

    const char* sptr = NULL;
    size_t slen = 0;
    if (!read_shared_string(p + 0x270, &sptr, &slen)) return;
    if (!sptr || slen <= 10 || slen >= 200) return;
    if (memcmp(sptr, "reaction-", 9) != 0) return;

    uint64_t msg_id = 0;
    size_t pos = 9;
    size_t digits = 0;
    while (pos < slen && sptr[pos] >= '0' && sptr[pos] <= '9') {
        msg_id = msg_id * 10ULL + (uint64_t)(sptr[pos] - '0');
        pos++;
        digits++;
    }
    if (digits == 0 || pos >= slen || sptr[pos] != '-') return;
    pos++;
    if (pos >= slen) return;
    const char* eptr = sptr + pos;
    size_t elen = slen - pos;
    if (msg_id >= MIN_SNOWFLAKE && elen > 0 && elen < MAX_EMOJI_KEY) {
        record_reaction_hash(hash_key, msg_id, eptr, elen);
    }
}

static void* normal_pill_detour(void* sret, void* self, void* window, void* cx) {
    if (cx) g_ui_cx = cx;
    if (InterlockedCompareExchange(&g_live, 0, 0) != 0 && self) {
        extract_reaction_from_pill(self);
    }
    return g_orig_normal_pill(sret, self, window, cx);
}

static void* burst_pill_detour(void* sret, void* self, void* window, void* cx) {
    if (cx) g_ui_cx = cx;
    return g_orig_burst_pill(sret, self, window, cx);
}

static inline void st_put_u8(uint8_t* st, size_t off, uint8_t v) {
    if (off + 1 <= g_gpui.style_bytes) st[off] = v;
}
static inline void st_put_u64(uint8_t* st, size_t off, uint64_t v) {
    if (off + 8 <= g_gpui.style_bytes) memcpy(st + off, &v, 8);
}
static inline void st_put_float_opt(uint8_t* st, size_t off, float val) {
    if (off + 8 <= g_gpui.style_bytes) {
        uint32_t tag = 1;
        memcpy(st + off, &tag, 4);
        memcpy(st + off + 4, &val, 4);
    }
}

static void* normal_count_detour(RawAnyElement* sret, const uint8_t* self) {
    void* ret = g_orig_normal_count(sret, self);
    if (InterlockedCompareExchange(&g_live, 0, 0) == 0 || !sret || !self) return ret;

    void* cx = g_ui_cx;
    if (!cx || !g_gpui.img_new_addr || !g_gpui.img_into_any) return ret;

    uint64_t hash_key = 0;
    memcpy(&hash_key, self + 0x30, sizeof(hash_key));
    if (hash_key == 0) return ret;

    int enabled = 0, max_av = 5;
    float av_px = 16.0f;
    uint8_t url_count = 0;
    char urls[MAX_AVATARS][MAX_URL_LEN];

    AcquireSRWLockShared(&g_lock);
    enabled = g_cfg_enabled;
    max_av = g_cfg_max_avatars;
    av_px = g_cfg_avatar_px;
    if (enabled && max_av > 0) {
        uint64_t msg_id = 0;
        const char* emoji_key = NULL;
        for (size_t i = 0; i < MAX_HASH_MAP; i++) {
            if (g_hash_map[i].hash_key == hash_key && g_hash_map[i].msg_id >= MIN_SNOWFLAKE) {
                msg_id = g_hash_map[i].msg_id;
                emoji_key = g_hash_map[i].emoji_key;
                break;
            }
        }
        if (msg_id && emoji_key) {
            ReactorEntry* re = find_reactor_locked(msg_id, emoji_key);
            if (re && re->count > 0) {
                int cap = max_av < MAX_AVATARS ? max_av : MAX_AVATARS;
                url_count = re->count < (uint8_t)cap ? re->count : (uint8_t)cap;
                for (uint8_t i = 0; i < url_count; i++) {
                    memcpy(urls[i], re->urls[i], MAX_URL_LEN);
                }
            }
        }
    }
    ReleaseSRWLockShared(&g_lock);

    if (!enabled || url_count == 0) return ret;

    RawAnyElement orig_count = *sret;

    RawDiv d0, row;
    memset(&d0, 0, sizeof(d0));
    g_gpui.div_new(&d0, g_gpui.caller_loc);
    memset(&row, 0, sizeof(row));
    g_gpui.div_flex(&row, &d0);

    uint8_t* st = g_gpui.div_style_mut(&row);
    if (!st) { *sret = orig_count; return ret; }
    st_put_u8(st, g_gpui.align_items, ALIGN_CENTER);
    st_put_u64(st, g_gpui.gap[0], gpui_px(3.0f));
    st_put_u64(st, g_gpui.gap[1], gpui_px(3.0f));

    g_gpui.div_push_any((uint8_t*)&row + g_gpui.div_children, &orig_count);

    uint64_t sz_px = gpui_px(av_px);
    uint64_t rad_px = gpui_px(av_px * 0.5f);

    for (uint8_t i = 0; i < url_count; i++) {
        size_t ulen = strlen(urls[i]);
        if (ulen == 0) continue;
        RawImg img;
        memset(&img, 0, sizeof(img));
        if (g_gpui.img_takes_cx) {
            ((ImgNewCxFn)g_gpui.img_new_addr)(&img, urls[i], ulen, cx);
        } else {
            ((ImgNewPlainFn)g_gpui.img_new_addr)(&img, urls[i], ulen);
        }
        uint8_t* ist = NULL;
        memcpy(&ist, img.b + g_gpui.img_style_box, sizeof(ist));
        if ((uintptr_t)ist >= 0x10000 && g_gpui.style_bytes > 0) {
            st_put_u64(ist, g_gpui.size[0], sz_px);
            st_put_u64(ist, g_gpui.size[1], sz_px);
            for (int c = 0; c < 4; c++) st_put_u64(ist, g_gpui.corner_radii[c], rad_px);
            st_put_float_opt(ist, g_gpui.flex_shrink, 0.0f);
        }
        RawAnyElement img_any;
        memset(&img_any, 0, sizeof(img_any));
        g_gpui.img_into_any(&img_any, &img);
        g_gpui.div_push_any((uint8_t*)&row + g_gpui.div_children, &img_any);
    }

    g_gpui.div_into_any(sret, &row);
    InterlockedIncrement64(&g_stat_injected);
    return ret;
}

__declspec(dllexport) int32_t sunbird_native_init(const SunbirdApi* api) {
    if (!api || api->version < 1) return -1;
    g_api = *api;
    memset(&g_gpui, 0, sizeof(g_gpui));
    if (!load_locators()) return -2;

    int hooked = 0;
    if (g_gpui.normal_pill_func) {
        void* orig = NULL;
        if (g_api.hook(g_api.context, (void*)g_gpui.normal_pill_func, (void*)normal_pill_detour, &orig) == 0 && orig) {
            g_orig_normal_pill = (PillRenderFn)orig;
            hooked++;
        }
    }
    if (g_gpui.burst_pill_func) {
        void* orig = NULL;
        if (g_api.hook(g_api.context, (void*)g_gpui.burst_pill_func, (void*)burst_pill_detour, &orig) == 0 && orig) {
            g_orig_burst_pill = (PillRenderFn)orig;
            hooked++;
        }
    }
    if (g_gpui.normal_count_func) {
        void* orig = NULL;
        if (g_api.hook(g_api.context, (void*)g_gpui.normal_count_func, (void*)normal_count_detour, &orig) == 0 && orig) {
            g_orig_normal_count = (CountRenderFn)orig;
            hooked++;
        }
    }
    if (hooked == 0 || !g_orig_normal_pill || !g_orig_normal_count) return -3;

    InterlockedExchange(&g_live, 1);
    char msg[192];
    snprintf(msg, sizeof(msg),
             "who-reacted v2.4.2: ready (%d hooks, pill=%d/%d, cnt=%d, img_sz=0x%zx)",
             hooked, g_orig_normal_pill != NULL, g_orig_burst_pill != NULL,
             g_orig_normal_count != NULL, g_gpui.img_size);
    sb_log(2, msg);
    return 0;
}

__declspec(dllexport) void sunbird_native_unload(void) {
    InterlockedExchange(&g_live, 0);
}

__declspec(dllexport) void wr_set_config(const uint8_t* arg, size_t len, SunbirdReply reply, void* slot) {
    char buf[128];
    size_t n = len < sizeof(buf) - 1 ? len : sizeof(buf) - 1;
    memcpy(buf, arg, n); buf[n] = '\0';

    int en = 1, max_av = 5;
    float px = 16.0f;
    if (sscanf(buf, "%d,%d,%f", &en, &max_av, &px) >= 3) {
        if (max_av < 1) max_av = 1;
        if (max_av > MAX_AVATARS) max_av = MAX_AVATARS;
        if (px < 10.0f) px = 10.0f;
        if (px > 24.0f) px = 24.0f;
        AcquireSRWLockExclusive(&g_lock);
        g_cfg_enabled = en ? 1 : 0;
        g_cfg_max_avatars = max_av;
        g_cfg_avatar_px = px;
        ReleaseSRWLockExclusive(&g_lock);
        if (g_api.redraw) g_api.redraw(g_api.context);
    }
    if (reply) reply(slot, (const uint8_t*)"ok", 2);
}

__declspec(dllexport) void wr_poll_pending(const uint8_t* arg, size_t len, SunbirdReply reply, void* slot) {
    (void)arg; (void)len;
    char out[4096];
    size_t pos = 0;

    AcquireSRWLockExclusive(&g_lock);
    size_t take = g_pending_len < 32 ? g_pending_len : 32;
    for (size_t i = 0; i < take; i++) {
        PendingItem* p = &g_pending[i];
        ReactorEntry* re = get_or_alloc_reactor_locked(p->msg_id, p->emoji_key);
        re->in_flight = 1;
        int w = snprintf(out + pos, sizeof(out) - pos, "%llu\t%s\n",
                         (unsigned long long)p->msg_id, p->emoji_key);
        if (w > 0 && pos + (size_t)w < sizeof(out)) pos += (size_t)w;
    }
    if (take > 0) {
        size_t rem = g_pending_len - take;
        if (rem > 0) memmove(g_pending, g_pending + take, rem * sizeof(PendingItem));
        g_pending_len = rem;
    }
    ReleaseSRWLockExclusive(&g_lock);

    out[pos] = '\0';
    if (reply) reply(slot, (const uint8_t*)out, pos);
}

__declspec(dllexport) void wr_set_reactors(const uint8_t* arg, size_t len, SunbirdReply reply, void* slot) {
    char* copy = (char*)malloc(len + 1);
    if (!copy) return;
    memcpy(copy, arg, len); copy[len] = '\0';

    bool changed = false;
    AcquireSRWLockExclusive(&g_lock);
    char* line = copy;
    while (line && *line) {
        char* nl = strchr(line, '\n');
        if (nl) *nl = '\0';
        char* tab1 = strchr(line, '\t');
        if (tab1) {
            *tab1 = '\0';
            char* emoji_key = tab1 + 1;
            char* tab2 = strchr(emoji_key, '\t');
            char* urls_str = "";
            if (tab2) {
                *tab2 = '\0';
                urls_str = tab2 + 1;
            }
            uint64_t msg_id = strtoull(line, NULL, 10);
            if (msg_id >= MIN_SNOWFLAKE && emoji_key[0] != '\0' && strlen(emoji_key) < MAX_EMOJI_KEY) {
                ReactorEntry* re = get_or_alloc_reactor_locked(msg_id, emoji_key);
                re->fetched = 1;
                re->in_flight = 0;
                re->count = 0;
                char* tok = urls_str;
                while (tok && *tok && re->count < MAX_AVATARS) {
                    char* bar = strchr(tok, '|');
                    if (bar) *bar = '\0';
                    if (tok[0] != '\0') {
                        snprintf(re->urls[re->count], MAX_URL_LEN, "%s", tok);
                        re->count++;
                    }
                    tok = bar ? bar + 1 : NULL;
                }
                changed = true;
            }
        }
        line = nl ? nl + 1 : NULL;
    }
    ReleaseSRWLockExclusive(&g_lock);

    free(copy);
    if (changed && g_api.redraw) g_api.redraw(g_api.context);
    if (reply) reply(slot, (const uint8_t*)"ok", 2);
}

__declspec(dllexport) void wr_invalidate(const uint8_t* arg, size_t len, SunbirdReply reply, void* slot) {
    char buf[256];
    size_t n = len < sizeof(buf) - 1 ? len : sizeof(buf) - 1;
    memcpy(buf, arg, n); buf[n] = '\0';

    char* tab = strchr(buf, '\t');
    const char* emoji_key = NULL;
    if (tab) {
        *tab = '\0';
        emoji_key = tab + 1;
    }
    uint64_t msg_id = strtoull(buf, NULL, 10);
    if (msg_id >= MIN_SNOWFLAKE) {
        AcquireSRWLockExclusive(&g_lock);
        for (size_t i = 0; i < g_reactor_len; i++) {
            if (g_reactors[i].msg_id == msg_id &&
                (!emoji_key || emoji_key[0] == '\0' || strcmp(g_reactors[i].emoji_key, emoji_key) == 0)) {
                g_reactors[i].fetched = 0;
                g_reactors[i].in_flight = 0;
                enqueue_pending_locked(msg_id, g_reactors[i].emoji_key);
            }
        }
        ReleaseSRWLockExclusive(&g_lock);
    }
    if (reply) reply(slot, (const uint8_t*)"ok", 2);
}

__declspec(dllexport) void wr_status(const uint8_t* arg, size_t len, SunbirdReply reply, void* slot) {
    (void)arg; (void)len;
    char out[320];
    char ex_ek[MAX_EMOJI_KEY] = "-";
    unsigned ex_cnt = 0;
    AcquireSRWLockShared(&g_lock);
    size_t cached = g_reactor_len;
    size_t pend = g_pending_len;
    if (g_reactor_len > 0) {
        snprintf(ex_ek, sizeof(ex_ek), "%s", g_reactors[0].emoji_key);
        ex_cnt = g_reactors[0].count;
    }
    ReleaseSRWLockShared(&g_lock);

    snprintf(out, sizeof(out),
             "v2.4.2 pill=%d/%d cnt=%d | seen=%lld inj=%lld cached=%zu pend=%zu ex=%s:%u",
             g_orig_normal_pill != NULL, g_orig_burst_pill != NULL,
             g_orig_normal_count != NULL,
             (long long)g_stat_seen, (long long)g_stat_injected, cached, pend, ex_ek, ex_cnt);
    if (reply) reply(slot, (const uint8_t*)out, strlen(out));
}
