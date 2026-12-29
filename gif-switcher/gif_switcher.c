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

#define PHASE_BUBBLE     0u
#define ALIGN_CENTER     4u
#define JUSTIFY_CENTER   4u
#define CURSOR_POINTER   5u
#define OVERFLOW_HIDDEN  1u
#define W_FULL           0x3F80000000000002ULL

static inline uint64_t gpui_px(float px) {
    uint32_t bits = 0;
    memcpy(&bits, &px, sizeof(bits));
    return ((uint64_t)bits) << 32;
}

typedef struct __attribute__((aligned(16))) { uint8_t b[256]; } RawDiv;
typedef struct __attribute__((aligned(8)))  { uint8_t b[32];  } RawAnyElement;

typedef struct __attribute__((aligned(8))) {
    uint8_t tag;
    uint8_t pad[7];
    const char* ptr;
    size_t len;
} SharedString;

typedef struct {
    void* data;
    const void* vtbl;
} ListenerSlot;

typedef struct {
    size_t        cap;   /* +0x00 (RawVecInner.cap) */
    ListenerSlot* ptr;   /* +0x08 (RawVecInner.ptr) */
    size_t        len;   /* +0x10 (Vec.len) */
} ListenerVec;

typedef struct {
    const void* drop;
    const void* size;
    const void* align;
    const void* call_once;
    const void* call_mut;
    const void* call;
    const void* pad;
} RcFnVtbl;

typedef RawDiv*  (*DivChildDivFn)(RawDiv* out, RawDiv* parent, RawDiv* child);
typedef void*    (*DivNewFn)(RawDiv* out, const void* caller_loc);
typedef void*    (*DivMutFn)(RawDiv* out, RawDiv* div);
typedef uint8_t* (*DivStyleMutFn)(RawDiv* div);
typedef void*    (*DivIntoAnyFn)(RawAnyElement* sret, RawDiv* div);
typedef void     (*DivPushAnyFn)(void* children, RawAnyElement* child);
typedef void*    (*StrIntoAnyFn)(RawAnyElement* sret, SharedString* ss);
typedef bool     (*IsHoveredFn)(const void* hitbox, const void* window);
typedef void     (*VecGrowFn)(ListenerVec* vec);

static SunbirdApi g_api;
static GsScan g_scan;
static char g_cache_tag[24] = "none";
static volatile LONG g_live = 0;

static volatile DivChildDivFn g_orig_div_child_div = NULL;
static uint32_t               g_sb_ret_cnt         = 0;
static uintptr_t              g_sb_ret_vas[GS_MAX_RETS] = {0};
static const void*   g_caller_loc      = NULL;
static DivNewFn      g_div_new         = NULL;
static DivMutFn      g_div_flex        = NULL;
static DivStyleMutFn g_div_style_mut   = NULL;
static DivIntoAnyFn  g_div_into_any    = NULL;
static DivPushAnyFn  g_div_push_any    = NULL;
static StrIntoAnyFn  g_str_into_any    = NULL;
static IsHoveredFn   g_is_hovered      = NULL;
static VecGrowFn     g_listener_grow   = NULL;

static volatile LONG g_cfg_show_bar     = 1;
static volatile LONG g_provider         = 0;  /* 0 = Tenor, 1 = Giphy, 2 = Klipy */
static volatile LONG g_pending_provider = -1;
static volatile LONG64 g_stat_renders    = 0;
static volatile LONG64 g_stat_clicks     = 0;

static const char* const k_labels[3] = { "Tenor", "Giphy", "Klipy" };
static const size_t k_label_lens[3]  = { 5, 5, 5 };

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

static void push_div_child(RawDiv* parent, RawDiv* child) {
    RawAnyElement any;
    memset(&any, 0, sizeof(any));
    g_div_into_any(&any, child);
    g_div_push_any((uint8_t*)parent + g_scan.div_children, &any);
}

static RawDiv make_text_div(const char* text, size_t len, float font_px, float line_px, float weight, const float color[4]) {
    RawDiv d;
    memset(&d, 0, sizeof(d));
    g_div_new(&d, g_caller_loc);
    uint8_t* st = g_div_style_mut(&d);
    if (st) {
        st_put_u64(st, g_scan.font_size, gpui_px(font_px));
        st_put_u64(st, g_scan.line_height, gpui_px(line_px));
        st_put_float_opt(st, g_scan.font_weight, weight);
        st_put_hsla(st, g_scan.text_color, color);
        st_put_float_opt(st, g_scan.flex_shrink, 0.0f);
        st_put_u8(st, g_scan.overflow_x, OVERFLOW_HIDDEN);
    }
    SharedString ss;
    memset(&ss, 0, sizeof(ss));
    ss.tag = 0x18; /* SharedString::STATIC */
    ss.ptr = text;
    ss.len = len;
    RawAnyElement any;
    memset(&any, 0, sizeof(any));
    g_str_into_any(&any, &ss);
    g_div_push_any((uint8_t*)&d + g_scan.div_children, &any);
    return d;
}

static void noop_drop(void* data) { (void)data; }

static void on_pill_mouse_down(void* data, const void* event, uint8_t phase,
                               const void* hitbox, const void* window, void* app) {
    (void)event; (void)app;
    if (InterlockedCompareExchange(&g_live, 0, 0) == 0) return;
    if (phase != PHASE_BUBBLE || !hitbox || !window || !g_is_hovered) return;
    if (!g_is_hovered(hitbox, window)) return;

    uintptr_t tag = (uintptr_t)data;
    if (tag >= 1u && tag <= 3u) {
        LONG prov = (LONG)(tag - 1u);
        InterlockedExchange(&g_provider, prov);
        InterlockedExchange(&g_pending_provider, prov);
        InterlockedIncrement64(&g_stat_clicks);
        if (g_api.redraw) g_api.redraw(g_api.context);
    }
}

static const RcFnVtbl g_down_vtbl = {
    (const void*)noop_drop,
    (const void*)0,
    (const void*)1,
    (const void*)on_pill_mouse_down,
    (const void*)on_pill_mouse_down,
    (const void*)on_pill_mouse_down,
    NULL
};

static void attach_mouse_down(RawDiv* div, uintptr_t tag) {
    if (!div || tag == 0 || !g_listener_grow || !g_is_hovered) return;
    uint8_t* inter = NULL;
    memcpy(&inter, (const uint8_t*)div + g_scan.div_interactivity, sizeof(inter));
    if ((uintptr_t)inter < 0x10000ULL) return;
    ListenerVec* vec = (ListenerVec*)(inter + g_scan.mouse_down_listeners);
    if (vec->len == vec->cap) g_listener_grow(vec);
    if (!vec->ptr || vec->len >= vec->cap) return;
    vec->ptr[vec->len].data = (void*)tag;
    vec->ptr[vec->len].vtbl = (const void*)&g_down_vtbl;
    vec->len++;
}

static RawDiv* div_child_div_detour(RawDiv* out, RawDiv* parent, RawDiv* child) {
    DivChildDivFn orig = g_orig_div_child_div;
    uintptr_t ret_va = (uintptr_t)__builtin_return_address(0);
    bool hit = false;
    for (uint32_t i = 0; i < g_sb_ret_cnt; i++) {
        if (ret_va == g_sb_ret_vas[i]) { hit = true; break; }
    }
    if (!hit ||
        InterlockedCompareExchange(&g_live, 0, 0) == 0 ||
        InterlockedCompareExchange(&g_cfg_show_bar, 0, 0) == 0 ||
        !child) {
        return orig(out, parent, child);
    }

    /* Let the native search input expand to fill all space left of the switcher bar */
    uint8_t* ist = g_div_style_mut(child);
    if (ist) {
        st_put_float_opt(ist, g_scan.flex_grow, 1.0f);
        st_put_float_opt(ist, g_scan.flex_shrink, 1.0f);
        st_put_u64(ist, g_scan.min_size[0], gpui_px(0.0f));
    }

    RawDiv d0, row;
    memset(&d0, 0, sizeof(d0));
    memset(&row, 0, sizeof(row));
    g_div_new(&d0, g_caller_loc);
    g_div_flex(&row, &d0);
    uint8_t* rst = g_div_style_mut(&row);
    if (rst) {
        st_put_u64(rst, g_scan.size[0], W_FULL);
        st_put_u64(rst, g_scan.min_size[0], gpui_px(0.0f));
        st_put_float_opt(rst, g_scan.flex_grow, 1.0f);
        st_put_u8(rst, g_scan.align_items, ALIGN_CENTER);
        st_put_u64(rst, g_scan.gap[0], gpui_px(6.0f));
    }
    push_div_child(&row, child);

    /* Segmented switcher bar: [ Tenor | Giphy | Klipy ] */
    static const float k_bar_bg[4]     = { 220.0f / 360.0f, 0.08f, 0.09f, 1.0f };
    static const float k_bar_border[4] = { 225.0f / 360.0f, 0.08f, 0.22f, 1.0f };
    static const float k_active_bg[4]  = { 235.0f / 360.0f, 0.856f, 0.647f, 1.0f };
    static const float k_active_fg[4]  = { 0.0f, 0.0f, 1.0f, 1.0f };
    static const float k_muted_fg[4]   = { 215.0f / 360.0f, 0.08f, 0.72f, 1.0f };

    RawDiv b0, bar;
    memset(&b0, 0, sizeof(b0));
    memset(&bar, 0, sizeof(bar));
    g_div_new(&b0, g_caller_loc);
    g_div_flex(&bar, &b0);
    uint8_t* bst = g_div_style_mut(&bar);
    if (bst) {
        st_put_u8(bst, g_scan.align_items, ALIGN_CENTER);
        st_put_float_opt(bst, g_scan.flex_shrink, 0.0f);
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
        RawDiv p0, pill;
        memset(&p0, 0, sizeof(p0));
        memset(&pill, 0, sizeof(pill));
        g_div_new(&p0, g_caller_loc);
        g_div_flex(&pill, &p0);
        uint8_t* pst = g_div_style_mut(&pill);
        if (pst) {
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
        RawDiv txt = make_text_div(
            k_labels[p], k_label_lens[p],
            12.0f, 14.0f,
            (p == (int)cur) ? 600.0f : 500.0f,
            (p == (int)cur) ? k_active_fg : k_muted_fg);
        push_div_child(&pill, &txt);
        attach_mouse_down(&pill, (uintptr_t)(p + 1));
        push_div_child(&bar, &pill);
    }

    push_div_child(&row, &bar);
    InterlockedIncrement64(&g_stat_renders);
    return orig(out, parent, &row);
}

__declspec(dllexport) int32_t sunbird_native_init(const SunbirdApi* api) {
    if (!api || api->version < 1 || !api->hook) return -1;
    g_api = *api;

    HMODULE h_exe = GetModuleHandleW(NULL);
    SbModule mod;
    if (!h_exe || !sb_mod_from_hmodule(h_exe, &mod)) {
        sb_log(0, "gif-switcher v1.0.5: PE parse failed");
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
            sb_log(0, "gif-switcher v1.0.5: locators.json load failed");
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
        sb_log(0, "gif-switcher v1.0.5: locator scan failed");
        return -3;
    }

    const uint8_t* base = (const uint8_t*)mod.base;
    g_caller_loc    = (const void*)(base + (uintptr_t)g_scan.caller_loc);
    g_div_new       = (DivNewFn)(base + (uintptr_t)g_scan.div_new);
    g_div_flex      = (DivMutFn)(base + (uintptr_t)g_scan.div_flex);
    g_div_style_mut = (DivStyleMutFn)(base + (uintptr_t)g_scan.div_style_mut);
    g_div_into_any  = (DivIntoAnyFn)(base + (uintptr_t)g_scan.div_into_any);
    g_div_push_any  = (DivPushAnyFn)(base + (uintptr_t)g_scan.div_push_any);
    g_str_into_any  = (StrIntoAnyFn)(base + (uintptr_t)g_scan.str_into_any);
    g_is_hovered    = (IsHoveredFn)(base + (uintptr_t)g_scan.hitbox_is_hovered);
    g_listener_grow = (VecGrowFn)(base + (uintptr_t)g_scan.listener_grow);

    g_sb_ret_cnt = g_scan.sb_ret_cnt;
    for (uint32_t i = 0; i < g_sb_ret_cnt && i < GS_MAX_RETS; i++) {
        g_sb_ret_vas[i] = (uintptr_t)base + (uintptr_t)g_scan.sb_rets[i];
    }

    void* target = (void*)(base + (uintptr_t)g_scan.div_child_div);
    if (g_api.hook(g_api.context, target, (void*)div_child_div_detour, (void**)&g_orig_div_child_div) != 0 ||
        !g_orig_div_child_div) {
        sb_log(0, "gif-switcher v1.0.5: failed to hook div_child_div");
        return -4;
    }

    InterlockedExchange(&g_live, 1);
    char msg[160];
    snprintf(msg, sizeof(msg), "gif-switcher v1.0.5: ready (c=%s dcd=0x%08X rets=%u)",
             tag, g_scan.div_child_div, g_sb_ret_cnt);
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
             "v1.0.5 c=%s hook=%d show=%ld prov=%s rets=%u renders=%lld clicks=%lld",
             g_cache_tag,
             g_orig_div_child_div != NULL,
             (long)show,
             pname,
             g_sb_ret_cnt,
             (long long)InterlockedCompareExchange64(&g_stat_renders, 0, 0),
             (long long)InterlockedCompareExchange64(&g_stat_clicks, 0, 0));
    if (reply) reply(slot, (const uint8_t*)out, strlen(out));
}

#endif /* !GS_UNIT_TEST */
