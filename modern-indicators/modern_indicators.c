#include "../common/sb_scan.h"
#include "mi_scan.h"
#include <math.h>

typedef struct __attribute__((aligned(16))) { uint8_t b[256]; } RawDiv;
typedef struct __attribute__((aligned(8)))  { uint8_t b[32];  } RawAnyElement;

typedef struct __attribute__((aligned(8))) {
    uint8_t tag;
    uint8_t pad0[7];
    uint64_t key;
    uint8_t ss_tag;
    uint8_t pad1[7];
    const char* ss_ptr;
    size_t ss_len;
} RawElementId;

typedef void* (*DivNewFn)(RawDiv* out, const void* caller_loc);
typedef void* (*DivMutFn)(RawDiv* out, RawDiv* div);
typedef uint8_t* (*DivStyleMutFn)(RawDiv* div);
typedef void* (*DivChildDivFn)(RawDiv* out, RawDiv* parent, RawDiv* child);
typedef void* (*DivIntoAnyFn)(RawAnyElement* sret, RawDiv* div);
typedef void  (*DivPushAnyFn)(void* children, RawAnyElement* child);
typedef uint8_t* (*AllocOrOomFn)(size_t align, size_t size);
typedef void* (*SvgIntoAnyFn)(RawAnyElement* sret, void* svg);

typedef void* (*RowRenderFn)(void* sret, void* a1, void* a2, void* a3,
                             uintptr_t s0, uintptr_t s1, uintptr_t s2, uintptr_t s3);
typedef void* (*VoiceUserRenderFn)(void* sret, void* a1, void* a2, void* a3,
                                   void* s0, void* s1, void* s2, void* s3,
                                   void* s4, void* s5, void* s6, void* s7);
typedef void* (*ListItemRenderFn)(void* sret, uint8_t* item, void* window, void* cx);
typedef void* (*ElBgFn)(void* el, const float* hsla);
typedef void* (*DivReqLayoutFn)(void* drawable_div, void* window, void* out_or_cx);
typedef uint8_t (*LiIsHoveredFn)(const void* a1, const void* a2, const void* a3);
typedef void* (*UnreadPillFn)(RawDiv* sret, uint8_t relevant, void* app);

typedef void* (*LeyChRowFn)(void* a0, void* a1, void* a2, void* a3,
                            uintptr_t s0, uintptr_t s1, uintptr_t s2);
typedef struct {
    uint32_t has_bg;
    uint32_t bg_rgba;
    uint32_t has_hover_bg;
    uint32_t hover_bg_rgba;
    uint32_t has_active_bg;
    uint32_t active_bg_rgba;
    float    height;
    uint32_t text_rgba;
    uint32_t hover_text_rgba;
    uint8_t  is_selected;
    uint8_t  pad[3];
} LeyRowStyleCfg;
typedef void* (*LeyRowStyleFn)(const LeyRowStyleCfg* cfg, void* el);
typedef void* (*LeyUnreadPillFn)(uint32_t color_rgba, float height);
typedef void* (*LeyChIconFn)(void* a0, void* a1, uintptr_t a2, uintptr_t a3, uintptr_t s4, uintptr_t s5);
typedef void* (*LeyElNewFn)(void);
typedef uint8_t* (*LeyElStyleMutFn)(void** el_slot);
typedef void* (*LeyElMakeMutFn)(void** el_slot);
typedef void* (*LeyElChildFn)(void* parent_el, void* child_el);
typedef void  (*LeyElSetHoverFn)(void* el_inner, const void* style_refinement);
typedef void* (*LeyVuRowFn)(void* a0, void* a1, void* a2, void* a3,
                            uintptr_t s0, const void* ch_entry, uintptr_t user_idx,
                            uintptr_t s3, uintptr_t s4, uintptr_t s5, uintptr_t s6, uintptr_t s7);
typedef void* (*LeyVuCollapsedFn)(void* a0, void* a1, void* a2, const void* ch_entry,
                                  uintptr_t s0, uintptr_t s1);
typedef void* (*LeyVuHangoutFn)(void* a0, void* a1, void* a2, void* a3,
                                uint64_t ch_id, uintptr_t s1, uintptr_t s2, uintptr_t s3);
typedef void* (*LeyVuAudienceFn)(uint64_t ch_id, uint32_t count, void* theme);

#define W_FULL 0x3F80000000000002ULL
#define MAX_STATES 2048
#define MAX_CH_CACHE 512
#define MIN_SNOWFLAKE (1ULL << 40)
#define SIDEBAR_BG_RGB 0x030304U

static inline uint64_t gpui_px(float px) {
    uint32_t bits = 0;
    memcpy(&bits, &px, sizeof(bits));
    return ((uint64_t)bits) << 32;
}

static uint32_t preblend_rgb(uint32_t fg, float alpha, uint32_t bg) {
    if (alpha <= 0.0f) return bg;
    if (alpha >= 1.0f) return fg;
    float fr = (float)((fg >> 16) & 0xFF), fgg = (float)((fg >> 8) & 0xFF), fb = (float)(fg & 0xFF);
    float br = (float)((bg >> 16) & 0xFF), bgg = (float)((bg >> 8) & 0xFF), bb = (float)(bg & 0xFF);
    uint32_t r = (uint32_t)lroundf(fr * alpha + br * (1.0f - alpha));
    uint32_t g = (uint32_t)lroundf(fgg * alpha + bgg * (1.0f - alpha));
    uint32_t b = (uint32_t)lroundf(fb * alpha + bb * (1.0f - alpha));
    if (r > 255) r = 255;
    if (g > 255) g = 255;
    if (b > 255) b = 255;
    return (r << 16) | (g << 8) | b;
}

static void rgb_to_hsla(uint32_t rgb, float alpha, float out[4]) {
    float r = ((rgb >> 16) & 0xFF) / 255.0f;
    float g = ((rgb >> 8) & 0xFF) / 255.0f;
    float b = (rgb & 0xFF) / 255.0f;
    float mx = fmaxf(r, fmaxf(g, b));
    float mn = fminf(r, fminf(g, b));
    float d = mx - mn;
    float l = 0.5f * (mx + mn);
    float h = 0.0f, s = 0.0f;
    if (d > 1e-6f) {
        s = (l > 0.5f) ? (d / (2.0f - mx - mn)) : (d / (mx + mn));
        if (mx == r) h = (g - b) / d + (g < b ? 6.0f : 0.0f);
        else if (mx == g) h = (b - r) / d + 2.0f;
        else h = (r - g) / d + 4.0f;
        h /= 6.0f;
        if (h < 0.0f) h += 1.0f;
        if (h >= 1.0f) h -= 1.0f;
    }
    out[0] = h; out[1] = s; out[2] = l; out[3] = alpha;
}

typedef struct {
    const void* caller_loc;
    DivNewFn div_new;
    DivMutFn div_flex;
    DivMutFn div_flex_col;
    DivStyleMutFn div_style_mut;
    DivChildDivFn div_child_div;
    DivIntoAnyFn div_into_any;
    DivPushAnyFn div_push_any;
    AllocOrOomFn alloc_or_oom;
    size_t div_children;
    size_t div_interactivity;
    size_t element_id;
    size_t hover_slot;
    size_t style_bytes;
    size_t text_color;
    size_t background;
    size_t position;
    size_t corner_radii[4];
    size_t inset[4];
    size_t padding[4];
    bool has_padding;
    size_t size[2];
    size_t svg_style_box;
    size_t eid_ptr_off;
    size_t eid_len_off;
    size_t eid_key_off;

    size_t svg_path_off;
    size_t drawable_div_off;
    size_t listitem_id_off;
    size_t vu_ch_id_off;
    size_t dm_ch_id_off;
    size_t dm_selected_off;
    size_t ch_id_off;
    size_t ch_mention_off;
    size_t ch_type_off;
    size_t ch_unread_off;
    size_t ch_muted_off;
    size_t ch_ctx_off;
    size_t ch_selected_off;
    size_t ley_ch_id_off;
    size_t ley_ch_mention_off;
    size_t ley_ch_type_off;
    size_t ley_ch_unread_off;
    size_t ley_ch_muted_off;
    size_t ley_ch_selected_off;
    size_t ley_ch_connected_off;

    uint32_t ch_fn_beg;
    uint32_t ch_fn_end;
    uint32_t up_helper_beg;
    uint32_t up_helper_end;
    uint32_t ley_ch_beg;
    uint32_t ley_ch_end;
    uint32_t ley_up_alt_beg;
    uint32_t ley_up_alt_end;

    uintptr_t mod_base;
    uintptr_t svg_into_any;
    uintptr_t ch_func;
    uintptr_t dm_func;
    uintptr_t vu_func;
    uintptr_t li_render;
    uintptr_t el_bg;
    uintptr_t svg_core;
    uintptr_t div_req_layout;
    uintptr_t li_is_hovered;
    uintptr_t unread_pill;
    uintptr_t ley_ch_func;
    uintptr_t ley_row_style;
    uintptr_t ley_unread_pill;
    uintptr_t ley_ch_icon;
    uintptr_t ley_vu_row;
    uintptr_t ley_vu_collapsed;
    uintptr_t ley_vu_hangout;
    uintptr_t ley_vu_audience;
    LeyElNewFn ley_el_new;
    LeyElStyleMutFn ley_el_style_mut;
    LeyElChildFn ley_el_child;
    LeyElMakeMutFn ley_el_make_mut;
    LeyElSetHoverFn ley_el_set_hover;
} GpuiSyms;

typedef struct {
    float border_hsla[4];
    float bg_hsla[4];
    float hover_hsla[4];
} StateStyle;

typedef struct {
    int enabled;
    int tint_icons;
    int style_voice_users;
    float border_px;
    float rounding_px;
    float normal_hover_hsla[4];
    StateStyle st[4]; // 0:unread, 1:selected, 2:mention, 3:connected
} Config;

typedef struct {
    uint64_t id;
    uint8_t state;
} IdState;

typedef struct {
    uint64_t id;
    uint8_t state;
    uint8_t is_connected;
    uint8_t is_sel;
    uint8_t pad;
} ChRenderState;

static SunbirdApi g_api;
static GpuiSyms g_gpui;
static SRWLOCK g_lock = SRWLOCK_INIT;
static volatile LONG g_live = 0;
static int g_scan_cached = 0;
static unsigned long long g_scan_ms = 0;
static int g_hooked_count = 0;

static RowRenderFn g_orig_ch = NULL;
static RowRenderFn g_orig_dm = NULL;
static VoiceUserRenderFn g_orig_vu = NULL;
static SvgIntoAnyFn g_orig_svg_into_any = NULL;
static ListItemRenderFn g_orig_li_render = NULL;
static ElBgFn g_orig_el_bg = NULL;
static DivReqLayoutFn g_orig_div_req_layout = NULL;
static LiIsHoveredFn g_orig_li_is_hovered = NULL;
static UnreadPillFn g_orig_unread_pill = NULL;
static LeyChRowFn g_orig_ley_ch = NULL;
static LeyRowStyleFn g_orig_ley_row_style = NULL;
static LeyUnreadPillFn g_orig_ley_unread_pill = NULL;
static LeyChIconFn g_orig_ley_ch_icon = NULL;
static LeyVuRowFn g_orig_ley_vu_row = NULL;
static LeyVuCollapsedFn g_orig_ley_vu_collapsed = NULL;
static LeyVuHangoutFn g_orig_ley_vu_hangout = NULL;
static LeyVuAudienceFn g_orig_ley_vu_audience = NULL;

static Config g_cfg;
static IdState g_dm_states[MAX_STATES];
static size_t g_dm_state_len = 0;
static IdState g_ch_states[MAX_STATES];
static size_t g_ch_state_len = 0;
static ChRenderState g_ch_cache[MAX_CH_CACHE];
static size_t g_ch_cache_len = 0;

static volatile LONG64 g_native_voice_id = 0;
static volatile LONG64 g_js_voice_id = 0;
static volatile LONG g_native_voice_selected = 0;
static volatile LONG g_native_voice_hovered = 0;

static volatile LONG64 g_stat_ch_calls = 0;
static volatile LONG64 g_stat_ch_styled = 0;
static volatile LONG64 g_stat_ch_unread = 0;
static volatile LONG64 g_stat_vu_styled = 0;
static volatile LONG64 g_stat_dm_styled = 0;
static volatile LONG64 g_stat_svg_tinted = 0;
static volatile LONG64 g_stat_pill_stripped = 0;
static volatile LONG64 g_stat_up_calls = 0;
static volatile LONG64 g_stat_unread_pill_hidden = 0;
static volatile LONG64 g_last_up_ret_rva = 0;
static volatile LONG64 g_stat_drl_hits = 0;
static volatile LONG64 g_sample_ch_id = 0;
static volatile LONG   g_sample_flags = 0;
static volatile LONG64 g_stat_ley_calls = 0;
static volatile LONG64 g_stat_ley_styled = 0;
static volatile LONG64 g_stat_ley_unread = 0;
static volatile LONG64 g_stat_ley_pill_stripped = 0;
static volatile LONG64 g_stat_ley_up_calls = 0;
static volatile LONG64 g_stat_ley_up_hidden = 0;
static volatile LONG   g_mana_type_mask = 0;
static volatile LONG   g_ley_type_mask = 0;

static uint8_t g_default_style[1024];
static volatile LONG g_default_style_ready = 0;

static __thread int g_tls_tint_active = 0;
static __thread float g_tls_tint_hsla[4] = {0, 0, 0, 0};
static __thread int g_tls_svg_idx = 0;
static __thread int g_tls_first_svg_connected = 0;
static __thread float g_tls_connected_hsla[4] = {0, 0, 0, 0};
static __thread int g_tls_in_channel_listitem = 0;
static __thread int g_tls_in_channel_row = 0;
static __thread int g_tls_in_ley_ch_row = 0;
static __thread uint64_t g_tls_layout_ch_id = 0;

static void sb_log(uint32_t level, const char* msg) {
    if (g_api.log && msg) {
        g_api.log(g_api.context, level, (const uint8_t*)msg, strlen(msg));
    }
}

static uintptr_t rva_to_va(const SbModule* mod, uint32_t rva) {
    if (!rva || rva >= mod->size_of_image) return 0;
    return (uintptr_t)mod->base + (uintptr_t)rva;
}

static bool load_locators_and_scan(void) {
    SbModule mod;
    if (!sb_mod_from_hmodule(GetModuleHandleW(NULL), &mod)) {
        sb_log(0, "modern-indicators v3.0.2: PE parse failed");
        return false;
    }
    g_gpui.mod_base = (uintptr_t)mod.base;

    SbLocators loc;
    if (!sb_loc_load_api(&g_api, &loc)) {
        sb_log(0, "modern-indicators v3.0.2: locators.json load failed");
        return false;
    }

    size_t ok_s = 0, ok_e = 0;
    uint32_t rva = 0;
    uint64_t v = 0;
    bool ok = true;

    if (sb_loc_get_ok(&loc, "locate::gpui::gpui", &ok_s, &ok_e)) {
        ok &= sb_loc_get_rva(&loc, &mod, "locate::gpui::gpui", "caller_loc", &rva);    g_gpui.caller_loc    = (const void*)rva_to_va(&mod, rva);
        ok &= sb_loc_get_rva(&loc, &mod, "locate::gpui::gpui", "div_new", &rva);       g_gpui.div_new       = (DivNewFn)rva_to_va(&mod, rva);
        ok &= sb_loc_get_rva(&loc, &mod, "locate::gpui::gpui", "div_flex", &rva);      g_gpui.div_flex      = (DivMutFn)rva_to_va(&mod, rva);
        ok &= sb_loc_get_rva(&loc, &mod, "locate::gpui::gpui", "div_flex_col", &rva);  g_gpui.div_flex_col  = (DivMutFn)rva_to_va(&mod, rva);
        ok &= sb_loc_get_rva(&loc, &mod, "locate::gpui::gpui", "div_style_mut", &rva); g_gpui.div_style_mut = (DivStyleMutFn)rva_to_va(&mod, rva);
        ok &= sb_loc_get_rva(&loc, &mod, "locate::gpui::gpui", "div_child_div", &rva); g_gpui.div_child_div = (DivChildDivFn)rva_to_va(&mod, rva);
        ok &= sb_loc_get_rva(&loc, &mod, "locate::gpui::gpui", "div_into_any", &rva);  g_gpui.div_into_any  = (DivIntoAnyFn)rva_to_va(&mod, rva);
        ok &= sb_loc_get_rva(&loc, &mod, "locate::gpui::gpui", "div_push_any", &rva);  g_gpui.div_push_any  = (DivPushAnyFn)rva_to_va(&mod, rva);
        if (sb_loc_get_rva(&loc, &mod, "locate::gpui::gpui", "alloc_or_oom", &rva)) {
            g_gpui.alloc_or_oom = (AllocOrOomFn)rva_to_va(&mod, rva);
        }
    } else ok = false;

    if (ok && sb_loc_get_ok(&loc, "gpui_layout::gpui_layouts", &ok_s, &ok_e)) {
        size_t ds = 0, de = 0, ss = 0, se = 0;
        if (sb_json_find_field(loc.buf, ok_s, ok_e, "div", &ds, &de) &&
            sb_json_find_field(loc.buf, ok_s, ok_e, "style", &ss, &se)) {
            ok &= sb_json_get_u64(loc.buf, ds, de, "children", &v);       g_gpui.div_children = (size_t)v;
            ok &= sb_json_get_u64(loc.buf, ds, de, "interactivity", &v);  g_gpui.div_interactivity = (size_t)v;
            ok &= sb_json_get_u64(loc.buf, ss, se, "bytes", &v);          g_gpui.style_bytes = (size_t)v;
            ok &= sb_json_get_u64(loc.buf, ss, se, "text_color", &v);     g_gpui.text_color = (size_t)v;
            ok &= sb_json_get_u64(loc.buf, ss, se, "background", &v);     g_gpui.background = (size_t)v;
            ok &= sb_json_get_u64(loc.buf, ss, se, "position", &v);       g_gpui.position = (size_t)v;
            ok &= sb_json_get_u64_arr(loc.buf, ss, se, "corner_radii", g_gpui.corner_radii, 4);
            ok &= sb_json_get_u64_arr(loc.buf, ss, se, "inset", g_gpui.inset, 4);
            g_gpui.has_padding = sb_json_get_u64_arr(loc.buf, ss, se, "padding", g_gpui.padding, 4);
            ok &= sb_json_get_u64_arr(loc.buf, ss, se, "size", g_gpui.size, 2);
        } else ok = false;
    } else ok = false;

    if (sb_loc_get_ok(&loc, "elements::element_layout", &ok_s, &ok_e) &&
        sb_json_get_u64(loc.buf, ok_s, ok_e, "element_id", &v)) {
        g_gpui.element_id = (size_t)v;
    }

    if (sb_loc_get_ok(&loc, "gpui::hover_style", &ok_s, &ok_e) &&
        sb_json_get_u64(loc.buf, ok_s, ok_e, "slot", &v)) {
        g_gpui.hover_slot = (size_t)v;
    }

    if (sb_loc_get_ok(&loc, "svg::svg_builders", &ok_s, &ok_e) &&
        sb_json_get_u64(loc.buf, ok_s, ok_e, "style_box", &v)) {
        g_gpui.svg_style_box = (size_t)v;
    }

    if (!ok) {
        sb_loc_free(&loc);
        sb_log(0, "modern-indicators v3.0.2: required locators missing");
        return false;
    }

    MiScanResult scan;
    memset(&scan, 0, sizeof(scan));
    char cache_buf[2048];
    size_t cache_len = 0;
    if (sb_cache_get(&g_api, "mi_scan_v3", cache_buf, sizeof(cache_buf), &cache_len) &&
        mi_scan_from_json(cache_buf, cache_len, &mod, &scan)) {
        g_scan_cached = 1;
        g_scan_ms = 0;
    } else {
        ULONGLONG t0 = GetTickCount64();
        bool scanned = mi_scan_resolve(&mod, &loc, (uint32_t)g_gpui.background, &scan);
        g_scan_ms = (unsigned long long)(GetTickCount64() - t0);
        g_scan_cached = 0;
        if (!scanned) {
            sb_loc_free(&loc);
            sb_log(0, "modern-indicators v3.0.3: dynamic anchor scan failed");
            return false;
        }
        int jlen = mi_scan_to_json(&scan, cache_buf, sizeof(cache_buf));
        if (jlen > 0) {
            sb_cache_put(&g_api, "mi_scan_v3", cache_buf);
        }
    }

    sb_loc_free(&loc);

    g_gpui.ch_func         = rva_to_va(&mod, scan.ch_func);
    g_gpui.dm_func         = rva_to_va(&mod, scan.dm_func);
    g_gpui.vu_func         = rva_to_va(&mod, scan.vu_func);
    g_gpui.svg_into_any    = rva_to_va(&mod, scan.svg_into_any);
    g_gpui.svg_core        = rva_to_va(&mod, scan.svg_core);
    g_gpui.div_req_layout  = rva_to_va(&mod, scan.div_req_layout);
    g_gpui.li_render       = rva_to_va(&mod, scan.li_render);
    g_gpui.el_bg           = rva_to_va(&mod, scan.el_bg);
    g_gpui.li_is_hovered   = rva_to_va(&mod, scan.li_is_hovered);
    g_gpui.unread_pill     = rva_to_va(&mod, scan.unread_pill);
    g_gpui.ley_ch_func     = rva_to_va(&mod, scan.ley_ch_func);
    g_gpui.ley_row_style   = rva_to_va(&mod, scan.ley_row_style);
    g_gpui.ley_unread_pill = rva_to_va(&mod, scan.ley_unread_pill);
    g_gpui.ley_ch_icon     = rva_to_va(&mod, scan.ley_ch_icon);
    g_gpui.ley_vu_row      = rva_to_va(&mod, scan.ley_vu_row);
    g_gpui.ley_vu_collapsed= rva_to_va(&mod, scan.ley_vu_collapsed);
    g_gpui.ley_vu_hangout  = rva_to_va(&mod, scan.ley_vu_hangout);
    g_gpui.ley_vu_audience = rva_to_va(&mod, scan.ley_vu_audience);
    g_gpui.ley_el_new      = (LeyElNewFn)rva_to_va(&mod, scan.ley_el_new);
    g_gpui.ley_el_style_mut= (LeyElStyleMutFn)rva_to_va(&mod, scan.ley_el_style_mut);
    g_gpui.ley_el_child    = (LeyElChildFn)rva_to_va(&mod, scan.ley_el_child);
    g_gpui.ley_el_make_mut = (LeyElMakeMutFn)rva_to_va(&mod, scan.ley_el_make_mut);
    g_gpui.ley_el_set_hover= (LeyElSetHoverFn)rva_to_va(&mod, scan.ley_el_set_hover);

    g_gpui.ch_fn_beg       = scan.ch_fn_beg;
    g_gpui.ch_fn_end       = scan.ch_fn_end;
    g_gpui.up_helper_beg   = scan.up_helper_beg;
    g_gpui.up_helper_end   = scan.up_helper_end;
    g_gpui.ley_ch_beg      = scan.ley_ch_beg;
    g_gpui.ley_ch_end      = scan.ley_ch_end;
    g_gpui.ley_up_alt_beg  = scan.ley_up_alt_beg;
    g_gpui.ley_up_alt_end  = scan.ley_up_alt_end;

    g_gpui.svg_path_off        = scan.svg_path_off;
    g_gpui.drawable_div_off    = scan.drawable_div_off;
    g_gpui.listitem_id_off     = scan.listitem_id_off;
    g_gpui.vu_ch_id_off        = scan.vu_ch_id_off;
    g_gpui.dm_ch_id_off        = scan.dm_ch_id_off;
    g_gpui.dm_selected_off     = scan.dm_selected_off;
    g_gpui.ch_id_off           = scan.ch_id_off;
    g_gpui.ch_mention_off      = scan.ch_mention_off;
    g_gpui.ch_type_off         = scan.ch_type_off;
    g_gpui.ch_unread_off       = scan.ch_unread_off;
    g_gpui.ch_muted_off        = scan.ch_muted_off;
    g_gpui.ch_ctx_off          = scan.ch_ctx_off;
    g_gpui.ch_selected_off     = scan.ch_selected_off;
    g_gpui.ley_ch_id_off       = scan.ley_ch_id_off;
    g_gpui.ley_ch_mention_off  = scan.ley_ch_mention_off;
    g_gpui.ley_ch_type_off     = scan.ley_ch_type_off;
    g_gpui.ley_ch_unread_off   = scan.ley_ch_unread_off;
    g_gpui.ley_ch_muted_off    = scan.ley_ch_muted_off;
    g_gpui.ley_ch_selected_off = scan.ley_ch_selected_off;
    g_gpui.ley_ch_connected_off= scan.ley_ch_connected_off;

    if (g_gpui.element_id > 0) {
        g_gpui.eid_key_off = g_gpui.element_id + 0x08u;
        g_gpui.eid_ptr_off = g_gpui.element_id + 0x18u;
        g_gpui.eid_len_off = g_gpui.element_id + 0x20u;
    }

    return g_gpui.div_new && g_gpui.div_into_any && g_gpui.div_push_any &&
           (g_gpui.ch_func || g_gpui.dm_func || g_gpui.ley_ch_func);
}

static uint8_t lookup_state(const IdState* arr, size_t len, uint64_t id) {
    if (id < MIN_SNOWFLAKE) return 0;
    for (size_t i = 0; i < len; i++) {
        if (arr[i].id == id) return arr[i].state;
    }
    return 0;
}

static inline void st_put_u8(uint8_t* st, size_t off, uint8_t v) {
    if (off + 1 <= g_gpui.style_bytes) st[off] = v;
}
static inline void st_put_u64(uint8_t* st, size_t off, uint64_t v) {
    if (off + 8 <= g_gpui.style_bytes) memcpy(st + off, &v, 8);
}
static inline void st_sub_px_clamped(uint8_t* st, size_t off, float delta) {
    if (off + 8 > g_gpui.style_bytes) return;
    uint64_t raw = 0;
    memcpy(&raw, st + off, 8);
    if ((raw & 0xFFFFFFFFULL) == 0) {
        uint32_t bits = (uint32_t)(raw >> 32);
        float cur = 0.0f;
        memcpy(&cur, &bits, sizeof(cur));
        if (cur > 0.0f) {
            float next = (cur > delta) ? (cur - delta) : 0.0f;
            st_put_u64(st, off, gpui_px(next));
        }
    }
}
static inline void st_solid_bg(uint8_t* st, size_t off, const float hsla[4]) {
    if (off + 0x48 <= g_gpui.style_bytes) {
        uint64_t tag = 0;
        memcpy(st + off, &tag, 8);
        memcpy(st + off + 8, hsla, 16);
        memset(st + off + 0x18, 0, 48);
    }
}

static void ensure_default_style_template(void) {
    if (InterlockedCompareExchange(&g_default_style_ready, 0, 0) != 0) return;
    if (g_gpui.style_bytes == 0 || g_gpui.style_bytes > sizeof(g_default_style)) return;
    RawDiv tmp;
    memset(&tmp, 0, sizeof(tmp));
    g_gpui.div_new(&tmp, g_gpui.caller_loc);
    uint8_t* st = g_gpui.div_style_mut(&tmp);
    if (st) {
        memcpy(g_default_style, st, g_gpui.style_bytes);
        InterlockedExchange(&g_default_style_ready, 1);
    }
}

static void validate_element_id_offset(void) {
    if (!g_gpui.div_new || !g_gpui.div_style_mut || !g_gpui.div_interactivity || !g_gpui.element_id) return;
    RawDiv tmp;
    memset(&tmp, 0, sizeof(tmp));
    g_gpui.div_new(&tmp, g_gpui.caller_loc);
    (void)g_gpui.div_style_mut(&tmp);
    uint8_t* inter = NULL;
    memcpy(&inter, (uint8_t*)&tmp + g_gpui.div_interactivity, sizeof(inter));
    if (!inter || inter[g_gpui.element_id] != 0xFF) {
        sb_log(1, "modern-indicators v3.0.2: element_id validation failed, disabling inline IDs");
        g_gpui.element_id = 0;
        g_gpui.eid_key_off = 0;
        g_gpui.eid_ptr_off = 0;
        g_gpui.eid_len_off = 0;
    }
}

static void attach_hover_bg(RawDiv* outer, const float hover_hsla[4]) {
    if (hover_hsla[3] <= 0.001f) return;
    if (!g_gpui.alloc_or_oom || !g_gpui.hover_slot || !g_gpui.div_interactivity) return;
    ensure_default_style_template();
    if (InterlockedCompareExchange(&g_default_style_ready, 0, 0) == 0) return;

    uint8_t* inter = NULL;
    memcpy(&inter, (uint8_t*)outer + g_gpui.div_interactivity, sizeof(inter));
    if (!inter) return;

    uint8_t** slot_ptr = (uint8_t**)(inter + g_gpui.hover_slot);
    if (*slot_ptr != NULL) return;

    uint8_t* hst = g_gpui.alloc_or_oom(8, g_gpui.style_bytes);
    if (!hst) return;
    memcpy(hst, g_default_style, g_gpui.style_bytes);
    st_solid_bg(hst, g_gpui.background, hover_hsla);
    *slot_ptr = hst;
}

static void wrap_row_any(RawAnyElement* sret, uint8_t state, const Config* cfg, const char* id_prefix, size_t id_len, uint64_t id_key, bool allow_hover, bool force_hover_bg) {
    if (!sret || !cfg->enabled) return;

    const float* border_hsla = NULL;
    const float* bg_hsla = NULL;
    const float* hover_hsla = NULL;

    if (state >= 1 && state <= 4) {
        const StateStyle* ss = &cfg->st[state - 1];
        border_hsla = ss->border_hsla;
        bg_hsla = ss->bg_hsla;
        hover_hsla = ss->hover_hsla;
    } else {
        hover_hsla = cfg->normal_hover_hsla;
    }

    if (force_hover_bg && hover_hsla && hover_hsla[3] > 0.001f) {
        bg_hsla = hover_hsla;
    }

    bool has_id = (g_gpui.element_id != 0 && g_gpui.div_interactivity != 0 && id_prefix != NULL);
    bool has_bg = bg_hsla && bg_hsla[3] > 0.001f;
    bool has_bar = border_hsla && cfg->border_px > 0.1f && border_hsla[3] > 0.001f;
    bool has_hover = allow_hover && hover_hsla && hover_hsla[3] > 0.001f && has_id;
    if (!has_bg && !has_bar && !has_hover) return;

    RawAnyElement orig = *sret;

    RawDiv d0, d1, outer;
    memset(&d0, 0, sizeof(d0));
    g_gpui.div_new(&d0, g_gpui.caller_loc);
    memset(&d1, 0, sizeof(d1));
    g_gpui.div_flex(&d1, &d0);
    memset(&outer, 0, sizeof(outer));
    g_gpui.div_flex_col(&outer, &d1);

    uint8_t* st = g_gpui.div_style_mut(&outer);
    if (!st) { *sret = orig; return; }

    if (has_id) {
        uint8_t* inter = NULL;
        memcpy(&inter, (uint8_t*)&outer + g_gpui.div_interactivity, sizeof(inter));
        if (inter && inter[g_gpui.element_id] == 0xFF) {
            RawElementId eid;
            memset(&eid, 0, sizeof(eid));
            eid.tag = 5;
            eid.key = id_key;
            eid.ss_tag = 0x18;
            eid.ss_ptr = id_prefix;
            eid.ss_len = id_len;
            memcpy(inter + g_gpui.element_id, &eid, sizeof(eid));
        }
    }

    st_put_u64(st, g_gpui.size[0], W_FULL);
    uint64_t rad = gpui_px(cfg->rounding_px);
    for (int i = 0; i < 4; i++) st_put_u64(st, g_gpui.corner_radii[i], rad);
    if (has_bg) st_solid_bg(st, g_gpui.background, bg_hsla);
    if (has_hover) attach_hover_bg(&outer, hover_hsla);

    g_gpui.div_push_any((uint8_t*)&outer + g_gpui.div_children, &orig);

    if (has_bar) {
        RawDiv bar, combined;
        memset(&bar, 0, sizeof(bar));
        g_gpui.div_new(&bar, g_gpui.caller_loc);
        uint8_t* bst = g_gpui.div_style_mut(&bar);
        if (bst) {
            st_put_u8(bst, g_gpui.position, 1);
            st_put_u64(bst, g_gpui.inset[0], gpui_px(0.0f));
            st_put_u64(bst, g_gpui.inset[2], gpui_px(0.0f));
            st_put_u64(bst, g_gpui.inset[3], gpui_px(1.0f));
            st_put_u64(bst, g_gpui.size[0], gpui_px(cfg->border_px));
            st_solid_bg(bst, g_gpui.background, border_hsla);
        }
        memset(&combined, 0, sizeof(combined));
        g_gpui.div_child_div(&combined, &outer, &bar);
        g_gpui.div_into_any(sret, &combined);
    } else {
        g_gpui.div_into_any(sret, &outer);
    }
}

static bool shared_string_view(const uint8_t* ss, const char** out_ptr, size_t* out_len) {
    if (!ss || (uintptr_t)ss < 0x10000) return false;
    uint8_t tag = ss[0];
    if (tag < 0x18) {
        *out_ptr = (const char*)(ss + 1);
        *out_len = (size_t)tag;
        return true;
    }
    if (tag == 0x18 || tag == 0x19) {
        uintptr_t p = 0;
        size_t len = 0;
        memcpy(&p, ss + 8, sizeof(p));
        memcpy(&len, ss + 16, sizeof(len));
        if (p < 0x10000 || len >= 4096) return false;
        *out_ptr = (tag == 0x18) ? (const char*)p : (const char*)(p + 0x10);
        *out_len = len;
        return true;
    }
    return false;
}

static bool shared_string_eq(const uint8_t* ss, const char* lit, size_t lit_len) {
    const char* p = NULL;
    size_t len = 0;
    if (!shared_string_view(ss, &p, &len)) return false;
    return len == lit_len && memcmp(p, lit, lit_len) == 0;
}

static inline char ascii_lower(char c) {
    return (c >= 'A' && c <= 'Z') ? (char)(c + ('a' - 'A')) : c;
}

static bool mem_contains_ci(const char* hay, size_t hay_len, const char* needle) {
    size_t nlen = strlen(needle);
    if (!hay || nlen == 0 || hay_len < nlen) return false;
    for (size_t i = 0; i + nlen <= hay_len; i++) {
        size_t j = 0;
        while (j < nlen && ascii_lower(hay[i + j]) == ascii_lower(needle[j])) j++;
        if (j == nlen) return true;
    }
    return false;
}

static void record_ch_render_state(uint64_t id, uint8_t state, bool is_connected, bool is_sel) {
    if (id < MIN_SNOWFLAKE) return;
    AcquireSRWLockExclusive(&g_lock);
    for (size_t i = 0; i < g_ch_cache_len; i++) {
        if (g_ch_cache[i].id == id) {
            g_ch_cache[i].state = state;
            g_ch_cache[i].is_connected = is_connected ? 1 : 0;
            g_ch_cache[i].is_sel = is_sel ? 1 : 0;
            ReleaseSRWLockExclusive(&g_lock);
            return;
        }
    }
    size_t idx = (g_ch_cache_len < MAX_CH_CACHE) ? g_ch_cache_len++ : (size_t)(id % MAX_CH_CACHE);
    g_ch_cache[idx].id = id;
    g_ch_cache[idx].state = state;
    g_ch_cache[idx].is_connected = is_connected ? 1 : 0;
    g_ch_cache[idx].is_sel = is_sel ? 1 : 0;
    g_ch_cache[idx].pad = 0;
    ReleaseSRWLockExclusive(&g_lock);
}

static bool lookup_ch_render_state_and_cfg(uint64_t id, ChRenderState* out_st, Config* out_cfg) {
    bool found = false;
    AcquireSRWLockShared(&g_lock);
    *out_cfg = g_cfg;
    for (size_t i = 0; i < g_ch_cache_len; i++) {
        if (g_ch_cache[i].id == id) {
            *out_st = g_ch_cache[i];
            found = true;
            break;
        }
    }
    ReleaseSRWLockShared(&g_lock);
    return found;
}

static void* listitem_render_detour(void* sret, uint8_t* item, void* window, void* cx) {
    bool in_ch = false;
    if (InterlockedCompareExchange(&g_live, 0, 0) != 0 && item) {
        AcquireSRWLockShared(&g_lock);
        int en = g_cfg.enabled;
        ReleaseSRWLockShared(&g_lock);
        if (en && shared_string_eq(item + g_gpui.listitem_id_off, "sidebar-channel", 15)) {
            in_ch = true;
        }
    }
    int prev = g_tls_in_channel_listitem;
    if (in_ch) g_tls_in_channel_listitem = 1;
    void* ret = g_orig_li_render(sret, item, window, cx);
    g_tls_in_channel_listitem = prev;
    return ret;
}

static void* el_bg_detour(void* el, const float* hsla) {
    if (g_tls_in_channel_listitem != 0) {
        InterlockedIncrement64(&g_stat_pill_stripped);
        return el;
    }
    return g_orig_el_bg(el, hsla);
}

static uint8_t li_is_hovered_detour(const void* a1, const void* a2, const void* a3) {
    uint8_t hov = g_orig_li_is_hovered(a1, a2, a3);
    if (g_tls_in_channel_listitem != 0 && g_tls_layout_ch_id >= MIN_SNOWFLAKE) {
        uint64_t cur_voice = (uint64_t)InterlockedCompareExchange64(&g_native_voice_id, 0, 0);
        if (cur_voice == 0) cur_voice = (uint64_t)InterlockedCompareExchange64(&g_js_voice_id, 0, 0);
        if (cur_voice >= MIN_SNOWFLAKE && g_tls_layout_ch_id == cur_voice) {
            LONG nv = (hov & 1) ? 1 : 0;
            LONG prev = InterlockedExchange(&g_native_voice_hovered, nv);
            if (prev != nv && g_api.redraw) {
                g_api.redraw(g_api.context);
            }
        }
    }
    return hov;
}

static void* div_req_layout_detour(void* drawable_div, void* window, void* out_or_cx) {
    bool pushed = false;
    bool pushed_cid = false;
    uint64_t prev_layout_cid = 0;
    int prev_tint = 0, prev_svg_idx = 0, prev_first_conn = 0;
    float prev_hsla[4] = {0}, prev_conn_hsla[4] = {0};

    if (InterlockedCompareExchange(&g_live, 0, 0) != 0 && drawable_div &&
        g_gpui.div_interactivity && g_gpui.eid_ptr_off >= 8 &&
        g_gpui.eid_len_off && g_gpui.eid_key_off) {
        uint8_t* inter = NULL;
        memcpy(&inter, (uint8_t*)drawable_div + g_gpui.drawable_div_off + g_gpui.div_interactivity, sizeof(inter));
        if ((uintptr_t)inter >= 0x10000) {
            uint8_t ss_tag = *(const uint8_t*)(inter + g_gpui.eid_ptr_off - 8);
            if (ss_tag == 0x18) {
                const char* p = NULL;
                size_t l = 0;
                memcpy(&p, inter + g_gpui.eid_ptr_off, 8);
                memcpy(&l, inter + g_gpui.eid_len_off, 8);
                if (l == 5 && (uintptr_t)p >= 0x10000 && memcmp(p, "mi-ch", 5) == 0) {
                    InterlockedIncrement64(&g_stat_drl_hits);
                    uint64_t ch_id = 0;
                    memcpy(&ch_id, inter + g_gpui.eid_key_off, 8);
                    pushed_cid = true;
                    prev_layout_cid = g_tls_layout_ch_id;
                    g_tls_layout_ch_id = ch_id;

                    ChRenderState cst;
                    Config cfg_copy;
                    if (lookup_ch_render_state_and_cfg(ch_id, &cst, &cfg_copy) &&
                        cfg_copy.enabled && cfg_copy.tint_icons && cst.state > 0 && cst.state <= 4) {
                        pushed = true;
                        prev_tint = g_tls_tint_active;
                        prev_svg_idx = g_tls_svg_idx;
                        prev_first_conn = g_tls_first_svg_connected;
                        memcpy(prev_hsla, g_tls_tint_hsla, sizeof(prev_hsla));
                        memcpy(prev_conn_hsla, g_tls_connected_hsla, sizeof(prev_conn_hsla));

                        g_tls_tint_active = 1;
                        g_tls_svg_idx = 0;
                        memcpy(g_tls_tint_hsla, cfg_copy.st[cst.state - 1].border_hsla, sizeof(g_tls_tint_hsla));
                        if (cst.is_connected && cst.is_sel) {
                            g_tls_first_svg_connected = 1;
                            memcpy(g_tls_connected_hsla, cfg_copy.st[3].border_hsla, sizeof(g_tls_connected_hsla));
                        } else {
                            g_tls_first_svg_connected = 0;
                        }
                    }
                }
            }
        }
    }

    void* ret = g_orig_div_req_layout(drawable_div, window, out_or_cx);

    if (pushed_cid) {
        g_tls_layout_ch_id = prev_layout_cid;
    }
    if (pushed) {
        g_tls_tint_active = prev_tint;
        g_tls_svg_idx = prev_svg_idx;
        g_tls_first_svg_connected = prev_first_conn;
        memcpy(g_tls_tint_hsla, prev_hsla, sizeof(prev_hsla));
        memcpy(g_tls_connected_hsla, prev_conn_hsla, sizeof(prev_conn_hsla));
    }
    return ret;
}

static void* svg_into_any_detour(RawAnyElement* sret, void* svg) {
    if (g_tls_tint_active && svg && g_gpui.svg_style_box && g_gpui.text_color) {
        uint8_t* style = NULL;
        memcpy(&style, (uint8_t*)svg + g_gpui.svg_style_box, sizeof(style));
        if ((uintptr_t)style >= 0x10000 && g_gpui.text_color + 20 <= g_gpui.style_bytes) {
            const float* use_hsla = g_tls_tint_hsla;
            if (g_tls_first_svg_connected) {
                const char* path = NULL;
                size_t plen = 0;
                bool is_speaker = false;
                if (shared_string_view((const uint8_t*)svg + g_gpui.svg_path_off, &path, &plen)) {
                    is_speaker = mem_contains_ci(path, plen, "voice") ||
                                 mem_contains_ci(path, plen, "stage") ||
                                 mem_contains_ci(path, plen, "speaker");
                } else {
                    is_speaker = (g_tls_svg_idx == 0);
                }
                if (is_speaker) use_hsla = g_tls_connected_hsla;
            }
            uint32_t tag = 1;
            memcpy(style + g_gpui.text_color, &tag, 4);
            memcpy(style + g_gpui.text_color + 4, use_hsla, 16);
            InterlockedIncrement64(&g_stat_svg_tinted);
        }
        g_tls_svg_idx++;
    }
    return g_orig_svg_into_any(sret, svg);
}

static inline bool in_rva_range(uintptr_t rva, uint32_t beg, uint32_t end) {
    return beg != 0 && end > beg && rva >= (uintptr_t)beg && rva < (uintptr_t)end;
}

static void* unread_pill_detour(RawDiv* sret, uint8_t relevant, void* app) {
    if (InterlockedCompareExchange(&g_live, 0, 0) != 0 && sret && g_gpui.div_new) {
        uintptr_t ret_addr = (uintptr_t)__builtin_return_address(0);
        uintptr_t ret_rva = (ret_addr >= g_gpui.mod_base) ? (ret_addr - g_gpui.mod_base) : 0;
        InterlockedIncrement64(&g_stat_up_calls);
        InterlockedExchange64(&g_last_up_ret_rva, (LONG64)ret_rva);
        if (g_tls_in_channel_row != 0 ||
            in_rva_range(ret_rva, g_gpui.ch_fn_beg, g_gpui.ch_fn_end) ||
            in_rva_range(ret_rva, g_gpui.up_helper_beg, g_gpui.up_helper_end)) {
            AcquireSRWLockShared(&g_lock);
            int en = g_cfg.enabled;
            ReleaseSRWLockShared(&g_lock);
            if (en) {
                memset(sret, 0, sizeof(RawDiv));
                g_gpui.div_new(sret, g_gpui.caller_loc);
                uint8_t* st = g_gpui.div_style_mut ? g_gpui.div_style_mut(sret) : NULL;
                if (st) {
                    st_put_u64(st, g_gpui.size[0], gpui_px(0.0f));
                    st_put_u64(st, g_gpui.size[1], gpui_px(0.0f));
                }
                InterlockedIncrement64(&g_stat_unread_pill_hidden);
                return sret;
            }
        }
    }
    return g_orig_unread_pill(sret, relevant, app);
}

static void* style_leyline_row_ex(void* row, uint8_t state, const Config* cfg,
                                  bool allow_hover, bool force_hover_bg, bool force_w_full) {
    if (!row || !cfg->enabled || !g_gpui.ley_el_style_mut) return row;

    const float* border_hsla = NULL;
    const float* bg_hsla = NULL;
    const float* hover_hsla = NULL;

    if (state >= 1 && state <= 4) {
        const StateStyle* ss = &cfg->st[state - 1];
        border_hsla = ss->border_hsla;
        bg_hsla = ss->bg_hsla;
        hover_hsla = ss->hover_hsla;
    } else {
        hover_hsla = cfg->normal_hover_hsla;
    }

    if (force_hover_bg && hover_hsla && hover_hsla[3] > 0.001f) {
        bg_hsla = hover_hsla;
    }

    bool has_bg = bg_hsla && bg_hsla[3] > 0.001f;
    bool has_bar = border_hsla && cfg->border_px > 0.1f && border_hsla[3] > 0.001f;
    bool has_hover = allow_hover && hover_hsla && hover_hsla[3] > 0.001f;
    if (!has_bg && !has_bar && !has_hover) return row;

    uint8_t* st = g_gpui.ley_el_style_mut(&row);
    if (st) {
        if (force_w_full) st_put_u64(st, g_gpui.size[0], W_FULL);
        uint64_t rad = gpui_px(cfg->rounding_px);
        for (int i = 0; i < 4; i++) st_put_u64(st, g_gpui.corner_radii[i], rad);
        if (has_bg) st_solid_bg(st, g_gpui.background, bg_hsla);
    }

    if (has_hover && g_gpui.ley_el_make_mut && g_gpui.ley_el_set_hover &&
        g_gpui.style_bytes > 0 && g_gpui.style_bytes <= sizeof(g_default_style)) {
        ensure_default_style_template();
        if (InterlockedCompareExchange(&g_default_style_ready, 0, 0) != 0) {
            uint8_t hst[1024];
            memcpy(hst, g_default_style, g_gpui.style_bytes);
            st_solid_bg(hst, g_gpui.background, hover_hsla);
            void* inner = g_gpui.ley_el_make_mut(&row);
            if (inner) g_gpui.ley_el_set_hover(inner, hst);
        }
    }

    if (has_bar && g_gpui.ley_el_new && g_gpui.ley_el_child) {
        void* bar = g_gpui.ley_el_new();
        if (bar) {
            uint8_t* bst = g_gpui.ley_el_style_mut(&bar);
            if (bst) {
                st_put_u8(bst, g_gpui.position, 1);
                st_put_u64(bst, g_gpui.inset[0], gpui_px(0.0f));
                st_put_u64(bst, g_gpui.inset[2], gpui_px(0.0f));
                st_put_u64(bst, g_gpui.inset[3], gpui_px(1.0f));
                st_put_u64(bst, g_gpui.size[0], gpui_px(cfg->border_px));
                st_solid_bg(bst, g_gpui.background, border_hsla);
            }
            row = g_gpui.ley_el_child(row, bar);
        }
    }
    return row;
}

static void* style_leyline_row(void* row, uint8_t state, const Config* cfg) {
    return style_leyline_row_ex(row, state, cfg, true, false, false);
}

static void* style_leyline_voice_subrow(void* row, uint64_t ch_id, bool force_w_full) {
    if (!row || InterlockedCompareExchange(&g_live, 0, 0) == 0 || ch_id < MIN_SNOWFLAKE) {
        return row;
    }
    uint64_t connected = (uint64_t)InterlockedCompareExchange64(&g_native_voice_id, 0, 0);
    if (connected == 0) connected = (uint64_t)InterlockedCompareExchange64(&g_js_voice_id, 0, 0);
    if (ch_id != connected) return row;

    Config cfg_copy;
    AcquireSRWLockShared(&g_lock);
    cfg_copy = g_cfg;
    ReleaseSRWLockShared(&g_lock);
    if (!cfg_copy.enabled || !cfg_copy.style_voice_users) return row;

    uint8_t vu_state = (InterlockedCompareExchange(&g_native_voice_selected, 0, 0) != 0) ? 2 : 4;
    bool vu_force_hover = (InterlockedCompareExchange(&g_native_voice_hovered, 0, 0) != 0);
    row = style_leyline_row_ex(row, vu_state, &cfg_copy, false, vu_force_hover, force_w_full);
    if (g_gpui.has_padding && g_gpui.ley_el_new && g_gpui.ley_el_child && g_gpui.ley_el_style_mut) {
        uint8_t* rst = g_gpui.ley_el_style_mut(&row);
        if (rst) {
            st_sub_px_clamped(rst, g_gpui.padding[1], 8.0f);
        }
        void* outer = g_gpui.ley_el_new();
        if (outer) {
            uint8_t* ost = g_gpui.ley_el_style_mut(&outer);
            if (ost) {
                st_put_u64(ost, g_gpui.size[0], W_FULL);
                st_put_u64(ost, g_gpui.padding[1], gpui_px(8.0f));
            }
            row = g_gpui.ley_el_child(outer, row);
        }
    }
    InterlockedIncrement64(&g_stat_vu_styled);
    return row;
}

static void* ley_vu_row_detour(void* a0, void* a1, void* a2, void* a3,
                               uintptr_t s0, const void* ch_entry, uintptr_t user_idx,
                               uintptr_t s3, uintptr_t s4, uintptr_t s5, uintptr_t s6, uintptr_t s7) {
    uint64_t ch_id = 0;
    if ((uintptr_t)ch_entry >= 0x10000 && g_gpui.vu_ch_id_off) {
        ch_id = *(const uint64_t*)((const uint8_t*)ch_entry + g_gpui.vu_ch_id_off);
    }
    void* row = g_orig_ley_vu_row(a0, a1, a2, a3, s0, ch_entry, user_idx, s3, s4, s5, s6, s7);
    return style_leyline_voice_subrow(row, ch_id, true);
}

static void* ley_vu_collapsed_detour(void* a0, void* a1, void* a2, const void* ch_entry,
                                     uintptr_t s0, uintptr_t s1) {
    uint64_t ch_id = 0;
    if ((uintptr_t)ch_entry >= 0x10000 && g_gpui.vu_ch_id_off) {
        ch_id = *(const uint64_t*)((const uint8_t*)ch_entry + g_gpui.vu_ch_id_off);
    }
    void* row = g_orig_ley_vu_collapsed(a0, a1, a2, ch_entry, s0, s1);
    return style_leyline_voice_subrow(row, ch_id, true);
}

static void* ley_vu_hangout_detour(void* a0, void* a1, void* a2, void* a3,
                                   uint64_t ch_id, uintptr_t s1, uintptr_t s2, uintptr_t s3) {
    void* row = g_orig_ley_vu_hangout(a0, a1, a2, a3, ch_id, s1, s2, s3);
    return style_leyline_voice_subrow(row, ch_id, true);
}

static void* ley_vu_audience_detour(uint64_t ch_id, uint32_t count, void* theme) {
    void* row = g_orig_ley_vu_audience(ch_id, count, theme);
    return style_leyline_voice_subrow(row, ch_id, true);
}

static void* leyline_row_style_detour(const LeyRowStyleCfg* cfg, void* el) {
    if (g_tls_in_ley_ch_row != 0 && cfg != NULL) {
        LeyRowStyleCfg mod = *cfg;
        mod.has_bg = 0;
        mod.has_hover_bg = 0;
        mod.has_active_bg = 0;
        if (cfg->has_bg != 0) {
            InterlockedIncrement64(&g_stat_ley_pill_stripped);
        }
        return g_orig_ley_row_style(&mod, el);
    }
    return g_orig_ley_row_style(cfg, el);
}

static void* leyline_unread_pill_detour(uint32_t color_rgba, float height) {
    InterlockedIncrement64(&g_stat_ley_up_calls);
    if (InterlockedCompareExchange(&g_live, 0, 0) != 0 && g_gpui.ley_el_new && g_gpui.ley_el_style_mut) {
        uintptr_t ret_addr = (uintptr_t)__builtin_return_address(0);
        uintptr_t ret_rva = (ret_addr >= g_gpui.mod_base) ? (ret_addr - g_gpui.mod_base) : 0;
        if (g_tls_in_ley_ch_row != 0 ||
            in_rva_range(ret_rva, g_gpui.ley_ch_beg, g_gpui.ley_ch_end) ||
            in_rva_range(ret_rva, g_gpui.ley_up_alt_beg, g_gpui.ley_up_alt_end)) {
            AcquireSRWLockShared(&g_lock);
            int en = g_cfg.enabled;
            ReleaseSRWLockShared(&g_lock);
            if (en) {
                void* empty = g_gpui.ley_el_new();
                if (empty) {
                    uint8_t* st = g_gpui.ley_el_style_mut(&empty);
                    if (st) {
                        st_put_u64(st, g_gpui.size[0], gpui_px(0.0f));
                        st_put_u64(st, g_gpui.size[1], gpui_px(0.0f));
                    }
                    InterlockedIncrement64(&g_stat_ley_up_hidden);
                    return empty;
                }
            }
        }
    }
    return g_orig_ley_unread_pill(color_rgba, height);
}

static void* ley_ch_icon_detour(void* a0, void* a1, uintptr_t a2, uintptr_t a3, uintptr_t s4, uintptr_t s5) {
    void* icon_el = g_orig_ley_ch_icon(a0, a1, a2, a3, s4, s5);
    if (g_tls_in_ley_ch_row != 0 && g_tls_tint_active != 0 && icon_el != NULL &&
        g_gpui.ley_el_style_mut != NULL && g_gpui.text_color + 20 <= g_gpui.style_bytes) {
        const float* use_hsla = g_tls_first_svg_connected ? g_tls_connected_hsla : g_tls_tint_hsla;
        uint8_t* st = g_gpui.ley_el_style_mut(&icon_el);
        if (st) {
            uint32_t tag = 1;
            memcpy(st + g_gpui.text_color, &tag, 4);
            memcpy(st + g_gpui.text_color + 4, use_hsla, 16);
            InterlockedIncrement64(&g_stat_svg_tinted);
        }
        g_tls_svg_idx++;
    }
    return icon_el;
}

static void* leyline_ch_row_detour(void* a0, void* a1, void* a2, void* a3,
                                   uintptr_t s0, uintptr_t s1, uintptr_t s2) {
    InterlockedIncrement64(&g_stat_ley_calls);
    uint64_t ch_id = 0;
    uint16_t ch_type = 0;
    uint8_t state = 0;
    Config cfg_copy;
    memset(&cfg_copy, 0, sizeof(cfg_copy));
    bool active = false;
    bool is_connected = false;
    bool is_sel_flag = false;

    if (InterlockedCompareExchange(&g_live, 0, 0) != 0 && a0 != NULL) {
        const uint8_t* p = (const uint8_t*)a0;
        ch_id = *(const uint64_t*)(p + g_gpui.ley_ch_id_off);
        if (ch_id >= MIN_SNOWFLAKE) {
            uint32_t mentions      = *(const uint32_t*)(p + g_gpui.ley_ch_mention_off);
            ch_type                = *(const uint16_t*)(p + g_gpui.ley_ch_type_off);
            uint8_t is_unread      = *(const uint8_t*)(p + g_gpui.ley_ch_unread_off);
            uint8_t is_muted       = *(const uint8_t*)(p + g_gpui.ley_ch_muted_off);
            uint8_t is_sel         = *(const uint8_t*)(p + g_gpui.ley_ch_selected_off);
            uint8_t is_conn_native = *(const uint8_t*)(p + g_gpui.ley_ch_connected_off);
            is_sel_flag = (is_sel != 0);

            if (ch_type < 32) {
                InterlockedOr(&g_ley_type_mask, (LONG)(1U << ch_type));
            }

            is_connected = (ch_type == 2 || ch_type == 13) &&
                           (is_conn_native != 0 || ch_id == (uint64_t)InterlockedCompareExchange64(&g_js_voice_id, 0, 0));
            if (is_connected) {
                InterlockedExchange64(&g_native_voice_id, (LONG64)ch_id);
                InterlockedExchange(&g_native_voice_selected, is_sel_flag ? 1 : 0);
            }

            AcquireSRWLockShared(&g_lock);
            cfg_copy = g_cfg;
            uint8_t js_st = (!is_muted) ? lookup_state(g_ch_states, g_ch_state_len, ch_id) : 0;
            ReleaseSRWLockShared(&g_lock);

            if (is_sel_flag) state = 2;
            else if (is_connected) state = 4;
            else if (mentions > 0 || js_st == 3) state = 3;
            else if ((is_unread && !is_muted) || js_st == 1) state = 1;
            else state = 0;

            active = (cfg_copy.enabled != 0) && (ch_type != 4);
        }
    }

    int prev_in_ley = g_tls_in_ley_ch_row;
    int prev_tint = g_tls_tint_active;
    int prev_svg_idx = g_tls_svg_idx;
    int prev_first_conn = g_tls_first_svg_connected;
    float prev_hsla[4];
    float prev_conn_hsla[4];
    memcpy(prev_hsla, g_tls_tint_hsla, sizeof(prev_hsla));
    memcpy(prev_conn_hsla, g_tls_connected_hsla, sizeof(prev_conn_hsla));

    if (active) {
        g_tls_in_ley_ch_row = 1;
        if (state > 0 && cfg_copy.tint_icons) {
            g_tls_tint_active = 1;
            g_tls_svg_idx = 0;
            memcpy(g_tls_tint_hsla, cfg_copy.st[state - 1].border_hsla, sizeof(g_tls_tint_hsla));
            if (is_connected && is_sel_flag) {
                g_tls_first_svg_connected = 1;
                memcpy(g_tls_connected_hsla, cfg_copy.st[3].border_hsla, sizeof(g_tls_connected_hsla));
            } else {
                g_tls_first_svg_connected = 0;
            }
        }
    }

    void* row = g_orig_ley_ch(a0, a1, a2, a3, s0, s1, s2);

    g_tls_in_ley_ch_row = prev_in_ley;
    g_tls_tint_active = prev_tint;
    g_tls_svg_idx = prev_svg_idx;
    g_tls_first_svg_connected = prev_first_conn;
    memcpy(g_tls_tint_hsla, prev_hsla, sizeof(prev_hsla));
    memcpy(g_tls_connected_hsla, prev_conn_hsla, sizeof(prev_conn_hsla));

    if (active && row != NULL && ch_id >= MIN_SNOWFLAKE && ch_type != 4) {
        row = style_leyline_row(row, state, &cfg_copy);
        if (state > 0) {
            InterlockedIncrement64(&g_stat_ley_styled);
            if (state == 1) InterlockedIncrement64(&g_stat_ley_unread);
        }
    }
    return row;
}

static void* channel_row_detour(void* sret, void* a1, void* a2, void* a3,
                                uintptr_t s0, uintptr_t s1, uintptr_t s2, uintptr_t s3) {
    InterlockedIncrement64(&g_stat_ch_calls);
    uint64_t ch_id = 0;
    uint16_t ch_type = 0;
    uint8_t state = 0;
    Config cfg_copy;
    memset(&cfg_copy, 0, sizeof(cfg_copy));
    bool active = false;
    bool is_connected = false;
    bool is_sel_flag = false;

    if (InterlockedCompareExchange(&g_live, 0, 0) != 0 && a1) {
        const uint8_t* p = (const uint8_t*)a1;
        ch_id = *(const uint64_t*)(p + g_gpui.ch_id_off);
        if (ch_id < MIN_SNOWFLAKE) {
            InterlockedCompareExchange64(&g_sample_ch_id, (LONG64)ch_id, 0);
        } else {
            uint32_t mentions = *(const uint32_t*)(p + g_gpui.ch_mention_off);
            ch_type           = *(const uint16_t*)(p + g_gpui.ch_type_off);
            uint8_t is_unread = *(const uint8_t*)(p + g_gpui.ch_unread_off);
            uint8_t is_muted  = *(const uint8_t*)(p + g_gpui.ch_muted_off);
            uint8_t is_sel    = *(const uint8_t*)(p + g_gpui.ch_selected_off);
            is_sel_flag = (is_sel != 0);

            if (ch_type < 32) {
                InterlockedOr(&g_mana_type_mask, (LONG)(1U << ch_type));
            }

            if (InterlockedCompareExchange(&g_sample_flags, 0, 0) == 0 || is_unread || is_sel) {
                LONG packed = (LONG)((ch_type & 0xFFU) |
                                     ((is_unread ? 1U : 0U) << 8) |
                                     ((is_muted  ? 1U : 0U) << 9) |
                                     ((is_sel    ? 1U : 0U) << 10) |
                                     (1U << 11));
                InterlockedExchange64(&g_sample_ch_id, (LONG64)ch_id);
                InterlockedExchange(&g_sample_flags, packed);
            }

            uintptr_t ctx_ptr = *(const uintptr_t*)(p + g_gpui.ch_ctx_off);
            if (ctx_ptr >= 0x10000 && ctx_ptr < 0x00007FFFFFFFFFF0ULL) {
                uint64_t v_tag = *(const uint64_t*)(ctx_ptr + 0x00);
                uint64_t v_cid = *(const uint64_t*)(ctx_ptr + 0x08);
                uint64_t cur_voice = (v_tag != 0 && v_cid >= MIN_SNOWFLAKE) ? v_cid : 0;
                InterlockedExchange64(&g_native_voice_id, (LONG64)cur_voice);
                if (cur_voice == 0) {
                    InterlockedExchange(&g_native_voice_selected, 0);
                    InterlockedExchange(&g_native_voice_hovered, 0);
                } else if ((ch_type == 2 || ch_type == 13) && cur_voice == ch_id) {
                    is_connected = true;
                    InterlockedExchange(&g_native_voice_selected, is_sel_flag ? 1 : 0);
                }
            }

            AcquireSRWLockShared(&g_lock);
            cfg_copy = g_cfg;
            uint8_t js_st = (!is_muted) ? lookup_state(g_ch_states, g_ch_state_len, ch_id) : 0;
            ReleaseSRWLockShared(&g_lock);

            if (is_sel_flag) state = 2;
            else if (is_connected) state = 4;
            else if (mentions > 0 || js_st == 3) state = 3;
            else if ((is_unread && !is_muted) || js_st == 1) state = 1;
            else state = 0;

            active = (cfg_copy.enabled != 0);
            if (active) {
                record_ch_render_state(ch_id, state, is_connected, is_sel_flag);
            }
        }
    }

    int prev_tint = g_tls_tint_active;
    int prev_svg_idx = g_tls_svg_idx;
    int prev_first_conn = g_tls_first_svg_connected;
    float prev_hsla[4];
    float prev_conn_hsla[4];
    memcpy(prev_hsla, g_tls_tint_hsla, sizeof(prev_hsla));
    memcpy(prev_conn_hsla, g_tls_connected_hsla, sizeof(prev_conn_hsla));
    if (active && state > 0 && cfg_copy.tint_icons) {
        g_tls_tint_active = 1;
        g_tls_svg_idx = 0;
        memcpy(g_tls_tint_hsla, cfg_copy.st[state - 1].border_hsla, sizeof(g_tls_tint_hsla));
        if (is_connected && is_sel_flag) {
            g_tls_first_svg_connected = 1;
            memcpy(g_tls_connected_hsla, cfg_copy.st[3].border_hsla, sizeof(g_tls_connected_hsla));
        } else {
            g_tls_first_svg_connected = 0;
        }
    }

    int prev_in_ch = g_tls_in_channel_row;
    if (active) g_tls_in_channel_row = 1;
    void* ret = g_orig_ch(sret, a1, a2, a3, s0, s1, s2, s3);
    g_tls_in_channel_row = prev_in_ch;

    g_tls_tint_active = prev_tint;
    g_tls_svg_idx = prev_svg_idx;
    g_tls_first_svg_connected = prev_first_conn;
    memcpy(g_tls_tint_hsla, prev_hsla, sizeof(prev_hsla));
    memcpy(g_tls_connected_hsla, prev_conn_hsla, sizeof(prev_conn_hsla));

    if (active && sret && ch_id >= MIN_SNOWFLAKE && ch_type != 4) {
        if (state > 0) {
            bool use_sync_hover = (is_connected && g_orig_li_is_hovered != NULL);
            bool ch_allow_hover = !use_sync_hover;
            bool ch_force_hover = use_sync_hover && (InterlockedCompareExchange(&g_native_voice_hovered, 0, 0) != 0);
            wrap_row_any((RawAnyElement*)sret, state, &cfg_copy, "mi-ch", 5, ch_id, ch_allow_hover, ch_force_hover);
            InterlockedIncrement64(&g_stat_ch_styled);
            if (state == 1) InterlockedIncrement64(&g_stat_ch_unread);
        } else {
            wrap_row_any((RawAnyElement*)sret, 0, &cfg_copy, "mi-ch", 5, ch_id, true, false);
        }
    }
    return ret;
}

static void* voice_user_detour(void* sret, void* a1, void* a2, void* a3,
                               void* s0, void* s1, void* s2, void* s3,
                               void* s4, void* s5, void* s6, void* s7) {
    bool style_connected = false;
    uint64_t id_key = 0;
    Config cfg_copy;
    memset(&cfg_copy, 0, sizeof(cfg_copy));

    if (InterlockedCompareExchange(&g_live, 0, 0) != 0 && s0 && s1) {
        uint8_t tag = *(const uint8_t*)s1;
        if (tag >= 7 && tag <= 10) {
            uint64_t ch_id = *(const uint64_t*)((const uint8_t*)s0 + g_gpui.vu_ch_id_off);
            uint64_t connected = (uint64_t)InterlockedCompareExchange64(&g_native_voice_id, 0, 0);
            if (connected == 0) connected = (uint64_t)InterlockedCompareExchange64(&g_js_voice_id, 0, 0);
            if (ch_id >= MIN_SNOWFLAKE && ch_id == connected) {
                AcquireSRWLockShared(&g_lock);
                cfg_copy = g_cfg;
                ReleaseSRWLockShared(&g_lock);
                if (cfg_copy.enabled && cfg_copy.style_voice_users) {
                    style_connected = true;
                    id_key = ch_id ^ ((uint64_t)tag << 48);
                    if (tag == 8) {
                        uint64_t idx = *(const uint64_t*)((const uint8_t*)s1 + 0x10);
                        id_key ^= (idx + 1) * 0x9E3779B97F4A7C15ULL;
                    }
                }
            }
        }
    }

    void* ret = g_orig_vu(sret, a1, a2, a3, s0, s1, s2, s3, s4, s5, s6, s7);
    if (style_connected && sret) {
        uint8_t vu_state = (InterlockedCompareExchange(&g_native_voice_selected, 0, 0) != 0) ? 2 : 4;
        bool vu_force_hover = (InterlockedCompareExchange(&g_native_voice_hovered, 0, 0) != 0);
        wrap_row_any((RawAnyElement*)sret, vu_state, &cfg_copy, "mi-vu", 5, id_key, false, vu_force_hover);
        InterlockedIncrement64(&g_stat_vu_styled);
    }
    return ret;
}

static void* dm_row_detour(void* sret, void* a1, void* a2, void* a3,
                           uintptr_t s0, uintptr_t s1, uintptr_t s2, uintptr_t s3) {
    uint64_t dm_ch_id = 0;
    uint8_t state = 0;
    Config cfg_copy;
    memset(&cfg_copy, 0, sizeof(cfg_copy));
    bool apply = false;

    if (InterlockedCompareExchange(&g_live, 0, 0) != 0 && a2) {
        dm_ch_id = *(const uint64_t*)((const uint8_t*)a2 + g_gpui.dm_ch_id_off);
        uint8_t is_sel = (a1 != NULL) ? *(const uint8_t*)((const uint8_t*)a1 + g_gpui.dm_selected_off) : 0;
        if (dm_ch_id >= MIN_SNOWFLAKE) {
            AcquireSRWLockShared(&g_lock);
            cfg_copy = g_cfg;
            if (cfg_copy.enabled) {
                if (is_sel != 0) state = 2;
                else state = lookup_state(g_dm_states, g_dm_state_len, dm_ch_id);
                if (state > 0) apply = true;
            }
            ReleaseSRWLockShared(&g_lock);
        }
    }

    void* ret = g_orig_dm(sret, a1, a2, a3, s0, s1, s2, s3);
    if (apply && sret) {
        wrap_row_any((RawAnyElement*)sret, state, &cfg_copy, "mi-dm", 5, dm_ch_id, true, false);
        InterlockedIncrement64(&g_stat_dm_styled);
    }
    return ret;
}

static void set_default_config(void) {
    g_cfg.enabled = 1;
    g_cfg.tint_icons = 1;
    g_cfg.style_voice_users = 1;
    g_cfg.border_px = 2.0f;
    g_cfg.rounding_px = 0.0f;
    rgb_to_hsla(preblend_rgb(0xffffff, 0.05f, SIDEBAR_BG_RGB), 1.00f, g_cfg.normal_hover_hsla);

    // Pre-blended opaque fills over SIDEBAR_BG_RGB (#030304) so adjacent rows never show a 1px overlap seam
    rgb_to_hsla(0xc2c2d9, 0.75f, g_cfg.st[0].border_hsla);
    rgb_to_hsla(preblend_rgb(0xc2c2d9, 0.05f, SIDEBAR_BG_RGB), 1.00f, g_cfg.st[0].bg_hsla);
    rgb_to_hsla(preblend_rgb(0xc2c2d9, 0.10f, SIDEBAR_BG_RGB), 1.00f, g_cfg.st[0].hover_hsla);

    rgb_to_hsla(0x7b82cf, 1.00f, g_cfg.st[1].border_hsla);
    rgb_to_hsla(preblend_rgb(0x7b82cf, 0.15f, SIDEBAR_BG_RGB), 1.00f, g_cfg.st[1].bg_hsla);
    rgb_to_hsla(preblend_rgb(0x7b82cf, 0.25f, SIDEBAR_BG_RGB), 1.00f, g_cfg.st[1].hover_hsla);

    rgb_to_hsla(0xfa777c, 1.00f, g_cfg.st[2].border_hsla);
    rgb_to_hsla(preblend_rgb(0xfa777c, 0.15f, SIDEBAR_BG_RGB), 1.00f, g_cfg.st[2].bg_hsla);
    rgb_to_hsla(preblend_rgb(0xfa777c, 0.25f, SIDEBAR_BG_RGB), 1.00f, g_cfg.st[2].hover_hsla);

    rgb_to_hsla(0xa2cbad, 1.00f, g_cfg.st[3].border_hsla);
    rgb_to_hsla(preblend_rgb(0xa2cbad, 0.15f, SIDEBAR_BG_RGB), 1.00f, g_cfg.st[3].bg_hsla);
    rgb_to_hsla(preblend_rgb(0xa2cbad, 0.25f, SIDEBAR_BG_RGB), 1.00f, g_cfg.st[3].hover_hsla);
}

__declspec(dllexport) int32_t sunbird_native_init(const SunbirdApi* api) {
    if (!api || api->version < 1) return -1;
    g_api = *api;
    memset(&g_gpui, 0, sizeof(g_gpui));
    set_default_config();
    if (!load_locators_and_scan()) return -2;

    int hooked = 0;
    if (g_gpui.ch_func) {
        void* orig = NULL;
        if (g_api.hook(g_api.context, (void*)g_gpui.ch_func, (void*)channel_row_detour, &orig) == 0 && orig) {
            g_orig_ch = (RowRenderFn)orig;
            hooked++;
        }
    }
    if (g_gpui.vu_func) {
        void* orig = NULL;
        if (g_api.hook(g_api.context, (void*)g_gpui.vu_func, (void*)voice_user_detour, &orig) == 0 && orig) {
            g_orig_vu = (VoiceUserRenderFn)orig;
            hooked++;
        }
    }
    uintptr_t svg_hook_target = g_gpui.svg_core ? g_gpui.svg_core : g_gpui.svg_into_any;
    if (svg_hook_target && g_gpui.svg_style_box && g_gpui.text_color) {
        void* orig = NULL;
        if (g_api.hook(g_api.context, (void*)svg_hook_target, (void*)svg_into_any_detour, &orig) == 0 && orig) {
            g_orig_svg_into_any = (SvgIntoAnyFn)orig;
            hooked++;
        }
    }
    if (g_gpui.dm_func) {
        void* orig = NULL;
        if (g_api.hook(g_api.context, (void*)g_gpui.dm_func, (void*)dm_row_detour, &orig) == 0 && orig) {
            g_orig_dm = (RowRenderFn)orig;
            hooked++;
        }
    }
    if (g_gpui.li_render) {
        void* orig = NULL;
        if (g_api.hook(g_api.context, (void*)g_gpui.li_render, (void*)listitem_render_detour, &orig) == 0 && orig) {
            g_orig_li_render = (ListItemRenderFn)orig;
            hooked++;
        }
    }
    if (g_gpui.el_bg) {
        void* orig = NULL;
        if (g_api.hook(g_api.context, (void*)g_gpui.el_bg, (void*)el_bg_detour, &orig) == 0 && orig) {
            g_orig_el_bg = (ElBgFn)orig;
            hooked++;
        }
    }
    if (g_gpui.div_req_layout) {
        void* orig = NULL;
        if (g_api.hook(g_api.context, (void*)g_gpui.div_req_layout, (void*)div_req_layout_detour, &orig) == 0 && orig) {
            g_orig_div_req_layout = (DivReqLayoutFn)orig;
            hooked++;
        }
    }
    if (g_gpui.li_is_hovered) {
        void* orig = NULL;
        if (g_api.hook(g_api.context, (void*)g_gpui.li_is_hovered, (void*)li_is_hovered_detour, &orig) == 0 && orig) {
            g_orig_li_is_hovered = (LiIsHoveredFn)orig;
            hooked++;
        }
    }
    if (g_gpui.unread_pill) {
        void* orig = NULL;
        if (g_api.hook(g_api.context, (void*)g_gpui.unread_pill, (void*)unread_pill_detour, &orig) == 0 && orig) {
            g_orig_unread_pill = (UnreadPillFn)orig;
            hooked++;
        }
    }
    if (g_gpui.ley_ch_func) {
        void* orig = NULL;
        if (g_api.hook(g_api.context, (void*)g_gpui.ley_ch_func, (void*)leyline_ch_row_detour, &orig) == 0 && orig) {
            g_orig_ley_ch = (LeyChRowFn)orig;
            hooked++;
        }
    }
    if (g_gpui.ley_row_style) {
        void* orig = NULL;
        if (g_api.hook(g_api.context, (void*)g_gpui.ley_row_style, (void*)leyline_row_style_detour, &orig) == 0 && orig) {
            g_orig_ley_row_style = (LeyRowStyleFn)orig;
            hooked++;
        }
    }
    if (g_gpui.ley_unread_pill) {
        void* orig = NULL;
        if (g_api.hook(g_api.context, (void*)g_gpui.ley_unread_pill, (void*)leyline_unread_pill_detour, &orig) == 0 && orig) {
            g_orig_ley_unread_pill = (LeyUnreadPillFn)orig;
            hooked++;
        }
    }
    if (g_gpui.ley_ch_icon) {
        void* orig = NULL;
        if (g_api.hook(g_api.context, (void*)g_gpui.ley_ch_icon, (void*)ley_ch_icon_detour, &orig) == 0 && orig) {
            g_orig_ley_ch_icon = (LeyChIconFn)orig;
            hooked++;
        }
    }
    if (g_gpui.ley_vu_row) {
        void* orig = NULL;
        if (g_api.hook(g_api.context, (void*)g_gpui.ley_vu_row, (void*)ley_vu_row_detour, &orig) == 0 && orig) {
            g_orig_ley_vu_row = (LeyVuRowFn)orig;
            hooked++;
        }
    }
    if (g_gpui.ley_vu_collapsed) {
        void* orig = NULL;
        if (g_api.hook(g_api.context, (void*)g_gpui.ley_vu_collapsed, (void*)ley_vu_collapsed_detour, &orig) == 0 && orig) {
            g_orig_ley_vu_collapsed = (LeyVuCollapsedFn)orig;
            hooked++;
        }
    }
    if (g_gpui.ley_vu_hangout) {
        void* orig = NULL;
        if (g_api.hook(g_api.context, (void*)g_gpui.ley_vu_hangout, (void*)ley_vu_hangout_detour, &orig) == 0 && orig) {
            g_orig_ley_vu_hangout = (LeyVuHangoutFn)orig;
            hooked++;
        }
    }
    if (g_gpui.ley_vu_audience) {
        void* orig = NULL;
        if (g_api.hook(g_api.context, (void*)g_gpui.ley_vu_audience, (void*)ley_vu_audience_detour, &orig) == 0 && orig) {
            g_orig_ley_vu_audience = (LeyVuAudienceFn)orig;
            hooked++;
        }
    }
    if (hooked == 0) return -3;
    g_hooked_count = hooked;

    validate_element_id_offset();

    InterlockedExchange(&g_live, 1);
    char cache_tag[32];
    if (g_scan_cached) {
        snprintf(cache_tag, sizeof(cache_tag), "hit");
    } else {
        snprintf(cache_tag, sizeof(cache_tag), "scan(%llums)", g_scan_ms);
    }
    char msg[512];
    snprintf(msg, sizeof(msg),
             "modern-indicators v3.0.3: ready (c=%s h=%d/17 ch=%d dm=%d vu=%d li=%d eb=%d drl=%d lih=%d up=%d lh=%d%d%d lci=%d lvu=%d%d%d%d svg=%d eid=0x%zx sp=0x%zx)",
             cache_tag, hooked,
             g_orig_ch != NULL, g_orig_dm != NULL, g_orig_vu != NULL,
             g_orig_li_render != NULL, g_orig_el_bg != NULL, g_orig_div_req_layout != NULL,
             g_orig_li_is_hovered != NULL, g_orig_unread_pill != NULL,
             g_orig_ley_ch != NULL, g_orig_ley_row_style != NULL, g_orig_ley_unread_pill != NULL,
             g_orig_ley_ch_icon != NULL,
             g_orig_ley_vu_row != NULL, g_orig_ley_vu_collapsed != NULL, g_orig_ley_vu_hangout != NULL,
             g_orig_ley_vu_audience != NULL,
             g_orig_svg_into_any != NULL,
             g_gpui.element_id, g_gpui.svg_path_off);
    sb_log(2, msg);
    return 0;
}

__declspec(dllexport) void sunbird_native_unload(void) {
    InterlockedExchange(&g_live, 0);
}

__declspec(dllexport) void mi_set_config(const uint8_t* arg, size_t len, SunbirdReply reply, void* slot) {
    char buf[512];
    size_t n = len < sizeof(buf) - 1 ? len : sizeof(buf) - 1;
    memcpy(buf, arg, n); buf[n] = '\0';

    int en = 1, tint = 1, style_vu = 1;
    float bpx = 2.0f, rpx = 0.0f;
    unsigned c_unr = 0xc2c2d9, c_sel = 0x7b82cf, c_men = 0xfa777c, c_con = 0xa2cbad;
    unsigned bg_a = 15, hov_a = 25, u_bg_a = 5, u_hov_a = 10;

    if (sscanf(buf, "%d,%d,%d,%f,%f,%x,%x,%x,%x,%u,%u,%u,%u",
               &en, &tint, &style_vu, &bpx, &rpx,
               &c_unr, &c_sel, &c_men, &c_con,
               &bg_a, &hov_a, &u_bg_a, &u_hov_a) >= 13) {
        AcquireSRWLockExclusive(&g_lock);
        g_cfg.enabled = en ? 1 : 0;
        g_cfg.tint_icons = tint ? 1 : 0;
        g_cfg.style_voice_users = style_vu ? 1 : 0;
        g_cfg.border_px = bpx;
        g_cfg.rounding_px = rpx;

        rgb_to_hsla(c_unr, 0.75f,                                                   g_cfg.st[0].border_hsla);
        rgb_to_hsla(preblend_rgb(c_unr, u_bg_a / 100.0f, SIDEBAR_BG_RGB),  1.00f,  g_cfg.st[0].bg_hsla);
        rgb_to_hsla(preblend_rgb(c_unr, u_hov_a / 100.0f, SIDEBAR_BG_RGB), 1.00f,  g_cfg.st[0].hover_hsla);

        rgb_to_hsla(c_sel, 1.00f,                                                   g_cfg.st[1].border_hsla);
        rgb_to_hsla(preblend_rgb(c_sel, bg_a / 100.0f, SIDEBAR_BG_RGB),    1.00f,  g_cfg.st[1].bg_hsla);
        rgb_to_hsla(preblend_rgb(c_sel, hov_a / 100.0f, SIDEBAR_BG_RGB),   1.00f,  g_cfg.st[1].hover_hsla);

        rgb_to_hsla(c_men, 1.00f,                                                   g_cfg.st[2].border_hsla);
        rgb_to_hsla(preblend_rgb(c_men, bg_a / 100.0f, SIDEBAR_BG_RGB),    1.00f,  g_cfg.st[2].bg_hsla);
        rgb_to_hsla(preblend_rgb(c_men, hov_a / 100.0f, SIDEBAR_BG_RGB),   1.00f,  g_cfg.st[2].hover_hsla);

        rgb_to_hsla(c_con, 1.00f,                                                   g_cfg.st[3].border_hsla);
        rgb_to_hsla(preblend_rgb(c_con, bg_a / 100.0f, SIDEBAR_BG_RGB),    1.00f,  g_cfg.st[3].bg_hsla);
        rgb_to_hsla(preblend_rgb(c_con, hov_a / 100.0f, SIDEBAR_BG_RGB),   1.00f,  g_cfg.st[3].hover_hsla);
        ReleaseSRWLockExclusive(&g_lock);
        if (g_api.redraw) g_api.redraw(g_api.context);
    }
    if (reply) reply(slot, (const uint8_t*)"ok", 2);
}

__declspec(dllexport) void mi_set_states(const uint8_t* arg, size_t len, SunbirdReply reply, void* slot) {
    char* copy = (char*)malloc(len + 1);
    if (!copy) return;
    memcpy(copy, arg, len); copy[len] = '\0';

    IdState* new_dm = (IdState*)malloc(sizeof(IdState) * MAX_STATES);
    IdState* new_ch = (IdState*)malloc(sizeof(IdState) * MAX_STATES);
    if (!new_dm || !new_ch) {
        free(new_dm);
        free(new_ch);
        free(copy);
        return;
    }
    size_t n_dm = 0;
    size_t n_ch = 0;
    uint64_t js_voice = 0;

    char* line = copy;
    while (line && *line) {
        char* nl = strchr(line, '\n');
        if (nl) *nl = '\0';
        char kind = line[0];
        if (kind == 'D' && n_dm < MAX_STATES) {
            unsigned long long id = 0; unsigned st = 0;
            if (sscanf(line + 1, "%llu %u", &id, &st) == 2 && id >= MIN_SNOWFLAKE) {
                new_dm[n_dm].id = (uint64_t)id; new_dm[n_dm].state = (uint8_t)st; n_dm++;
            }
        } else if (kind == 'C' && n_ch < MAX_STATES) {
            unsigned long long id = 0; unsigned st = 0;
            if (sscanf(line + 1, "%llu %u", &id, &st) == 2 && id >= MIN_SNOWFLAKE) {
                new_ch[n_ch].id = (uint64_t)id; new_ch[n_ch].state = (uint8_t)st; n_ch++;
            }
        } else if (kind == 'V') {
            unsigned long long id = 0;
            if (sscanf(line + 1, "%llu", &id) == 1 && id >= MIN_SNOWFLAKE) js_voice = (uint64_t)id;
        }
        line = nl ? nl + 1 : NULL;
    }

    InterlockedExchange64(&g_js_voice_id, (LONG64)js_voice);
    AcquireSRWLockExclusive(&g_lock);
    memcpy(g_dm_states, new_dm, n_dm * sizeof(IdState));
    g_dm_state_len = n_dm;
    memcpy(g_ch_states, new_ch, n_ch * sizeof(IdState));
    g_ch_state_len = n_ch;
    ReleaseSRWLockExclusive(&g_lock);

    free(new_ch); free(new_dm); free(copy);
    if (g_api.redraw) g_api.redraw(g_api.context);
    if (reply) reply(slot, (const uint8_t*)"ok", 2);
}

__declspec(dllexport) void mi_status(const uint8_t* arg, size_t len, SunbirdReply reply, void* slot) {
    (void)arg; (void)len;
    AcquireSRWLockShared(&g_lock);
    size_t jc = g_ch_state_len;
    ReleaseSRWLockShared(&g_lock);
    char cache_tag[32];
    if (g_scan_cached) {
        snprintf(cache_tag, sizeof(cache_tag), "hit");
    } else {
        snprintf(cache_tag, sizeof(cache_tag), "scan(%llums)", g_scan_ms);
    }
    char out[512];
    snprintf(out, sizeof(out),
        "v3.0.3 c=%s h=%d/17 m:%lld/%lld(u=%lld,t=0x%x,up=%lld/%lld) l:%lld/%lld(u=%lld,t=0x%x,up=%lld/%lld,p=%lld) | vu=%lld dm=%lld svg=%lld drl=%lld pill=%lld | lh=%d%d%d lci=%d lvu=%d%d%d%d jc=%zu v=%llu",
        cache_tag, g_hooked_count,
        (long long)InterlockedCompareExchange64(&g_stat_ch_calls, 0, 0),
        (long long)InterlockedCompareExchange64(&g_stat_ch_styled, 0, 0),
        (long long)InterlockedCompareExchange64(&g_stat_ch_unread, 0, 0),
        (unsigned)InterlockedCompareExchange(&g_mana_type_mask, 0, 0),
        (long long)InterlockedCompareExchange64(&g_stat_up_calls, 0, 0),
        (long long)InterlockedCompareExchange64(&g_stat_unread_pill_hidden, 0, 0),
        (long long)InterlockedCompareExchange64(&g_stat_ley_calls, 0, 0),
        (long long)InterlockedCompareExchange64(&g_stat_ley_styled, 0, 0),
        (long long)InterlockedCompareExchange64(&g_stat_ley_unread, 0, 0),
        (unsigned)InterlockedCompareExchange(&g_ley_type_mask, 0, 0),
        (long long)InterlockedCompareExchange64(&g_stat_ley_up_calls, 0, 0),
        (long long)InterlockedCompareExchange64(&g_stat_ley_up_hidden, 0, 0),
        (long long)InterlockedCompareExchange64(&g_stat_ley_pill_stripped, 0, 0),
        (long long)InterlockedCompareExchange64(&g_stat_vu_styled, 0, 0),
        (long long)InterlockedCompareExchange64(&g_stat_dm_styled, 0, 0),
        (long long)InterlockedCompareExchange64(&g_stat_svg_tinted, 0, 0),
        (long long)InterlockedCompareExchange64(&g_stat_drl_hits, 0, 0),
        (long long)InterlockedCompareExchange64(&g_stat_pill_stripped, 0, 0),
        g_orig_ley_ch != NULL, g_orig_ley_row_style != NULL, g_orig_ley_unread_pill != NULL,
        g_orig_ley_ch_icon != NULL,
        g_orig_ley_vu_row != NULL, g_orig_ley_vu_collapsed != NULL, g_orig_ley_vu_hangout != NULL,
        g_orig_ley_vu_audience != NULL,
        jc,
        (unsigned long long)InterlockedCompareExchange64(&g_native_voice_id, 0, 0));
    if (reply) reply(slot, (const uint8_t*)out, strlen(out));
}
