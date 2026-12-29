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

static bool parse_gs_config(const char* raw, size_t len, int* out_show, int* out_prov) {
    if (!raw || !out_show || !out_prov) return false;
    char buf[64];
    size_t n = (len < sizeof(buf) - 1u) ? len : (sizeof(buf) - 1u);
    memcpy(buf, raw, n);
    buf[n] = '\0';
    int show = -1, prov = -1;
    if (sscanf(buf, "%d,%d", &show, &prov) != 2) return false;
    if (show != 0 && show != 1) return false;
    if (prov < 0 || prov > 2) return false;
    *out_show = show;
    *out_prov = prov;
    return true;
}

#ifdef GS_UNIT_TEST
int main(void) {
    int fails = 0;
    int show = -1, prov = -1;
    if (!parse_gs_config("1,0", 3, &show, &prov) || show != 1 || prov != 0) { printf("FAIL 1,0\n"); fails++; }
    if (!parse_gs_config("1,2", 3, &show, &prov) || show != 1 || prov != 2) { printf("FAIL 1,2\n"); fails++; }
    if (!parse_gs_config("0,1", 3, &show, &prov) || show != 0 || prov != 1) { printf("FAIL 0,1\n"); fails++; }
    if (parse_gs_config("1,3", 3, &show, &prov)) { printf("FAIL 1,3 accepted\n"); fails++; }
    if (parse_gs_config("2,0", 3, &show, &prov)) { printf("FAIL 2,0 accepted\n"); fails++; }
    if (parse_gs_config("bad", 3, &show, &prov)) { printf("FAIL bad accepted\n"); fails++; }
    if (parse_gs_config("", 0, &show, &prov))    { printf("FAIL empty accepted\n"); fails++; }
    if (fails == 0) {
        printf("GS unit tests: ALL PASSED\n");
        return 0;
    }
    printf("GS unit tests: %d FAILED\n", fails);
    return 1;
}
#else

#include "../common/sb_scan.h"
#include "gs_scan.h"

#define LEY_DISPLAY_FLEX 1u
#define ALIGN_CENTER     4u
#define JUSTIFY_CENTER   4u
#define CURSOR_POINTER   5u
#define OVERFLOW_HIDDEN  1u
#define MOUSE_BTN_LEFT   2u

static inline uint64_t gpui_px(float px) {
    uint32_t bits = 0;
    memcpy(&bits, &px, sizeof(bits));
    return ((uint64_t)bits) << 32;
}

typedef struct __attribute__((aligned(8))) {
    uint32_t    tag;       /* +0x00 = 1 (Text) */
    uint32_t    pad0;      /* +0x04 = 0 */
    uint8_t     ss_tag;    /* +0x08 = 0x18 (SharedString::STATIC) */
    uint8_t     ss_pad[7]; /* +0x09 = 0 */
    const char* ptr;       /* +0x10 */
    size_t      len;       /* +0x18 */
} LeyTextChild;

typedef struct __attribute__((aligned(8))) {
    uint64_t strong; /* +0x00 */
    uint64_t weak;   /* +0x08 */
    uint64_t prov;   /* +0x10 */
} LeyRcBox;

typedef struct {
    const void* drop;
    const void* size;
    const void* align;
    const void* call_once;
    const void* call_mut;
    const void* call;
    const void* pad;
} RcFnVtbl;

typedef struct __attribute__((aligned(8))) {
    uint8_t         button;   /* +0x00 = 2 (MouseButton::Left) */
    uint8_t         pad[7];   /* +0x01 */
    LeyRcBox*       rc_data;  /* +0x08 */
    const RcFnVtbl* vtbl;     /* +0x10 */
} LeyMouseDownEntry;

typedef struct {
    size_t             cap; /* +0x00 (RawVecInner.cap; (size_t)-1 = None) */
    LeyMouseDownEntry* ptr; /* +0x08 (RawVecInner.ptr) */
    size_t             len; /* +0x10 (Vec.len) */
} LeyMouseDownVec;

_Static_assert(sizeof(LeyTextChild) == 32, "LeyTextChild size");
_Static_assert(sizeof(LeyMouseDownEntry) == 24, "LeyMouseDownEntry size");
_Static_assert(offsetof(LeyRcBox, prov) == 16, "LeyRcBox.prov offset");
_Static_assert(offsetof(LeyMouseDownEntry, rc_data) == 8, "LeyMouseDownEntry.rc_data offset");
_Static_assert(offsetof(LeyMouseDownEntry, vtbl) == 16, "LeyMouseDownEntry.vtbl offset");

typedef void*    (*LeyElChildFn)(void* parent, void* child);
typedef void*    (*LeyElNewFn)(void);
typedef uint8_t* (*LeyElStyleMutFn)(void** el_slot);
typedef void*    (*LeyElMakeMutFn)(void** el_slot);
typedef void     (*LeyElPushChildFn)(void* inner, const void* ley_child);
typedef uint8_t* (*LeyElInteractionMutFn)(void* inner);
typedef void     (*LeyMdGrowFn)(LeyMouseDownVec* vec);

static SunbirdApi g_api;
static GsScan g_scan;
static char g_cache_tag[24] = "none";
static volatile LONG g_live = 0;

static volatile LeyElChildFn  g_orig_ley_el_child      = NULL;
static uintptr_t              g_ley_sb_add_ret_va      = 0;
static LeyElNewFn             g_ley_el_new             = NULL;
static LeyElStyleMutFn        g_ley_el_style_mut       = NULL;
static LeyElMakeMutFn         g_ley_el_make_mut        = NULL;
static LeyElPushChildFn       g_ley_el_push_child      = NULL;
static LeyElInteractionMutFn  g_ley_el_interaction_mut = NULL;
static LeyMdGrowFn            g_ley_md_grow            = NULL;

static volatile LONG g_cfg_show_bar     = 1;
static volatile LONG g_provider         = 0;  /* 0 = Tenor, 1 = Giphy, 2 = Klipy */
static volatile LONG g_pending_provider = -1;
static volatile LONG64 g_stat_renders    = 0;
static volatile LONG64 g_stat_clicks     = 0;

static const char* const k_labels[3] = { "Tenor", "Giphy", "Klipy" };
static const size_t k_label_lens[3]  = { 5, 5, 5 };

static LeyRcBox g_rc_boxes[3] = {
    { 0x40000000ULL, 1ULL, 0ULL },
    { 0x40000000ULL, 1ULL, 1ULL },
    { 0x40000000ULL, 1ULL, 2ULL },
};

static void sb_log(uint32_t level, const char* msg) {
    if (g_api.log && msg) g_api.log(g_api.context, level, (const uint8_t*)msg, strlen(msg));
}

static inline void st_put_u8(uint8_t* st, size_t off, uint8_t v) {
    if (off + 1u <= (size_t)g_scan.style_bytes) st[off] = v;
}
static inline void st_put_u64(uint8_t* st, size_t off, uint64_t v) {
    if (off + 8u <= (size_t)g_scan.style_bytes) memcpy(st + off, &v, 8);
}
static inline void st_put_float_opt(uint8_t* st, size_t off, float val) {
    if (off + 8u <= (size_t)g_scan.style_bytes) {
        uint32_t tag = 1u;
        memcpy(st + off, &tag, 4);
        memcpy(st + off + 4u, &val, 4);
    }
}
static inline void st_put_hsla(uint8_t* st, size_t off, const float hsla[4]) {
    if (off + 20u <= (size_t)g_scan.style_bytes) {
        uint32_t tag = 1u;
        memcpy(st + off, &tag, 4);
        memcpy(st + off + 4u, hsla, 16);
    }
}
static inline void st_put_solid_bg(uint8_t* st, const float hsla[4]) {
    size_t off = (size_t)g_scan.background;
    if (off + 0x48u <= (size_t)g_scan.style_bytes) {
        uint64_t tag = 0;
        uint64_t z[6] = {0};
        memcpy(st + off, &tag, 8);
        memcpy(st + off + 8u, hsla, 16);
        memcpy(st + off + 0x18u, z, sizeof(z));
    }
}

static void noop_drop(void* data) { (void)data; }

static void on_ley_pill_down(const uint64_t* prov_ptr, const void* event, const void* window, void* app) {
    (void)event; (void)window; (void)app;
    if (InterlockedCompareExchange(&g_live, 0, 0) == 0) return;
    if (!prov_ptr) return;
    uint64_t p = *prov_ptr;
    if (p > 2u) return;
    InterlockedExchange(&g_provider, (LONG)p);
    InterlockedExchange(&g_pending_provider, (LONG)p);
    InterlockedIncrement64(&g_stat_clicks);
    if (g_api.redraw) g_api.redraw(g_api.context);
}

static const RcFnVtbl g_ley_down_vtbl = {
    (const void*)noop_drop,
    (const void*)8,
    (const void*)8,
    (const void*)on_ley_pill_down,
    (const void*)on_ley_pill_down,
    (const void*)on_ley_pill_down,
    NULL
};

static void ley_attach_mouse_down(void** el_slot, int prov) {
    if (!el_slot || !*el_slot || prov < 0 || prov > 2) return;
    if (!g_ley_el_make_mut || !g_ley_el_interaction_mut || !g_ley_md_grow) return;

    void* inner = g_ley_el_make_mut(el_slot);
    if (!inner) return;
    uint8_t* inter = g_ley_el_interaction_mut(inner);
    if (!inter) return;

    LeyMouseDownVec* vec = (LeyMouseDownVec*)(inter + 0x30u);
    if (vec->cap == (size_t)-1) {
        vec->cap = 0;
        vec->ptr = (LeyMouseDownEntry*)(uintptr_t)8u;
        vec->len = 0;
    }
    if (vec->len == vec->cap) {
        g_ley_md_grow(vec);
    }
    if (!vec->ptr || (uintptr_t)vec->ptr <= 8u || vec->len >= vec->cap) return;

    g_rc_boxes[prov].strong = 0x40000000ULL;
    g_rc_boxes[prov].weak   = 1ULL;
    g_rc_boxes[prov].prov   = (uint64_t)prov;

    LeyMouseDownEntry* dst = &vec->ptr[vec->len];
    dst->button  = MOUSE_BTN_LEFT;
    memset(dst->pad, 0, sizeof(dst->pad));
    dst->rc_data = &g_rc_boxes[prov];
    dst->vtbl    = &g_ley_down_vtbl;
    vec->len++;
}

static void* make_ley_text(const char* text, size_t len, float font_px, float line_px, float weight, const float color[4]) {
    void* el = g_ley_el_new();
    if (!el) return NULL;
    uint8_t* st = g_ley_el_style_mut(&el);
    if (st) {
        st_put_u64(st, g_scan.font_size, gpui_px(font_px));
        st_put_u64(st, g_scan.line_height, gpui_px(line_px));
        st_put_float_opt(st, g_scan.font_weight, weight);
        st_put_hsla(st, g_scan.text_color, color);
        st_put_float_opt(st, g_scan.flex_shrink, 0.0f);
        st_put_u8(st, g_scan.overflow_x, OVERFLOW_HIDDEN);
    }
    LeyTextChild tc;
    memset(&tc, 0, sizeof(tc));
    tc.tag    = 1u;
    tc.ss_tag = 0x18u;
    tc.ptr    = text;
    tc.len    = len;
    void* inner = g_ley_el_make_mut(&el);
    if (inner) g_ley_el_push_child(inner, &tc);
    return el;
}

static void* ley_el_child_detour(void* parent, void* child) {
    LeyElChildFn orig = g_orig_ley_el_child;
    if ((uintptr_t)__builtin_return_address(0) != g_ley_sb_add_ret_va ||
        InterlockedCompareExchange(&g_live, 0, 0) == 0 ||
        InterlockedCompareExchange(&g_cfg_show_bar, 0, 0) == 0 ||
        !parent || !child) {
        return orig(parent, child);
    }

    /* Let the native search box shrink/expand cleanly beside the switcher bar */
    uint8_t* sst = g_ley_el_style_mut(&child);
    if (sst) {
        st_put_float_opt(sst, g_scan.flex_grow, 1.0f);
        st_put_float_opt(sst, g_scan.flex_shrink, 1.0f);
        st_put_u64(sst, g_scan.min_size[0], gpui_px(0.0f));
    }

    parent = orig(parent, child);

    static const float k_bar_bg[4]     = { 220.0f / 360.0f, 0.08f, 0.09f, 1.0f };
    static const float k_bar_border[4] = { 225.0f / 360.0f, 0.08f, 0.22f, 1.0f };
    static const float k_active_bg[4]  = { 235.0f / 360.0f, 0.856f, 0.647f, 1.0f };
    static const float k_active_fg[4]  = { 0.0f, 0.0f, 1.0f, 1.0f };
    static const float k_muted_fg[4]   = { 215.0f / 360.0f, 0.08f, 0.72f, 1.0f };

    void* bar = g_ley_el_new();
    if (!bar) return parent;
    uint8_t* bst = g_ley_el_style_mut(&bar);
    if (bst) {
        st_put_u8(bst, g_scan.display, LEY_DISPLAY_FLEX);
        st_put_u8(bst, g_scan.align_items, ALIGN_CENTER);
        st_put_float_opt(bst, g_scan.flex_shrink, 0.0f);
        st_put_u64(bst, g_scan.margin[3], gpui_px(6.0f));
        st_put_u64(bst, g_scan.gap[0], gpui_px(2.0f));
        for (int i = 0; i < 4; i++) {
            st_put_u64(bst, g_scan.padding[i], gpui_px(2.0f));
            st_put_u64(bst, g_scan.corner_radii[i], gpui_px(6.0f));
            st_put_u64(bst, g_scan.border_widths[i], gpui_px(1.0f));
        }
        st_put_solid_bg(bst, k_bar_bg);
        st_put_hsla(bst, g_scan.border_color, k_bar_border);
    }

    LONG cur = InterlockedCompareExchange(&g_provider, 0, 0);
    for (int p = 0; p < 3; p++) {
        void* pill = g_ley_el_new();
        if (!pill) continue;
        uint8_t* pst = g_ley_el_style_mut(&pill);
        if (pst) {
            st_put_u8(pst, g_scan.display, LEY_DISPLAY_FLEX);
            st_put_u8(pst, g_scan.align_items, ALIGN_CENTER);
            st_put_u8(pst, g_scan.justify_content, JUSTIFY_CENTER);
            st_put_float_opt(pst, g_scan.flex_shrink, 0.0f);
            st_put_u8(pst, g_scan.mouse_cursor, CURSOR_POINTER);
            /* padding: top, right, bottom, left */
            st_put_u64(pst, g_scan.padding[0], gpui_px(4.0f));
            st_put_u64(pst, g_scan.padding[1], gpui_px(7.0f));
            st_put_u64(pst, g_scan.padding[2], gpui_px(4.0f));
            st_put_u64(pst, g_scan.padding[3], gpui_px(7.0f));
            for (int i = 0; i < 4; i++) {
                st_put_u64(pst, g_scan.corner_radii[i], gpui_px(4.0f));
            }
            if (p == (int)cur) st_put_solid_bg(pst, k_active_bg);
        }
        void* txt = make_ley_text(
            k_labels[p], k_label_lens[p],
            12.0f, 14.0f,
            (p == (int)cur) ? 600.0f : 500.0f,
            (p == (int)cur) ? k_active_fg : k_muted_fg);
        if (txt) pill = orig(pill, txt);
        ley_attach_mouse_down(&pill, p);
        bar = orig(bar, pill);
    }

    InterlockedIncrement64(&g_stat_renders);
    return orig(parent, bar);
}

__declspec(dllexport) int32_t sunbird_native_init(const SunbirdApi* api) {
    if (!api || api->version < 1 || !api->hook) return -1;
    g_api = *api;

    HMODULE h_exe = GetModuleHandleW(NULL);
    SbModule mod;
    if (!h_exe || !sb_mod_from_hmodule(h_exe, &mod)) {
        sb_log(0, "gif-switcher v1.0.6: PE parse failed");
        return -2;
    }

    char cbuf[2048];
    size_t clen = 0;
    bool ok = false;
    char tag[24];
    if (sb_cache_get(&g_api, GS_CACHE_KEY, cbuf, sizeof(cbuf), &clen) &&
        gs_scan_from_json(cbuf, clen, &mod, &g_scan)) {
        ok = true;
        snprintf(tag, sizeof(tag), "hit");
    } else {
        SbLocators loc;
        if (!sb_loc_load_api(&g_api, &loc)) {
            sb_log(0, "gif-switcher v1.0.6: locators.json load failed");
            return -2;
        }
        DWORD t0 = GetTickCount();
        ok = gs_scan_resolve(&mod, &loc, &g_scan);
        DWORD dt = GetTickCount() - t0;
        sb_loc_free(&loc);
        if (ok) {
            snprintf(tag, sizeof(tag), "%lums", (unsigned long)dt);
            if (gs_scan_to_json(&g_scan, cbuf, sizeof(cbuf)) > 0) {
                sb_cache_put(&g_api, GS_CACHE_KEY, cbuf);
            }
        } else {
            snprintf(tag, sizeof(tag), "fail");
        }
    }
    snprintf(g_cache_tag, sizeof(g_cache_tag), "%s", tag);
    if (!ok) {
        sb_log(0, "gif-switcher v1.0.6: locator scan failed");
        return -3;
    }

    const uint8_t* base = (const uint8_t*)mod.base;
    g_ley_sb_add_ret_va      = (uintptr_t)base + (uintptr_t)g_scan.ley_sb_add_ret;
    g_ley_el_new             = (LeyElNewFn)(base + (uintptr_t)g_scan.ley_el_new);
    g_ley_el_style_mut       = (LeyElStyleMutFn)(base + (uintptr_t)g_scan.ley_el_style_mut);
    g_ley_el_make_mut        = (LeyElMakeMutFn)(base + (uintptr_t)g_scan.ley_el_make_mut);
    g_ley_el_push_child      = (LeyElPushChildFn)(base + (uintptr_t)g_scan.ley_el_push_child);
    g_ley_el_interaction_mut = (LeyElInteractionMutFn)(base + (uintptr_t)g_scan.ley_el_interaction_mut);
    g_ley_md_grow            = (LeyMdGrowFn)(base + (uintptr_t)g_scan.ley_md_grow);

    void* target = (void*)(base + (uintptr_t)g_scan.ley_el_child);
    if (g_api.hook(g_api.context, target, (void*)ley_el_child_detour, (void**)&g_orig_ley_el_child) != 0 ||
        !g_orig_ley_el_child) {
        sb_log(0, "gif-switcher v1.0.6: failed to hook ley_el_child");
        return -4;
    }

    InterlockedExchange(&g_live, 1);
    char msg[160];
    snprintf(msg, sizeof(msg), "gif-switcher v1.0.6: ready (c=%s ley=0x%08X ret=0x%08X)",
             tag, g_scan.ley_el_child, g_scan.ley_sb_add_ret);
    sb_log(2, msg);
    return 0;
}

__declspec(dllexport) void sunbird_native_unload(void) {
    InterlockedExchange(&g_live, 0);
}

__declspec(dllexport) void gs_set_config(const uint8_t* arg, size_t len, SunbirdReply reply, void* slot) {
    int show = 1, prov = 0;
    if (arg && len > 0 && parse_gs_config((const char*)arg, len, &show, &prov)) {
        InterlockedExchange(&g_cfg_show_bar, (LONG)show);
        InterlockedExchange(&g_provider, (LONG)prov);
        if (g_api.redraw) g_api.redraw(g_api.context);
    }
    if (reply) reply(slot, (const uint8_t*)"ok", 2);
}

__declspec(dllexport) void gs_poll_click(const uint8_t* arg, size_t len, SunbirdReply reply, void* slot) {
    (void)arg; (void)len;
    LONG picked = InterlockedExchange(&g_pending_provider, -1);
    if (reply) {
        if (picked >= 0 && picked <= 2) {
            char b[4];
            int n = snprintf(b, sizeof(b), "%ld", (long)picked);
            reply(slot, (const uint8_t*)b, (size_t)n);
        } else {
            reply(slot, (const uint8_t*)"", 0);
        }
    }
}

__declspec(dllexport) void gs_status(const uint8_t* arg, size_t len, SunbirdReply reply, void* slot) {
    (void)arg; (void)len;
    LONG show = InterlockedCompareExchange(&g_cfg_show_bar, 0, 0);
    LONG prov = InterlockedCompareExchange(&g_provider, 0, 0);
    const char* pname = (prov >= 0 && prov <= 2) ? k_labels[prov] : "?";
    char out[224];
    snprintf(out, sizeof(out),
             "v1.0.6 c=%s hook=%d show=%ld prov=%s renders=%lld clicks=%lld",
             g_cache_tag,
             g_orig_ley_el_child != NULL,
             (long)show,
             pname,
             (long long)InterlockedCompareExchange64(&g_stat_renders, 0, 0),
             (long long)InterlockedCompareExchange64(&g_stat_clicks, 0, 0));
    if (reply) reply(slot, (const uint8_t*)out, strlen(out));
}

#endif /* !GS_UNIT_TEST */
