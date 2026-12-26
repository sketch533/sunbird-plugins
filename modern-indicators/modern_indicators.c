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
#include <math.h>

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
typedef void* (*DivIdFn)(RawDiv* out, RawDiv* div, const RawElementId* id);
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
typedef void* (*LeyElNewFn)(void);
typedef uint8_t* (*LeyElStyleMutFn)(void** el_slot);
typedef void* (*LeyElMakeMutFn)(void** el_slot);
typedef void* (*LeyElChildFn)(void* parent_el, void* child_el);
typedef void  (*LeyElSetHoverFn)(void* el_inner, const void* style_refinement);

#define W_FULL 0x3F80000000000002ULL
#define MAX_STATES 2048
#define MAX_CH_CACHE 512
#define MIN_SNOWFLAKE (1ULL << 40)

#define CH_ROW_RVA                 0x04614363ULL
#define DIV_ID_RVA                 0x0A5B4230ULL
#define VU_ROW_RVA                 0x05D9D390ULL
#define LISTITEM_RENDER_RVA        0x096EDF60ULL
#define LEYLINE_EL_BG_RVA          0x09A50A60ULL
#define SVG_INTO_ANY_CORE_RVA      0x0A1E1E50ULL
#define LI_IS_HOVERED_RVA          0x0A41BF90ULL
#define UNREAD_PILL_RVA            0x0A4664A0ULL
#define UNREAD_PILL_CH_RET_RVA     0x04618EE0ULL
#define UNREAD_PILL_HELPER_RET_RVA 0x04525B84ULL
#define DIV_REQ_LAYOUT_RVA         0x0A6B8040ULL

#define LISTITEM_ID_OFF       0xE8
#define SVG_PATH_OFF          0x508
#define DRAWABLE_DIV_OFF      0x88

#define CH_ID_OFF       0xD8
#define CH_MENTION_OFF  0xE8
#define CH_TYPE_OFF     0xFC
#define CH_UNREAD_OFF   0xFF
#define CH_MUTED_OFF    0x103
#define CH_CTX_OFF      0x1C8
#define CH_SELECTED_OFF 0x1D0

#define VU_CH_ID_OFF    0x90
#define DM_CH_ID_OFF    0x58
#define DM_SELECTED_OFF 0x1C8

#define LEYLINE_CH_ROW_RVA           0x045D7249ULL
#define LEYLINE_ROW_STYLE_RVA        0x045F252DULL
#define LEYLINE_UNREAD_PILL_RVA      0x1023F666ULL
#define LEYLINE_UP_CH_RET_RVA        0x045D8F0BULL
#define LEYLINE_UP_ALT_RET_RVA       0x045EAE61ULL
#define LEYLINE_EL_NEW_RVA           0x096143B0ULL
#define LEYLINE_EL_STYLE_MUT_RVA     0x07DDD824ULL
#define LEYLINE_EL_CHILD_RVA         0x07CE01C6ULL
#define LEYLINE_EL_MAKE_MUT_RVA      0x09698010ULL
#define LEYLINE_EL_SET_HOVER_RVA     0x0942B3A0ULL

#define LEY_CH_ID_OFF        0xC8
#define LEY_CH_MENTION_OFF   0xE8
#define LEY_CH_TYPE_OFF      0xEC
#define LEY_CH_UNREAD_OFF    0xF2
#define LEY_CH_MUTED_OFF     0xF4
#define LEY_CH_SELECTED_OFF  0xF6
#define LEY_CH_CONNECTED_OFF 0xFF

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

#define SIDEBAR_BG_RGB 0x030304U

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
    DivIdFn div_id;
    DivStyleMutFn div_style_mut;
    DivChildDivFn div_child_div;
    DivIntoAnyFn div_into_any;
    DivPushAnyFn div_push_any;
    AllocOrOomFn alloc_or_oom;
    size_t div_children;
    size_t div_interactivity;
    size_t hover_slot;
    size_t style_bytes;
    size_t text_color;
    size_t background;
    size_t position;
    size_t corner_radii[4];
    size_t inset[4];
    size_t size[2];
    size_t svg_style_box;
    size_t eid_ptr_off;
    size_t eid_len_off;
    size_t eid_key_off;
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
    g_gpui.mod_base = mod;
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
        ok &= json_get_u64(buf, ok_s, ok_e, "div_flex_col", &v);   g_gpui.div_flex_col  = (DivMutFn)REBASE(v);
        ok &= json_get_u64(buf, ok_s, ok_e, "div_style_mut", &v);  g_gpui.div_style_mut = (DivStyleMutFn)REBASE(v);
        ok &= json_get_u64(buf, ok_s, ok_e, "div_child_div", &v);  g_gpui.div_child_div = (DivChildDivFn)REBASE(v);
        ok &= json_get_u64(buf, ok_s, ok_e, "div_into_any", &v);   g_gpui.div_into_any  = (DivIntoAnyFn)REBASE(v);
        ok &= json_get_u64(buf, ok_s, ok_e, "div_push_any", &v);   g_gpui.div_push_any  = (DivPushAnyFn)REBASE(v);
        if (json_get_u64(buf, ok_s, ok_e, "alloc_or_oom", &v)) {
            uintptr_t a = REBASE(v);
            if (IN_IMG(a)) g_gpui.alloc_or_oom = (AllocOrOomFn)a;
        }
    } else ok = false;

    if (ok && json_find_field(buf, res_s, res_e, "gpui_layout::gpui_layouts", &s1, &e1) &&
        json_find_field(buf, s1, e1, "Ok", &ok_s, &ok_e)) {
        size_t ds, de, ss, se;
        if (json_find_field(buf, ok_s, ok_e, "div", &ds, &de) &&
            json_find_field(buf, ok_s, ok_e, "style", &ss, &se)) {
            ok &= json_get_u64(buf, ds, de, "children", &v);       g_gpui.div_children = (size_t)v;
            ok &= json_get_u64(buf, ds, de, "interactivity", &v);  g_gpui.div_interactivity = (size_t)v;
            ok &= json_get_u64(buf, ss, se, "bytes", &v);          g_gpui.style_bytes  = (size_t)v;
            ok &= json_get_u64(buf, ss, se, "text_color", &v);     g_gpui.text_color   = (size_t)v;
            ok &= json_get_u64(buf, ss, se, "background", &v);     g_gpui.background   = (size_t)v;
            ok &= json_get_u64(buf, ss, se, "position", &v);       g_gpui.position     = (size_t)v;
            ok &= json_get_u64_arr(buf, ss, se, "corner_radii", g_gpui.corner_radii, 4);
            ok &= json_get_u64_arr(buf, ss, se, "inset", g_gpui.inset, 4);
            ok &= json_get_u64_arr(buf, ss, se, "size", g_gpui.size, 2);
        } else ok = false;
    } else ok = false;

    if (json_find_field(buf, res_s, res_e, "gpui::hover_style", &s1, &e1) &&
        json_find_field(buf, s1, e1, "Ok", &ok_s, &ok_e) &&
        json_get_u64(buf, ok_s, ok_e, "slot", &v)) {
        g_gpui.hover_slot = (size_t)v;
    }

    if (json_find_field(buf, res_s, res_e, "svg::svg_builders", &s1, &e1) &&
        json_find_field(buf, s1, e1, "Ok", &ok_s, &ok_e)) {
        if (json_get_u64(buf, ok_s, ok_e, "into_any", &v)) {
            uintptr_t p = REBASE(v);
            if (IN_IMG(p)) g_gpui.svg_into_any = p;
        }
        if (json_get_u64(buf, ok_s, ok_e, "style_box", &v)) {
            g_gpui.svg_style_box = (size_t)v;
        }
    }

    if (json_find_field(buf, res_s, res_e, "channel::channel_row", &s1, &e1) &&
        json_find_field(buf, s1, e1, "Ok", &ok_s, &ok_e) &&
        json_get_u64(buf, ok_s, ok_e, "func", &v)) {
        uintptr_t p = REBASE(v);
        if (IN_IMG(p)) g_gpui.ch_func = p;
    }

    uintptr_t ch_direct = mod + (uintptr_t)CH_ROW_RVA;
    static const uint8_t ch_sig[16] = {
        0x55,0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x56,0x57,0x53,0xB8,0x48,0x16,0x00
    };
    if (IN_IMG(ch_direct + sizeof(ch_sig)) && memcmp((const void*)ch_direct, ch_sig, sizeof(ch_sig)) == 0) {
        g_gpui.ch_func = ch_direct;
    }

    if (json_find_field(buf, res_s, res_e, "rows::dm_row", &s1, &e1) &&
        json_find_field(buf, s1, e1, "Ok", &ok_s, &ok_e) &&
        json_get_u64(buf, ok_s, ok_e, "func", &v)) {
        uintptr_t p = REBASE(v);
        if (IN_IMG(p)) {
            g_gpui.dm_func = p;
        }
    }

    uintptr_t did = mod + (uintptr_t)DIV_ID_RVA;
    static const uint8_t did_sig[16] = {
        0x55,0x56,0x48,0x83,0xEC,0x78,0x48,0x8D,0x6C,0x24,0x70,0x48,0xC7,0x45,0x00,0xFE
    };
    if (IN_IMG(did + sizeof(did_sig)) && memcmp((const void*)did, did_sig, sizeof(did_sig)) == 0) {
        g_gpui.div_id = (DivIdFn)did;
    }

    uintptr_t vu = mod + (uintptr_t)VU_ROW_RVA;
    static const uint8_t vu_sig[16] = {
        0x55,0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x56,0x57,0x53,0x48,0x81,0xEC,0x28
    };
    if (IN_IMG(vu + sizeof(vu_sig)) && memcmp((const void*)vu, vu_sig, sizeof(vu_sig)) == 0) {
        g_gpui.vu_func = vu;
    }

    uintptr_t li = mod + (uintptr_t)LISTITEM_RENDER_RVA;
    static const uint8_t li_sig[16] = {
        0x55,0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x56,0x57,0x53,0x48,0x81,0xEC,0x48
    };
    if (IN_IMG(li + sizeof(li_sig)) && memcmp((const void*)li, li_sig, sizeof(li_sig)) == 0) {
        g_gpui.li_render = li;
    }

    uintptr_t eb = mod + (uintptr_t)LEYLINE_EL_BG_RVA;
    static const uint8_t eb_sig[16] = {
        0x55,0x56,0x57,0x48,0x83,0xEC,0x30,0x48,0x8D,0x6C,0x24,0x30,0x48,0xC7,0x45,0xF8
    };
    if (IN_IMG(eb + sizeof(eb_sig)) && memcmp((const void*)eb, eb_sig, sizeof(eb_sig)) == 0) {
        g_gpui.el_bg = eb;
    }

    uintptr_t sc = mod + (uintptr_t)SVG_INTO_ANY_CORE_RVA;
    static const uint8_t sc_sig[16] = {
        0x55,0x56,0x57,0x53,0x48,0x81,0xEC,0x08,0x0B,0x00,0x00,0x48,0x8D,0xAC,0x24,0x80
    };
    if (IN_IMG(sc + sizeof(sc_sig)) && memcmp((const void*)sc, sc_sig, sizeof(sc_sig)) == 0) {
        g_gpui.svg_core = sc;
    }

    uintptr_t drl = mod + (uintptr_t)DIV_REQ_LAYOUT_RVA;
    static const uint8_t drl_sig[16] = {
        0x55,0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x56,0x57,0x53,0x48,0x81,0xEC,0xB8
    };
    if (IN_IMG(drl + sizeof(drl_sig)) && memcmp((const void*)drl, drl_sig, sizeof(drl_sig)) == 0) {
        g_gpui.div_req_layout = drl;
    }

    uintptr_t lih = mod + (uintptr_t)LI_IS_HOVERED_RVA;
    static const uint8_t lih_sig[16] = {
        0x56,0x57,0x53,0x48,0x83,0xEC,0x50,0x4C,0x89,0xC6,0x48,0x89,0xD7,0x48,0x89,0xCB
    };
    if (IN_IMG(lih + sizeof(lih_sig)) && memcmp((const void*)lih, lih_sig, sizeof(lih_sig)) == 0) {
        g_gpui.li_is_hovered = lih;
    }

    uintptr_t up = mod + (uintptr_t)UNREAD_PILL_RVA;
    static const uint8_t up_sig[16] = {
        0x55,0x56,0x57,0x53,0x48,0x81,0xEC,0x08,0x02,0x00,0x00,0x48,0x8D,0xAC,0x24,0x80
    };
    if (IN_IMG(up + sizeof(up_sig)) && memcmp((const void*)up, up_sig, sizeof(up_sig)) == 0) {
        g_gpui.unread_pill = up;
    }

    uintptr_t lch = mod + (uintptr_t)LEYLINE_CH_ROW_RVA;
    static const uint8_t lch_sig[16] = {
        0x55,0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x56,0x57,0x53,0x48,0x81,0xEC,0x88
    };
    if (IN_IMG(lch + sizeof(lch_sig)) && memcmp((const void*)lch, lch_sig, sizeof(lch_sig)) == 0) {
        g_gpui.ley_ch_func = lch;
    }

    uintptr_t lrs = mod + (uintptr_t)LEYLINE_ROW_STYLE_RVA;
    static const uint8_t lrs_sig[16] = {
        0x55,0x56,0x48,0x83,0xEC,0x78,0x48,0x8D,0x6C,0x24,0x70,0x0F,0x29,0x75,0xF0,0x48
    };
    if (IN_IMG(lrs + sizeof(lrs_sig)) && memcmp((const void*)lrs, lrs_sig, sizeof(lrs_sig)) == 0) {
        g_gpui.ley_row_style = lrs;
    }

    uintptr_t lup = mod + (uintptr_t)LEYLINE_UNREAD_PILL_RVA;
    static const uint8_t lup_sig[16] = {
        0x55,0x56,0x48,0x81,0xEC,0x88,0x00,0x00,0x00,0x48,0x8D,0xAC,0x24,0x80,0x00,0x00
    };
    if (IN_IMG(lup + sizeof(lup_sig)) && memcmp((const void*)lup, lup_sig, sizeof(lup_sig)) == 0) {
        g_gpui.ley_unread_pill = lup;
    }

    uintptr_t lenew = mod + (uintptr_t)LEYLINE_EL_NEW_RVA;
    static const uint8_t lenew_sig[16] = {
        0x55,0x56,0x48,0x81,0xEC,0x38,0x01,0x00,0x00,0x48,0x8D,0xAC,0x24,0x80,0x00,0x00
    };
    if (IN_IMG(lenew + sizeof(lenew_sig)) && memcmp((const void*)lenew, lenew_sig, sizeof(lenew_sig)) == 0) {
        g_gpui.ley_el_new = (LeyElNewFn)lenew;
    }

    uintptr_t lesm = mod + (uintptr_t)LEYLINE_EL_STYLE_MUT_RVA;
    static const uint8_t lesm_sig[16] = {
        0x56,0x48,0x83,0xEC,0x20,0xE8,0xF2,0x4E,0x95,0x01,0x48,0x89,0xC6,0x48,0x8B,0x40
    };
    if (IN_IMG(lesm + sizeof(lesm_sig)) && memcmp((const void*)lesm, lesm_sig, sizeof(lesm_sig)) == 0) {
        g_gpui.ley_el_style_mut = (LeyElStyleMutFn)lesm;
    }

    uintptr_t lech = mod + (uintptr_t)LEYLINE_EL_CHILD_RVA;
    static const uint8_t lech_sig[16] = {
        0x55,0x56,0x48,0x81,0xEC,0x88,0x00,0x00,0x00,0x48,0x8D,0xAC,0x24,0x80,0x00,0x00
    };
    if (IN_IMG(lech + sizeof(lech_sig)) && memcmp((const void*)lech, lech_sig, sizeof(lech_sig)) == 0) {
        g_gpui.ley_el_child = (LeyElChildFn)lech;
    }

    uintptr_t lemm = mod + (uintptr_t)LEYLINE_EL_MAKE_MUT_RVA;
    static const uint8_t lemm_sig[16] = {
        0x55,0x56,0x57,0x48,0x81,0xEC,0x40,0x01,0x00,0x00,0x48,0x8D,0xAC,0x24,0x80,0x00
    };
    if (IN_IMG(lemm + sizeof(lemm_sig)) && memcmp((const void*)lemm, lemm_sig, sizeof(lemm_sig)) == 0) {
        g_gpui.ley_el_make_mut = (LeyElMakeMutFn)lemm;
    }

    uintptr_t lesh = mod + (uintptr_t)LEYLINE_EL_SET_HOVER_RVA;
    static const uint8_t lesh_sig[9] = {
        0x48,0x83,0xC1,0x78,0xE9,0x27,0x03,0x01,0x00
    };
    if (IN_IMG(lesh + sizeof(lesh_sig)) && memcmp((const void*)lesh, lesh_sig, sizeof(lesh_sig)) == 0) {
        g_gpui.ley_el_set_hover = (LeyElSetHoverFn)lesh;
    }

    free(buf);
    return ok && IN_IMG((uintptr_t)g_gpui.div_new) && IN_IMG((uintptr_t)g_gpui.div_into_any) &&
           IN_IMG((uintptr_t)g_gpui.div_push_any) && (g_gpui.ch_func || g_gpui.dm_func || g_gpui.ley_ch_func);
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

    bool has_bg = bg_hsla && bg_hsla[3] > 0.001f;
    bool has_bar = border_hsla && cfg->border_px > 0.1f && border_hsla[3] > 0.001f;
    bool has_hover = allow_hover && hover_hsla && hover_hsla[3] > 0.001f && g_gpui.div_id != NULL && id_prefix != NULL;
    bool has_id = (g_gpui.div_id != NULL && id_prefix != NULL);
    if (!has_bg && !has_bar && !has_hover) return;

    RawAnyElement orig = *sret;

    RawDiv d0, d1, d2, outer;
    memset(&d0, 0, sizeof(d0));
    g_gpui.div_new(&d0, g_gpui.caller_loc);
    memset(&d1, 0, sizeof(d1));
    g_gpui.div_flex(&d1, &d0);
    memset(&d2, 0, sizeof(d2));
    g_gpui.div_flex_col(&d2, &d1);

    if (has_id) {
        RawElementId eid;
        memset(&eid, 0, sizeof(eid));
        eid.tag = 5;
        eid.key = id_key;
        eid.ss_tag = 0x18;
        eid.ss_ptr = id_prefix;
        eid.ss_len = id_len;
        memset(&outer, 0, sizeof(outer));
        g_gpui.div_id(&outer, &d2, &eid);
    } else {
        outer = d2;
    }

    uint8_t* st = g_gpui.div_style_mut(&outer);
    if (!st) { *sret = orig; return; }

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
            st_put_u64(bst, g_gpui.inset[3], gpui_px(0.0f));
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

static void probe_element_id_offsets(void) {
    if (!g_gpui.div_new || !g_gpui.div_id || !g_gpui.div_interactivity || !g_gpui.hover_slot) return;
    static const char probe_str[] = "mi-eid-probe-15";
    RawDiv d0, d1;
    memset(&d0, 0, sizeof(d0));
    g_gpui.div_new(&d0, g_gpui.caller_loc);
    RawElementId eid;
    memset(&eid, 0, sizeof(eid));
    eid.tag = 5;
    eid.key = 0x1122334455667788ULL;
    eid.ss_tag = 0x18;
    eid.ss_ptr = probe_str;
    eid.ss_len = 15;
    memset(&d1, 0, sizeof(d1));
    g_gpui.div_id(&d1, &d0, &eid);

    uint8_t* inter = NULL;
    memcpy(&inter, (uint8_t*)&d1 + g_gpui.div_interactivity, sizeof(inter));
    if (!inter) return;
    size_t limit = g_gpui.hover_slot;
    if (limit > 0x400) limit = 0x400;
    for (size_t off = 0; off + 16 <= limit; off += 8) {
        const char* p = NULL;
        size_t l = 0;
        memcpy(&p, inter + off, 8);
        memcpy(&l, inter + off + 8, 8);
        if (p == probe_str && l == 15) {
            g_gpui.eid_ptr_off = off;
            g_gpui.eid_len_off = off + 8;
            break;
        }
    }
    if (g_gpui.eid_ptr_off >= 0x18) {
        uint64_t k = 0;
        memcpy(&k, inter + g_gpui.eid_ptr_off - 0x10, 8);
        if (k == 0x1122334455667788ULL) {
            g_gpui.eid_key_off = g_gpui.eid_ptr_off - 0x10;
        }
    }
    if (!g_gpui.eid_key_off) {
        for (size_t off = 0; off + 8 <= limit; off += 8) {
            uint64_t k = 0;
            memcpy(&k, inter + off, 8);
            if (k == 0x1122334455667788ULL) {
                g_gpui.eid_key_off = off;
                break;
            }
        }
    }
}

static void* listitem_render_detour(void* sret, uint8_t* item, void* window, void* cx) {
    bool in_ch = false;
    if (InterlockedCompareExchange(&g_live, 0, 0) != 0 && item) {
        AcquireSRWLockShared(&g_lock);
        int en = g_cfg.enabled;
        ReleaseSRWLockShared(&g_lock);
        if (en && shared_string_eq(item + LISTITEM_ID_OFF, "sidebar-channel", 15)) {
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
        memcpy(&inter, (uint8_t*)drawable_div + DRAWABLE_DIV_OFF + g_gpui.div_interactivity, sizeof(inter));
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
                if (shared_string_view((const uint8_t*)svg + SVG_PATH_OFF, &path, &plen)) {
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

static void* unread_pill_detour(RawDiv* sret, uint8_t relevant, void* app) {
    if (InterlockedCompareExchange(&g_live, 0, 0) != 0 && sret && g_gpui.div_new) {
        uintptr_t ret_addr = (uintptr_t)__builtin_return_address(0);
        uintptr_t ret_rva = (ret_addr >= g_gpui.mod_base) ? (ret_addr - g_gpui.mod_base) : 0;
        InterlockedIncrement64(&g_stat_up_calls);
        InterlockedExchange64(&g_last_up_ret_rva, (LONG64)ret_rva);
        if (g_tls_in_channel_row != 0 || ret_rva == UNREAD_PILL_CH_RET_RVA || ret_rva == UNREAD_PILL_HELPER_RET_RVA) {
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

static void* style_leyline_row(void* row, uint8_t state, const Config* cfg) {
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

    bool has_bg = bg_hsla && bg_hsla[3] > 0.001f;
    bool has_bar = border_hsla && cfg->border_px > 0.1f && border_hsla[3] > 0.001f;
    bool has_hover = hover_hsla && hover_hsla[3] > 0.001f;
    if (!has_bg && !has_bar && !has_hover) return row;

    uint8_t* st = g_gpui.ley_el_style_mut(&row);
    if (st) {
        uint64_t rad = gpui_px(cfg->rounding_px);
        for (int i = 0; i < 4; i++) st_put_u64(st, g_gpui.corner_radii[i], rad);
        if (has_bg) st_solid_bg(st, g_gpui.background, bg_hsla);
    }

    if (has_hover && g_gpui.ley_el_make_mut && g_gpui.ley_el_set_hover && g_gpui.style_bytes == 0x280) {
        ensure_default_style_template();
        if (InterlockedCompareExchange(&g_default_style_ready, 0, 0) != 0) {
            uint8_t hst[0x280];
            memcpy(hst, g_default_style, 0x280);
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
                st_put_u64(bst, g_gpui.inset[3], gpui_px(0.0f));
                st_put_u64(bst, g_gpui.size[0], gpui_px(cfg->border_px));
                st_solid_bg(bst, g_gpui.background, border_hsla);
            }
            row = g_gpui.ley_el_child(row, bar);
        }
    }
    return row;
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
        if (g_tls_in_ley_ch_row != 0 || ret_rva == LEYLINE_UP_CH_RET_RVA || ret_rva == LEYLINE_UP_ALT_RET_RVA) {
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

static void* leyline_ch_row_detour(void* a0, void* a1, void* a2, void* a3,
                                   uintptr_t s0, uintptr_t s1, uintptr_t s2) {
    InterlockedIncrement64(&g_stat_ley_calls);
    uint64_t ch_id = 0;
    uint16_t ch_type = 0;
    uint8_t state = 0;
    Config cfg_copy;
    bool active = false;
    bool is_connected = false;
    bool is_sel_flag = false;

    if (InterlockedCompareExchange(&g_live, 0, 0) != 0 && a0 != NULL) {
        const uint8_t* p = (const uint8_t*)a0;
        ch_id = *(const uint64_t*)(p + LEY_CH_ID_OFF);
        if (ch_id >= MIN_SNOWFLAKE) {
            uint32_t mentions = *(const uint32_t*)(p + LEY_CH_MENTION_OFF);
            ch_type           = *(const uint16_t*)(p + LEY_CH_TYPE_OFF);
            uint8_t is_unread = *(const uint8_t*)(p + LEY_CH_UNREAD_OFF);
            uint8_t is_muted  = *(const uint8_t*)(p + LEY_CH_MUTED_OFF);
            uint8_t is_sel    = *(const uint8_t*)(p + LEY_CH_SELECTED_OFF);
            uint8_t is_conn_native = *(const uint8_t*)(p + LEY_CH_CONNECTED_OFF);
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
    bool active = false;
    bool is_connected = false;
    bool is_sel_flag = false;

    if (InterlockedCompareExchange(&g_live, 0, 0) != 0 && a1) {
        const uint8_t* p = (const uint8_t*)a1;
        ch_id = *(const uint64_t*)(p + CH_ID_OFF);
        if (ch_id < MIN_SNOWFLAKE) {
            InterlockedCompareExchange64(&g_sample_ch_id, (LONG64)ch_id, 0);
        } else {
            uint32_t mentions = *(const uint32_t*)(p + CH_MENTION_OFF);
            ch_type           = *(const uint16_t*)(p + CH_TYPE_OFF);
            uint8_t is_unread = *(const uint8_t*)(p + CH_UNREAD_OFF);
            uint8_t is_muted  = *(const uint8_t*)(p + CH_MUTED_OFF);
            uint8_t is_sel    = *(const uint8_t*)(p + CH_SELECTED_OFF);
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

            uintptr_t ctx_ptr = *(const uintptr_t*)(p + CH_CTX_OFF);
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

    if (InterlockedCompareExchange(&g_live, 0, 0) != 0 && s0 && s1) {
        uint8_t tag = *(const uint8_t*)s1;
        if (tag >= 7 && tag <= 10) {
            uint64_t ch_id = *(const uint64_t*)((const uint8_t*)s0 + VU_CH_ID_OFF);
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
    bool apply = false;

    if (InterlockedCompareExchange(&g_live, 0, 0) != 0 && a2) {
        dm_ch_id = *(const uint64_t*)((const uint8_t*)a2 + DM_CH_ID_OFF);
        uint8_t is_sel = (a1 != NULL) ? *(const uint8_t*)((const uint8_t*)a1 + DM_SELECTED_OFF) : 0;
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
    // 0: unread (--primary-130-hsl #c2c2d9 under ClientTheme #08080c)
    rgb_to_hsla(0xc2c2d9, 0.75f, g_cfg.st[0].border_hsla);
    rgb_to_hsla(preblend_rgb(0xc2c2d9, 0.05f, SIDEBAR_BG_RGB), 1.00f, g_cfg.st[0].bg_hsla);
    rgb_to_hsla(preblend_rgb(0xc2c2d9, 0.10f, SIDEBAR_BG_RGB), 1.00f, g_cfg.st[0].hover_hsla);
    // 1: selected (--brand-500 #7b82cf from ClientTheme #08080c)
    rgb_to_hsla(0x7b82cf, 1.00f, g_cfg.st[1].border_hsla);
    rgb_to_hsla(preblend_rgb(0x7b82cf, 0.15f, SIDEBAR_BG_RGB), 1.00f, g_cfg.st[1].bg_hsla);
    rgb_to_hsla(preblend_rgb(0x7b82cf, 0.25f, SIDEBAR_BG_RGB), 1.00f, g_cfg.st[1].hover_hsla);
    // 2: mention (--red-400-hsl #fa777c)
    rgb_to_hsla(0xfa777c, 1.00f, g_cfg.st[2].border_hsla);
    rgb_to_hsla(preblend_rgb(0xfa777c, 0.15f, SIDEBAR_BG_RGB), 1.00f, g_cfg.st[2].bg_hsla);
    rgb_to_hsla(preblend_rgb(0xfa777c, 0.25f, SIDEBAR_BG_RGB), 1.00f, g_cfg.st[2].hover_hsla);
    // 3: connected (--green-230-hsl #a2cbad)
    rgb_to_hsla(0xa2cbad, 1.00f, g_cfg.st[3].border_hsla);
    rgb_to_hsla(preblend_rgb(0xa2cbad, 0.15f, SIDEBAR_BG_RGB), 1.00f, g_cfg.st[3].bg_hsla);
    rgb_to_hsla(preblend_rgb(0xa2cbad, 0.25f, SIDEBAR_BG_RGB), 1.00f, g_cfg.st[3].hover_hsla);
}

__declspec(dllexport) int32_t sunbird_native_init(const SunbirdApi* api) {
    if (!api || api->version < 1) return -1;
    g_api = *api;
    memset(&g_gpui, 0, sizeof(g_gpui));
    set_default_config();
    if (!load_locators()) return -2;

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
    if (hooked == 0) return -3;

    probe_element_id_offsets();

    InterlockedExchange(&g_live, 1);
    char msg[384];
    snprintf(msg, sizeof(msg),
             "modern-indicators v2.9.2: ready (%d hooks, ch=%d(0x%llx), dm=%d, vu=%d, li=%d, elbg=%d, drl=%d, lh=%d, up=%d, ley=%d%d%d, svg=%d, did=%d, eid=0x%zx/0x%zx)",
             hooked, g_orig_ch != NULL,
             (unsigned long long)(g_gpui.ch_func ? (g_gpui.ch_func - g_gpui.mod_base) : 0),
             g_orig_dm != NULL, g_orig_vu != NULL,
             g_orig_li_render != NULL, g_orig_el_bg != NULL, g_orig_div_req_layout != NULL,
             g_orig_li_is_hovered != NULL, g_orig_unread_pill != NULL,
             g_orig_ley_ch != NULL, g_orig_ley_row_style != NULL, g_orig_ley_unread_pill != NULL,
             g_orig_svg_into_any != NULL,
             g_gpui.div_id != NULL, g_gpui.eid_ptr_off, g_gpui.eid_key_off);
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
    char out[384];
    snprintf(out, sizeof(out),
        "v2.9.2 m:%lld/%lld(u=%lld,t=0x%x,up=%lld/%lld) l:%lld/%lld(u=%lld,t=0x%x,up=%lld/%lld,p=%lld) | vu=%lld dm=%lld svg=%lld pill=%lld | lh=%d%d%d jc=%zu v=%llu",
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
        (long long)InterlockedCompareExchange64(&g_stat_pill_stripped, 0, 0),
        g_orig_ley_ch != NULL, g_orig_ley_row_style != NULL, g_orig_ley_unread_pill != NULL,
        jc,
        (unsigned long long)InterlockedCompareExchange64(&g_native_voice_id, 0, 0));
    if (reply) reply(slot, (const uint8_t*)out, strlen(out));
}
