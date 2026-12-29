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
#define LEY_DISPLAY_FLEX 1u
#define ALIGN_CENTER     4u
#define JUSTIFY_CENTER   4u
#define CURSOR_POINTER   5u
#define OVERFLOW_HIDDEN  1u

static inline uint64_t gpui_px(float px) {
    uint32_t bits = 0;
    memcpy(&bits, &px, sizeof(bits));
    return ((uint64_t)bits) << 32;
}

typedef struct __attribute__((aligned(16))) { uint8_t b[256]; } RawDiv;

typedef struct __attribute__((aligned(8))) {
    uint32_t    tag;       /* +0x00 = 1 (Text) */
    uint32_t    pad0;      /* +0x04 = 0 */
    uint8_t     ss_tag;    /* +0x08 = 0x18 (SharedString::STATIC) */
    uint8_t     ss_pad[7]; /* +0x09 = 0 */
    const char* ptr;       /* +0x10 */
    size_t      len;       /* +0x18 */
} LeyTextChild;

typedef struct {
    void*       data;
    const void* vtbl;
} ListenerSlot;

typedef struct {
    size_t        cap;   /* +0x00 (RawVecInner.cap) */
    ListenerSlot* ptr;   /* +0x08 (RawVecInner.ptr) */
    size_t        len;   /* +0x10 (Vec.len) */
} ListenerVec;

typedef struct __attribute__((aligned(8))) {
    size_t   cap;
    uint8_t* ptr;
    size_t   len;
} RustString;

typedef struct __attribute__((aligned(8))) {
    void*    app;
    uint64_t entity_id;
    void*    refcounts;
    uint8_t  type_id[16];
} GpuiContext;

typedef struct {
    const void* drop;
    const void* size;
    const void* align;
    const void* call_once;
    const void* call_mut;
    const void* pad;
} FnMutVtbl;

typedef struct {
    const void* drop;
    const void* size;
    const void* align;
    const void* call_once;
    const void* call_mut;
    const void* call;
    const void* pad;
} RcFnVtbl;

_Static_assert(sizeof(LeyTextChild) == 32, "LeyTextChild size");
_Static_assert(sizeof(RustString) == 24, "RustString size");
_Static_assert(sizeof(GpuiContext) == 40, "GpuiContext size");

typedef void*    (*LeyElChildFn)(void* parent, void* child);
typedef void     (*LeyAttachFn)(RawDiv* sret_div, void* ctx);
typedef void*    (*LeyElNewFn)(void);
typedef void*    (*LeyElIdFn)(void* el, const char* ptr, size_t len);
typedef uint8_t* (*LeyElStyleMutFn)(void** el_slot);
typedef void*    (*LeyElMakeMutFn)(void** el_slot);
typedef void     (*LeyElPushChildFn)(void* inner, const void* ley_child);
typedef uint8_t* (*DivStyleMutFn)(RawDiv* div);
typedef bool     (*IsHoveredFn)(const void* hitbox, const void* window);
typedef void     (*VecGrowFn)(ListenerVec* vec);

typedef void*    (*ReadCachedFpFn)(void* sret, void* client, uint8_t media_format);
typedef void*    (*GifTabNewFn)(void* sret, void* a2, void* a3, void* cx);
typedef void     (*GifTabUpdateFn)(void* self, void* msg, void* cx);
typedef void     (*GifTabSearchFn)(void* self, RustString* q, uint8_t mode, uint8_t flag, GpuiContext* cx);
typedef RustString* (*StringCloneFn)(RustString* sret, const RustString* src);
typedef void     (*AppUpdateEntityFn)(void* app, const uint64_t* eid, const char* name, size_t nlen,
                                      void* cb_data, const FnMutVtbl* vtbl);
typedef void*    (*GetTokioH1Fn)(void* client_slot);
typedef void*    (*SpawnFpTokioFn)(void* out_task_128, void* h0, void* h1, void* app,
                                   void* tokio_fut, const void* loc);
typedef void*    (*AsyncAppNewFn)(void* out_aa, void* app, const void* loc);
typedef void*    (*RustAllocFn)(size_t size, size_t align);
typedef void*    (*GpuiSpawnTaskFn)(void* out_task_16, void* fg_exec, void* gpui_fut,
                                    const void* vtbl, const void* loc);
typedef void     (*DropTaskFn)(void* task_slot);

static SunbirdApi g_api;
static GsScan g_scan;
static char g_cache_tag[24] = "none";
static volatile LONG g_live = 0;

static volatile LeyElChildFn   g_orig_ley_el_child    = NULL;
static volatile LeyAttachFn    g_orig_ley_attach      = NULL;
static volatile ReadCachedFpFn g_orig_read_cached_fp  = NULL;
static volatile GifTabNewFn    g_orig_gif_tab_new     = NULL;
static volatile GifTabUpdateFn g_orig_gif_tab_update  = NULL;

static uintptr_t             g_ley_sb_add_ret_va = 0;
static LeyElNewFn            g_ley_el_new        = NULL;
static LeyElIdFn             g_ley_el_id         = NULL;
static LeyElStyleMutFn       g_ley_el_style_mut  = NULL;
static LeyElMakeMutFn        g_ley_el_make_mut   = NULL;
static LeyElPushChildFn      g_ley_el_push_child = NULL;
static DivStyleMutFn         g_div_style_mut     = NULL;
static IsHoveredFn           g_is_hovered        = NULL;
static VecGrowFn             g_listener_grow     = NULL;

static GifTabSearchFn        g_gif_tab_search    = NULL;
static StringCloneFn         g_string_clone      = NULL;
static AppUpdateEntityFn     g_app_update_entity = NULL;
static GetTokioH1Fn          g_get_tokio_h1      = NULL;
static SpawnFpTokioFn        g_spawn_fp_tokio    = NULL;
static AsyncAppNewFn         g_async_app_new     = NULL;
static RustAllocFn           g_rust_alloc        = NULL;
static GpuiSpawnTaskFn       g_gpui_spawn_task   = NULL;
static DropTaskFn            g_drop_task         = NULL;
static const void*           g_fp_future_vtbl    = NULL;
static const void*           g_fp_loc1           = NULL;
static const void*           g_fp_loc2           = NULL;

static volatile LONG   g_gt_has_id       = 0;
static volatile LONG   g_gt_lock         = 0;
static uint64_t        g_gt_eid          = 0;
static void*           g_gt_refcounts    = NULL;
static uint8_t         g_gt_type_id[16]  = {0};
static volatile LONG   g_in_refresh      = 0;

static volatile LONG   g_cfg_show_bar     = 1;
static volatile LONG   g_provider         = 0;  /* 0 = Tenor, 1 = Giphy, 2 = Klipy */
static volatile LONG   g_pending_provider = -1;
static volatile LONG64 g_stat_renders     = 0;
static volatile LONG64 g_stat_pill_frames = 0;
static volatile LONG64 g_stat_clicks      = 0;
static volatile LONG64 g_stat_refreshes   = 0;
static volatile LONG64 g_stat_cache_bypass = 0;

static const char* const k_labels[3]   = { "Tenor", "Giphy", "Klipy" };
static const size_t k_label_lens[3]    = { 5, 5, 5 };
static const char* const k_pill_ids[3] = { "gs-pill-0", "gs-pill-1", "gs-pill-2" };

static const float k_bar_bg[4]      = { 220.0f / 360.0f, 0.08f,  0.09f,  1.0f };
static const float k_bar_border[4]  = { 225.0f / 360.0f, 0.08f,  0.22f,  1.0f };
static const float k_active_bg[4]   = { 235.0f / 360.0f, 0.856f, 0.647f, 1.0f };
static const float k_inactive_bg[4] = { 0.0f,            0.0f,   0.0f,   0.0f };
static const float k_active_fg[4]   = { 0.0f,            0.0f,   1.0f,   1.0f };
static const float k_muted_fg[4]    = { 215.0f / 360.0f, 0.08f,  0.72f,  1.0f };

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

static void capture_gif_tab_cx(const void* cx) {
    if ((uintptr_t)cx < 0x10000ULL) return;
    uint64_t eid = 0;
    void* rc = NULL;
    uint8_t tid[16];
    memcpy(&eid, (const uint8_t*)cx + 8u, 8u);
    memcpy(&rc, (const uint8_t*)cx + 16u, 8u);
    memcpy(tid, (const uint8_t*)cx + 24u, 16u);
    if ((uintptr_t)rc < 0x10000ULL || rc == (void*)-1) return;

    while (InterlockedCompareExchange(&g_gt_lock, 1, 0) != 0) {}
    g_gt_eid = eid;
    g_gt_refcounts = rc;
    memcpy(g_gt_type_id, tid, 16u);
    InterlockedExchange(&g_gt_has_id, 1);
    InterlockedExchange(&g_gt_lock, 0);
}

static void* read_cached_fp_detour(void* sret, void* client, uint8_t media_format) {
    ReadCachedFpFn orig = g_orig_read_cached_fp;
    if (InterlockedCompareExchange(&g_live, 0, 0) != 0 && sret) {
        memset(sret, 0, 24u);
        int64_t none = -1;
        memcpy(sret, &none, 8u);
        InterlockedIncrement64(&g_stat_cache_bypass);
        return sret;
    }
    return orig(sret, client, media_format);
}

static void* gif_tab_new_detour(void* sret, void* a2, void* a3, void* cx) {
    GifTabNewFn orig = g_orig_gif_tab_new;
    if (InterlockedCompareExchange(&g_live, 0, 0) != 0) {
        capture_gif_tab_cx(cx);
    }
    return orig(sret, a2, a3, cx);
}

static void gif_tab_update_detour(void* self, void* msg, void* cx) {
    GifTabUpdateFn orig = g_orig_gif_tab_update;
    if (InterlockedCompareExchange(&g_live, 0, 0) != 0) {
        capture_gif_tab_cx(cx);
    }
    orig(self, msg, cx);
}

static void spawn_load_front_page(void* self, GpuiContext* cx) {
    if (!self || !cx || !cx->app ||
        !g_get_tokio_h1 || !g_spawn_fp_tokio || !g_async_app_new ||
        !g_rust_alloc || !g_gpui_spawn_task || !g_drop_task ||
        !g_fp_future_vtbl || !g_fp_loc1 || !g_fp_loc2) {
        return;
    }

    uint8_t* app = (uint8_t*)cx->app;
    uint8_t* sp = (uint8_t*)self;
    void* client_arc = NULL;
    void* h0 = NULL;
    memcpy(&client_arc, sp + 0x20u, sizeof(client_arc));
    memcpy(&h0, sp + 0x30u, sizeof(h0));
    if ((uintptr_t)client_arc < 0x10000ULL || (uintptr_t)h0 < 0x10000ULL) return;

    void* h1 = g_get_tokio_h1(sp + 0x20u);
    if (!h1) return;

    uint32_t tk_sz = g_scan.tokio_fut_size;
    uint32_t gp_sz = g_scan.gpui_fut_size;
    if (tk_sz < 0x40u || tk_sz > 0x4000u || gp_sz < 0x120u || gp_sz > 0x4000u) return;

    uint8_t* tokio_fut = (uint8_t*)calloc(1u, tk_sz);
    if (!tokio_fut) return;

    InterlockedIncrement64((volatile LONG64*)client_arc);
    uint8_t media_format = sp[g_scan.self_media_format_off];
    memcpy(tokio_fut + (tk_sz - 0x10u), &client_arc, sizeof(client_arc));
    tokio_fut[tk_sz - 0x08u] = media_format;
    tokio_fut[tk_sz - 0x07u] = 0u;

    uint8_t out_tokio_task[128];
    memset(out_tokio_task, 0, sizeof(out_tokio_task));
    g_spawn_fp_tokio(out_tokio_task, h0, h1, app, tokio_fut, g_fp_loc1);
    free(tokio_fut);

    uint8_t* gpui_fut = (uint8_t*)g_rust_alloc(gp_sz, 8u);
    if (!gpui_fut) return;
    memset(gpui_fut, 0, gp_sz);

    void* fg_rc = NULL;
    memcpy(&fg_rc, app + g_scan.app_fg_rc_off, sizeof(fg_rc));
    if (fg_rc != (void*)-1 && (uintptr_t)fg_rc >= 0x10000ULL) {
        InterlockedIncrement64((volatile LONG64*)((uint8_t*)fg_rc + 8u));
    }

    memcpy(gpui_fut + 0x00u, &fg_rc, sizeof(fg_rc));
    memcpy(gpui_fut + 0x08u, out_tokio_task, sizeof(out_tokio_task));
    memcpy(gpui_fut + 0x88u, &cx->entity_id, 8u);
    memcpy(gpui_fut + 0x90u, &cx->refcounts, 8u);
    if (cx->refcounts != (void*)-1 && (uintptr_t)cx->refcounts >= 0x10000ULL) {
        InterlockedIncrement64((volatile LONG64*)((uint8_t*)cx->refcounts + 8u));
    }
    memcpy(gpui_fut + 0x98u, cx->type_id, 16u);
    g_async_app_new(gpui_fut + 0xA8u, app, g_fp_loc2);
    gpui_fut[gp_sz - 8u] = 0u;

    uint8_t out_gpui_task[16];
    memset(out_gpui_task, 0, sizeof(out_gpui_task));
    g_gpui_spawn_task(out_gpui_task, app + g_scan.app_fg_exec_off, gpui_fut, g_fp_future_vtbl, g_fp_loc2);

    uint8_t* task_slot = sp + g_scan.self_fp_task_off;
    if (task_slot[0] != 0xFFu) {
        g_drop_task(task_slot);
    }
    memcpy(task_slot, out_gpui_task, 16u);
}

static void refresh_gif_tab_cb(void* cb_data, void* self, void* any_vtbl, void* app) {
    (void)any_vtbl;
    if (!cb_data || !self || !app) return;
    GpuiContext cx = *(const GpuiContext*)cb_data;
    cx.app = app;

    /* A) Reload front page categories + trending preview */
    spawn_load_front_page(self, &cx);

    /* B) Reload active Search / Category / Trending GIFs */
    if (g_gif_tab_search) {
        uint8_t mode = ((const uint8_t*)self)[g_scan.self_mode_off];
        if (mode == 0u) {
            RustString empty = { 0u, (uint8_t*)1u, 0u };
            g_gif_tab_search(self, &empty, 0u, 0u, &cx);
        } else if (mode == 3u || mode == 4u || mode == 5u) {
            const RustString* cur_q = (const RustString*)((const uint8_t*)self + g_scan.self_query_off);
            if (g_string_clone && cur_q->len > 0u && (uintptr_t)cur_q->ptr >= 0x10000ULL) {
                RustString q_clone;
                memset(&q_clone, 0, sizeof(q_clone));
                g_string_clone(&q_clone, cur_q);
                g_gif_tab_search(self, &q_clone, mode, 0u, &cx);
            }
        }
    }
    InterlockedIncrement64(&g_stat_refreshes);
}

static const FnMutVtbl g_refresh_vtbl = {
    NULL,
    (const void*)sizeof(GpuiContext),
    (const void*)8u,
    (const void*)refresh_gif_tab_cb,
    (const void*)refresh_gif_tab_cb,
    NULL
};

static const char k_gif_tab_name[] = "discord_desktop_expression_picker_view::gif::GifTab";

static void trigger_gif_tab_refresh(void* app) {
    if (InterlockedCompareExchange(&g_live, 0, 0) == 0 || !app || !g_app_update_entity) return;
    if (InterlockedCompareExchange(&g_gt_has_id, 0, 0) == 0) return;
    if (InterlockedCompareExchange(&g_in_refresh, 1, 0) != 0) return;

    GpuiContext cb_data;
    memset(&cb_data, 0, sizeof(cb_data));
    while (InterlockedCompareExchange(&g_gt_lock, 1, 0) != 0) {}
    cb_data.entity_id = g_gt_eid;
    cb_data.refcounts = g_gt_refcounts;
    memcpy(cb_data.type_id, g_gt_type_id, 16u);
    InterlockedExchange(&g_gt_lock, 0);

    if ((uintptr_t)cb_data.refcounts >= 0x10000ULL && cb_data.refcounts != (void*)-1) {
        g_app_update_entity(app, &cb_data.entity_id, k_gif_tab_name, sizeof(k_gif_tab_name) - 1u,
                            &cb_data, &g_refresh_vtbl);
    }
    InterlockedExchange(&g_in_refresh, 0);
}

static void on_pill_mouse_down(void* data, const void* event, uint8_t phase,
                               const void* hitbox, const void* window, void* app) {
    (void)event;
    if (InterlockedCompareExchange(&g_live, 0, 0) == 0) return;
    if (phase != PHASE_BUBBLE || !hitbox || !window || !g_is_hovered) return;
    if (!g_is_hovered(hitbox, window)) return;

    uintptr_t tag = (uintptr_t)data;
    if (tag >= 1u && tag <= 3u) {
        LONG prov = (LONG)(tag - 1u);
        LONG prev = InterlockedExchange(&g_provider, prov);
        InterlockedExchange(&g_pending_provider, prov);
        InterlockedIncrement64(&g_stat_clicks);
        if (prev != prov && app) {
            trigger_gif_tab_refresh(app);
        }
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

static void attach_gpui_mouse_down(RawDiv* div, uintptr_t tag) {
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

static int match_gs_pill_id(const uint8_t* inner) {
    uint64_t tag = 0;
    memcpy(&tag, inner, sizeof(tag));
    if (tag != 0u) return -1;
    if (inner[8] != 9u) return -1;
    if (memcmp(inner + 9u, "gs-pill-", 8u) != 0) return -1;
    uint8_t d = inner[17];
    if (d < '0' || d > '2') return -1;
    return (int)(d - '0');
}

static void ley_attach_detour(RawDiv* sret_div, void* ctx) {
    LeyAttachFn orig = g_orig_ley_attach;
    const uint8_t* inner = NULL;
    uint8_t* has_inter = NULL;
    if (ctx) {
        memcpy(&inner, (const uint8_t*)ctx + 0x30u, sizeof(inner));
        memcpy(&has_inter, (const uint8_t*)ctx + 0x58u, sizeof(has_inter));
    }

    orig(sret_div, ctx);

    if (InterlockedCompareExchange(&g_live, 0, 0) == 0 || !sret_div || (uintptr_t)inner < 0x10000ULL) {
        return;
    }
    int prov = match_gs_pill_id(inner);
    if (prov < 0) return;

    attach_gpui_mouse_down(sret_div, (uintptr_t)(prov + 1));
    if ((uintptr_t)has_inter >= 0x10000ULL) *has_inter = 1u;

    uint8_t* st = g_div_style_mut ? g_div_style_mut(sret_div) : NULL;
    if (st) {
        LONG cur = InterlockedCompareExchange(&g_provider, 0, 0);
        bool active = (prov == (int)cur);
        st_put_solid_bg(st, active ? k_active_bg : k_inactive_bg);
        st_put_hsla(st, g_scan.text_color, active ? k_active_fg : k_muted_fg);
        st_put_float_opt(st, g_scan.font_weight, active ? 600.0f : 500.0f);
        st_put_u8(st, g_scan.mouse_cursor, CURSOR_POINTER);
    }
    InterlockedIncrement64(&g_stat_pill_frames);
}

static void* make_ley_text(const char* text, size_t len, float font_px, float line_px) {
    void* el = g_ley_el_new();
    if (!el) return NULL;
    uint8_t* st = g_ley_el_style_mut(&el);
    if (st) {
        st_put_u64(st, g_scan.font_size, gpui_px(font_px));
        st_put_u64(st, g_scan.line_height, gpui_px(line_px));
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
        pill = g_ley_el_id(pill, k_pill_ids[p], 9u);
        bool active = (p == (int)cur);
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
            st_put_solid_bg(pst, active ? k_active_bg : k_inactive_bg);
            st_put_hsla(pst, g_scan.text_color, active ? k_active_fg : k_muted_fg);
            st_put_float_opt(pst, g_scan.font_weight, active ? 600.0f : 500.0f);
        }
        void* txt = make_ley_text(k_labels[p], k_label_lens[p], 12.0f, 14.0f);
        if (txt) pill = orig(pill, txt);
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
        sb_log(0, "gif-switcher v1.0.8: PE parse failed");
        return -2;
    }

    char cbuf[4096];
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
            sb_log(0, "gif-switcher v1.0.8: locators.json load failed");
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
        sb_log(0, "gif-switcher v1.0.8: locator scan failed");
        return -3;
    }

    const uint8_t* base = (const uint8_t*)mod.base;
    g_ley_sb_add_ret_va = (uintptr_t)base + (uintptr_t)g_scan.ley_sb_add_ret;
    g_ley_el_new        = (LeyElNewFn)(base + (uintptr_t)g_scan.ley_el_new);
    g_ley_el_id         = (LeyElIdFn)(base + (uintptr_t)g_scan.ley_el_id);
    g_ley_el_style_mut  = (LeyElStyleMutFn)(base + (uintptr_t)g_scan.ley_el_style_mut);
    g_ley_el_make_mut   = (LeyElMakeMutFn)(base + (uintptr_t)g_scan.ley_el_make_mut);
    g_ley_el_push_child = (LeyElPushChildFn)(base + (uintptr_t)g_scan.ley_el_push_child);
    g_div_style_mut     = (DivStyleMutFn)(base + (uintptr_t)g_scan.div_style_mut);
    g_is_hovered        = (IsHoveredFn)(base + (uintptr_t)g_scan.hitbox_is_hovered);
    g_listener_grow     = (VecGrowFn)(base + (uintptr_t)g_scan.listener_grow);

    g_gif_tab_search    = (GifTabSearchFn)(base + (uintptr_t)g_scan.gif_tab_search);
    g_string_clone      = (StringCloneFn)(base + (uintptr_t)g_scan.string_clone);
    g_app_update_entity = (AppUpdateEntityFn)(base + (uintptr_t)g_scan.app_update_entity);
    g_get_tokio_h1      = (GetTokioH1Fn)(base + (uintptr_t)g_scan.get_tokio_h1);
    g_spawn_fp_tokio    = (SpawnFpTokioFn)(base + (uintptr_t)g_scan.spawn_fp_tokio);
    g_async_app_new     = (AsyncAppNewFn)(base + (uintptr_t)g_scan.async_app_new);
    g_rust_alloc        = (RustAllocFn)(base + (uintptr_t)g_scan.rust_alloc);
    g_gpui_spawn_task   = (GpuiSpawnTaskFn)(base + (uintptr_t)g_scan.gpui_spawn_task);
    g_drop_task         = (DropTaskFn)(base + (uintptr_t)g_scan.drop_task);
    g_fp_future_vtbl    = (const void*)(base + (uintptr_t)g_scan.fp_future_vtbl);
    g_fp_loc1           = (const void*)(base + (uintptr_t)g_scan.fp_loc1);
    g_fp_loc2           = (const void*)(base + (uintptr_t)g_scan.fp_loc2);

    void* t_child  = (void*)(base + (uintptr_t)g_scan.ley_el_child);
    void* t_attach = (void*)(base + (uintptr_t)g_scan.ley_attach_handlers);
    void* t_rcf    = (void*)(base + (uintptr_t)g_scan.read_cached_fp);
    void* t_gtn    = (void*)(base + (uintptr_t)g_scan.gif_tab_new);
    void* t_gtu    = (void*)(base + (uintptr_t)g_scan.gif_tab_update);

    if (g_api.hook(g_api.context, t_child, (void*)ley_el_child_detour, (void**)&g_orig_ley_el_child) != 0 ||
        !g_orig_ley_el_child) {
        sb_log(0, "gif-switcher v1.0.8: failed to hook ley_el_child");
        return -4;
    }
    if (g_api.hook(g_api.context, t_attach, (void*)ley_attach_detour, (void**)&g_orig_ley_attach) != 0 ||
        !g_orig_ley_attach) {
        if (g_api.unhook) g_api.unhook(g_api.context, t_child);
        sb_log(0, "gif-switcher v1.0.8: failed to hook ley_attach_handlers");
        return -5;
    }
    if (g_api.hook(g_api.context, t_rcf, (void*)read_cached_fp_detour, (void**)&g_orig_read_cached_fp) != 0 ||
        !g_orig_read_cached_fp) {
        if (g_api.unhook) { g_api.unhook(g_api.context, t_attach); g_api.unhook(g_api.context, t_child); }
        sb_log(0, "gif-switcher v1.0.8: failed to hook read_cached_fp");
        return -6;
    }
    if (g_api.hook(g_api.context, t_gtn, (void*)gif_tab_new_detour, (void**)&g_orig_gif_tab_new) != 0 ||
        !g_orig_gif_tab_new) {
        if (g_api.unhook) {
            g_api.unhook(g_api.context, t_rcf);
            g_api.unhook(g_api.context, t_attach);
            g_api.unhook(g_api.context, t_child);
        }
        sb_log(0, "gif-switcher v1.0.8: failed to hook gif_tab_new");
        return -7;
    }
    if (g_api.hook(g_api.context, t_gtu, (void*)gif_tab_update_detour, (void**)&g_orig_gif_tab_update) != 0 ||
        !g_orig_gif_tab_update) {
        if (g_api.unhook) {
            g_api.unhook(g_api.context, t_gtn);
            g_api.unhook(g_api.context, t_rcf);
            g_api.unhook(g_api.context, t_attach);
            g_api.unhook(g_api.context, t_child);
        }
        sb_log(0, "gif-switcher v1.0.8: failed to hook gif_tab_update");
        return -8;
    }

    InterlockedExchange(&g_live, 1);
    char msg[240];
    snprintf(msg, sizeof(msg),
             "gif-switcher v1.0.8: ready (c=%s ley=0x%08X att=0x%08X rcf=0x%08X gtn=0x%08X gtu=0x%08X)",
             tag, g_scan.ley_el_child, g_scan.ley_attach_handlers,
             g_scan.read_cached_fp, g_scan.gif_tab_new, g_scan.gif_tab_update);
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

__declspec(dllexport) void gs_get_provider(const uint8_t* arg, size_t len, SunbirdReply reply, void* slot) {
    (void)arg; (void)len;
    LONG prov = InterlockedCompareExchange(&g_provider, 0, 0);
    if (prov < 0 || prov > 2) prov = 0;
    if (reply) {
        char b[4];
        int n = snprintf(b, sizeof(b), "%ld", (long)prov);
        reply(slot, (const uint8_t*)b, (size_t)n);
    }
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
    char out[320];
    snprintf(out, sizeof(out),
             "v1.0.8 c=%s hook=%d/%d/%d/%d/%d show=%ld prov=%s gt=%ld renders=%lld pframes=%lld clicks=%lld ref=%lld byp=%lld",
             g_cache_tag,
             g_orig_ley_el_child != NULL,
             g_orig_ley_attach != NULL,
             g_orig_read_cached_fp != NULL,
             g_orig_gif_tab_new != NULL,
             g_orig_gif_tab_update != NULL,
             (long)show,
             pname,
             (long)InterlockedCompareExchange(&g_gt_has_id, 0, 0),
             (long long)InterlockedCompareExchange64(&g_stat_renders, 0, 0),
             (long long)InterlockedCompareExchange64(&g_stat_pill_frames, 0, 0),
             (long long)InterlockedCompareExchange64(&g_stat_clicks, 0, 0),
             (long long)InterlockedCompareExchange64(&g_stat_refreshes, 0, 0),
             (long long)InterlockedCompareExchange64(&g_stat_cache_bypass, 0, 0));
    if (reply) reply(slot, (const uint8_t*)out, strlen(out));
}

#endif /* !GS_UNIT_TEST */
