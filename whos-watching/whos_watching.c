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

typedef struct __attribute__((aligned(16))) { uint8_t b[256];  } RawDiv;
typedef struct __attribute__((aligned(8)))  { uint8_t b[32];   } RawAnyElement;
typedef struct __attribute__((aligned(16))) { uint8_t b[1536]; } RawImg;

typedef struct __attribute__((aligned(8))) {
    uint8_t tag;
    uint8_t pad[7];
    const char* ptr;
    size_t len;
} SharedString;

typedef struct {
    void* data;
    const void* vtbl;
} FatPtr;

typedef struct {
    size_t cap;
    FatPtr* ptr;
    size_t len;
} ListenerVec;

typedef struct {
    const void* drop_in_place;
    const void* size;
    const void* align;
    const void* call_once;
    const void* call_mut;
    const void* call;
    const void* extra;
} RcFnVtbl;

typedef void* (*DivNewFn)(RawDiv* out, const void* caller_loc);
typedef void* (*DivMutFn)(RawDiv* out, RawDiv* div);
typedef uint8_t* (*DivStyleMutFn)(RawDiv* div);
typedef void* (*DivIntoAnyFn)(RawAnyElement* sret, RawDiv* div);
typedef void  (*DivPushAnyFn)(void* children, RawAnyElement* child);
typedef void* (*StrIntoAnyFn)(RawAnyElement* sret, SharedString* ss);
typedef void* (*ImgNewCxFn)(RawImg* out, const char* ptr, size_t len, void* cx);
typedef void* (*ImgNewPlainFn)(RawImg* out, const char* ptr, size_t len);
typedef void* (*ImgIntoAnyFn)(RawAnyElement* sret, RawImg* img);
typedef bool  (*IsHoveredFn)(const void* hitbox, const void* window);
typedef void  (*VecGrowFn)(void* vec);

typedef void* (*WrapPanelSlotFn)(void* sret, const char* name_ptr, size_t name_len, RawAnyElement* elem);
typedef void* (*VoicePanelCxFn)(void* out, void* cx);

#define WRAP_PANEL_SLOT_RVA   0x076BA9F9ULL
#define VOICE_PANEL_CX_RVA    0x078E7729ULL

#define W_FULL                0x3F80000000000002ULL
#define ALIGN_CENTER          4
#define JUSTIFY_CENTER        4
#define FLEX_WRAP             1
#define OVERFLOW_HIDDEN       2
#define CURSOR_POINTER        5
#define PHASE_BUBBLE          0

#define MAX_VIEWERS           64
#define MAX_DISPLAY_AVATARS   12
#define MAX_TOOLTIP_ROWS      24

static inline uint64_t gpui_px(float px) {
    uint32_t bits = 0;
    memcpy(&bits, &px, sizeof(bits));
    return ((uint64_t)bits) << 32;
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
    DivIntoAnyFn div_into_any;
    DivPushAnyFn div_push_any;
    StrIntoAnyFn str_into_any;

    uintptr_t img_new_addr;
    ImgIntoAnyFn img_into_any;
    size_t img_size;
    size_t img_style_box;
    bool img_takes_cx;

    IsHoveredFn hitbox_is_hovered;
    VecGrowFn listener_grow;
    size_t div_interactivity;
    size_t mouse_down_listeners;
    size_t mouse_move_listeners;

    size_t div_children;
    size_t style_bytes;
    size_t align_items;
    size_t justify_content;
    size_t flex_wrap;
    size_t flex_grow;
    size_t flex_shrink;
    size_t overflow_x;
    size_t overflow_y;
    size_t background;
    size_t border_color;
    size_t text_color;
    size_t font_size;
    size_t line_height;
    size_t font_weight;
    size_t mouse_cursor;
    bool has_mouse_cursor;
    size_t gap[2];
    size_t padding[4];
    size_t margin[4];
    bool has_margin;
    size_t size[2];
    size_t border_widths[4];
    size_t corner_radii[4];

    uintptr_t wrap_panel_func;
    uintptr_t voice_cx_func;
} GpuiSyms;

typedef struct {
    char id[32];
    char name[96];
    char avatar_url[200];
} ViewerInfo;

static SunbirdApi g_api;
static GpuiSyms g_gpui;
static SRWLOCK g_lock = SRWLOCK_INIT;
static volatile LONG g_live = 0;

static WrapPanelSlotFn g_orig_wrap_panel = NULL;
static VoicePanelCxFn g_orig_voice_cx = NULL;
static void* volatile g_ui_cx = NULL;

static int g_cfg_show_panel = 1;
static int g_cfg_show_tooltip = 1;
static int g_cfg_max_avatars = MAX_DISPLAY_AVATARS;

static int g_streaming = 0;
static ViewerInfo g_viewers[MAX_VIEWERS];
static uint32_t g_viewer_count = 0;

static volatile LONG g_panel_hovered = 0;
static volatile LONG g_hovered_idx = -1;
static volatile LONG g_pinned_list = 0;
static char g_clicked_info[256] = "";

static volatile LONG64 g_stat_wrap_calls = 0;
static volatile LONG64 g_stat_voice_panels = 0;
static volatile LONG64 g_stat_injected = 0;
static volatile LONG64 g_stat_hover_events = 0;
static volatile LONG64 g_stat_clicks = 0;

static float g_hsla_header[4];
static float g_hsla_title[4];
static float g_hsla_muted[4];
static float g_hsla_panel_border[4];
static float g_hsla_pill_bg[4];
static float g_hsla_tooltip_bg[4];
static float g_hsla_tooltip_border[4];
static float g_hsla_row_hover[4];

static char g_str_pool[512][128];
static volatile LONG g_str_cursor = 0;
static char g_url_pool[256][200];
static volatile LONG g_url_cursor = 0;

static void sb_log(uint32_t level, const char* msg) {
    if (g_api.log && msg) g_api.log(g_api.context, level, (const uint8_t*)msg, strlen(msg));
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
    if (ve - vs == 4 && memcmp(s + vs, "true", 4) == 0) { *out = true; return true; }
    if (ve - vs == 5 && memcmp(s + vs, "false", 5) == 0) { *out = false; return true; }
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
        ok &= json_get_u64(buf, ok_s, ok_e, "div_flex_col", &v);   g_gpui.div_flex_col  = (DivMutFn)REBASE(v);
        ok &= json_get_u64(buf, ok_s, ok_e, "div_style_mut", &v);  g_gpui.div_style_mut = (DivStyleMutFn)REBASE(v);
        ok &= json_get_u64(buf, ok_s, ok_e, "div_into_any", &v);   g_gpui.div_into_any  = (DivIntoAnyFn)REBASE(v);
        ok &= json_get_u64(buf, ok_s, ok_e, "div_push_any", &v);   g_gpui.div_push_any  = (DivPushAnyFn)REBASE(v);
        ok &= json_get_u64(buf, ok_s, ok_e, "str_into_any", &v);   g_gpui.str_into_any  = (StrIntoAnyFn)REBASE(v);
    } else ok = false;

    if (ok && json_find_field(buf, res_s, res_e, "gpui_layout::gpui_layouts", &s1, &e1) &&
        json_find_field(buf, s1, e1, "Ok", &ok_s, &ok_e)) {
        size_t ds, de, ss, se;
        if (json_find_field(buf, ok_s, ok_e, "div", &ds, &de) &&
            json_find_field(buf, ok_s, ok_e, "style", &ss, &se)) {
            ok &= json_get_u64(buf, ds, de, "children", &v);        g_gpui.div_children      = (size_t)v;
            if (json_get_u64(buf, ds, de, "interactivity", &v))     g_gpui.div_interactivity = (size_t)v;
            ok &= json_get_u64(buf, ss, se, "bytes", &v);           g_gpui.style_bytes       = (size_t)v;
            ok &= json_get_u64(buf, ss, se, "align_items", &v);     g_gpui.align_items       = (size_t)v;
            ok &= json_get_u64(buf, ss, se, "justify_content", &v); g_gpui.justify_content   = (size_t)v;
            ok &= json_get_u64(buf, ss, se, "flex_wrap", &v);       g_gpui.flex_wrap         = (size_t)v;
            ok &= json_get_u64(buf, ss, se, "flex_grow", &v);       g_gpui.flex_grow         = (size_t)v;
            ok &= json_get_u64(buf, ss, se, "flex_shrink", &v);     g_gpui.flex_shrink       = (size_t)v;
            if (json_get_u64(buf, ss, se, "overflow_x", &v))        g_gpui.overflow_x        = (size_t)v;
            ok &= json_get_u64(buf, ss, se, "overflow_y", &v);      g_gpui.overflow_y        = (size_t)v;
            ok &= json_get_u64(buf, ss, se, "background", &v);      g_gpui.background        = (size_t)v;
            ok &= json_get_u64(buf, ss, se, "border_color", &v);    g_gpui.border_color      = (size_t)v;
            ok &= json_get_u64(buf, ss, se, "text_color", &v);      g_gpui.text_color        = (size_t)v;
            ok &= json_get_u64(buf, ss, se, "font_size", &v);       g_gpui.font_size         = (size_t)v;
            ok &= json_get_u64(buf, ss, se, "line_height", &v);     g_gpui.line_height       = (size_t)v;
            if (json_get_u64(buf, ss, se, "font_weight", &v))       g_gpui.font_weight       = (size_t)v;
            if (json_get_u64(buf, ss, se, "mouse_cursor", &v)) {
                g_gpui.mouse_cursor = (size_t)v;
                g_gpui.has_mouse_cursor = true;
            }
            ok &= json_get_u64_arr(buf, ss, se, "gap", g_gpui.gap, 2);
            ok &= json_get_u64_arr(buf, ss, se, "padding", g_gpui.padding, 4);
            if (json_get_u64_arr(buf, ss, se, "margin", g_gpui.margin, 4)) {
                g_gpui.has_margin = true;
            }
            ok &= json_get_u64_arr(buf, ss, se, "size", g_gpui.size, 2);
            ok &= json_get_u64_arr(buf, ss, se, "border_widths", g_gpui.border_widths, 4);
            ok &= json_get_u64_arr(buf, ss, se, "corner_radii", g_gpui.corner_radii, 4);
        } else ok = false;
    } else ok = false;

    if (json_find_field(buf, res_s, res_e, "image::img_builders", &s1, &e1) &&
        json_find_field(buf, s1, e1, "Ok", &ok_s, &ok_e)) {
        if (json_get_u64(buf, ok_s, ok_e, "new", &v) && IN_IMG(REBASE(v)))      g_gpui.img_new_addr = REBASE(v);
        if (json_get_u64(buf, ok_s, ok_e, "into_any", &v) && IN_IMG(REBASE(v))) g_gpui.img_into_any = (ImgIntoAnyFn)REBASE(v);
        if (json_get_u64(buf, ok_s, ok_e, "size", &v))                          g_gpui.img_size = (size_t)v;
        if (json_get_u64(buf, ok_s, ok_e, "style_box", &v))                     g_gpui.img_style_box = (size_t)v;
        bool tcx = true;
        if (json_get_bool(buf, ok_s, ok_e, "takes_cx", &tcx))                   g_gpui.img_takes_cx = tcx;
    }

    if (json_find_field(buf, res_s, res_e, "modal::modal", &s1, &e1) &&
        json_find_field(buf, s1, e1, "Ok", &ok_s, &ok_e)) {
        size_t dis_s, dis_e, lp_s, lp_e;
        if (json_find_field(buf, ok_s, ok_e, "dismiss", &dis_s, &dis_e)) {
            if (json_get_u64(buf, dis_s, dis_e, "hitbox_is_hovered", &v) && IN_IMG(REBASE(v))) {
                g_gpui.hitbox_is_hovered = (IsHoveredFn)REBASE(v);
            }
            if (json_get_u64(buf, dis_s, dis_e, "mouse_down_listeners", &v)) {
                g_gpui.mouse_down_listeners = (size_t)v;
                g_gpui.mouse_move_listeners = (size_t)v + 0x48ULL;
            }
            if (json_find_field(buf, dis_s, dis_e, "listener_push", &lp_s, &lp_e) &&
                json_get_u64(buf, lp_s, lp_e, "Grow", &v) && IN_IMG(REBASE(v))) {
                g_gpui.listener_grow = (VecGrowFn)REBASE(v);
            }
        }
    }

    static const uint8_t sig_wrap[16] = {
        0x55,0x56,0x57,0x48,0x81,0xEC,0xD0,0x04,0x00,0x00,0x48,0x8D,0xAC,0x24,0x80,0x00
    };
    static const uint8_t sig_cx[16] = {
        0x56,0x48,0x83,0xEC,0x20,0x48,0x89,0xCE,0x48,0x89,0xD1,0xE8,0x7A,0x59,0x51,0x01
    };

    uintptr_t wrap_fn = mod + (uintptr_t)WRAP_PANEL_SLOT_RVA;
    if (IN_IMG(wrap_fn + 16) && memcmp((const void*)wrap_fn, sig_wrap, 16) == 0) {
        g_gpui.wrap_panel_func = wrap_fn;
    }
    uintptr_t cx_fn = mod + (uintptr_t)VOICE_PANEL_CX_RVA;
    if (IN_IMG(cx_fn + 16) && memcmp((const void*)cx_fn, sig_cx, 16) == 0) {
        g_gpui.voice_cx_func = cx_fn;
    }

    free(buf);
    return ok && IN_IMG((uintptr_t)g_gpui.div_new) && IN_IMG((uintptr_t)g_gpui.div_into_any) &&
           IN_IMG((uintptr_t)g_gpui.div_push_any) && IN_IMG((uintptr_t)g_gpui.str_into_any) &&
           g_gpui.img_size <= sizeof(RawImg);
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
static inline void st_put_hsla(uint8_t* st, size_t off, const float hsla[4]) {
    if (off + 20 <= g_gpui.style_bytes) {
        uint32_t tag = 1;
        memcpy(st + off, &tag, 4);
        memcpy(st + off + 4, hsla, 16);
    }
}
static inline void st_put_solid_bg(uint8_t* st, const float hsla[4]) {
    size_t off = g_gpui.background;
    if (off + 0x48 <= g_gpui.style_bytes) {
        uint64_t tag = 0;
        uint64_t z[6] = {0};
        memcpy(st + off, &tag, 8);
        memcpy(st + off + 8, hsla, 16);
        memcpy(st + off + 0x18, z, sizeof(z));
    }
}

static const char* pool_str(const char* s) {
    LONG idx = InterlockedIncrement(&g_str_cursor);
    char* dst = g_str_pool[(uint32_t)idx & 511u];
    size_t n = s ? strlen(s) : 0;
    if (n >= 127) n = 127;
    if (n > 0) memcpy(dst, s, n);
    dst[n] = '\0';
    return dst;
}

static const char* pool_url(const char* s, size_t* out_len) {
    LONG idx = InterlockedIncrement(&g_url_cursor);
    char* dst = g_url_pool[(uint32_t)idx & 255u];
    size_t n = s ? strlen(s) : 0;
    if (n >= 199) n = 199;
    if (n > 0) memcpy(dst, s, n);
    dst[n] = '\0';
    if (out_len) *out_len = n;
    return dst;
}

static void push_div_child(RawDiv* parent, RawDiv* child) {
    RawAnyElement any;
    memset(&any, 0, sizeof(any));
    g_gpui.div_into_any(&any, child);
    g_gpui.div_push_any((uint8_t*)parent + g_gpui.div_children, &any);
}

static RawDiv make_text_div(const char* text, float font_px, float line_px, float weight, const float color[4]) {
    RawDiv d;
    memset(&d, 0, sizeof(d));
    g_gpui.div_new(&d, g_gpui.caller_loc);
    uint8_t* st = g_gpui.div_style_mut(&d);
    if (st) {
        st_put_u64(st, g_gpui.font_size, gpui_px(font_px));
        st_put_u64(st, g_gpui.line_height, gpui_px(line_px));
        if (g_gpui.font_weight > 0 && weight > 0.0f) {
            st_put_float_opt(st, g_gpui.font_weight, weight);
        }
        st_put_hsla(st, g_gpui.text_color, color);
        st_put_float_opt(st, g_gpui.flex_shrink, 1.0f);
        if (g_gpui.overflow_x > 0) st_put_u8(st, g_gpui.overflow_x, OVERFLOW_HIDDEN);
    }
    const char* pooled = pool_str(text ? text : "");
    SharedString ss;
    memset(&ss, 0, sizeof(ss));
    ss.tag = 0x18; /* SharedString::STATIC */
    ss.ptr = pooled;
    ss.len = strlen(pooled);
    RawAnyElement any;
    memset(&any, 0, sizeof(any));
    g_gpui.str_into_any(&any, &ss);
    g_gpui.div_push_any((uint8_t*)&d + g_gpui.div_children, &any);
    return d;
}

static bool make_avatar_elem(const char* url, float size_px, void* cx, RawAnyElement* out_any) {
    if (!url || !url[0] || !cx || !g_gpui.img_new_addr || !g_gpui.img_into_any) return false;
    size_t ulen = 0;
    const char* pooled = pool_url(url, &ulen);
    if (ulen == 0) return false;

    RawImg img;
    memset(&img, 0, sizeof(img));
    if (g_gpui.img_takes_cx) {
        ((ImgNewCxFn)g_gpui.img_new_addr)(&img, pooled, ulen, cx);
    } else {
        ((ImgNewPlainFn)g_gpui.img_new_addr)(&img, pooled, ulen);
    }
    uint8_t* ist = NULL;
    memcpy(&ist, img.b + g_gpui.img_style_box, sizeof(ist));
    if ((uintptr_t)ist >= 0x10000 && g_gpui.style_bytes > 0) {
        uint64_t sz = gpui_px(size_px);
        uint64_t rad = gpui_px(size_px * 0.5f);
        st_put_u64(ist, g_gpui.size[0], sz);
        st_put_u64(ist, g_gpui.size[1], sz);
        for (int c = 0; c < 4; c++) st_put_u64(ist, g_gpui.corner_radii[c], rad);
        st_put_float_opt(ist, g_gpui.flex_shrink, 0.0f);
    }
    memset(out_any, 0, sizeof(*out_any));
    g_gpui.img_into_any(out_any, &img);
    return true;
}

static void noop_drop(void* data) { (void)data; }

static void copy_utf8_to_clipboard(const char* utf8) {
    if (!utf8 || !utf8[0]) return;
    int wlen = MultiByteToWideChar(CP_UTF8, 0, utf8, -1, NULL, 0);
    if (wlen <= 0) return;
    HGLOBAL hmem = GlobalAlloc(GMEM_MOVEABLE, (SIZE_T)wlen * sizeof(wchar_t));
    if (!hmem) return;
    wchar_t* dst = (wchar_t*)GlobalLock(hmem);
    if (!dst) { GlobalFree(hmem); return; }
    MultiByteToWideChar(CP_UTF8, 0, utf8, -1, dst, wlen);
    GlobalUnlock(hmem);

    if (OpenClipboard(NULL)) {
        EmptyClipboard();
        if (!SetClipboardData(CF_UNICODETEXT, hmem)) {
            GlobalFree(hmem);
        }
        CloseClipboard();
    } else {
        GlobalFree(hmem);
    }
}

static void on_panel_mouse_move(void* data, const void* event, uint8_t phase,
                                const void* hitbox, const void* window, void* app) {
    (void)event; (void)app;
    if (InterlockedCompareExchange(&g_live, 0, 0) == 0) return;
    if (phase != PHASE_BUBBLE || !hitbox || !window || !g_gpui.hitbox_is_hovered) return;

    bool hov = g_gpui.hitbox_is_hovered(hitbox, window);
    uintptr_t tag = (uintptr_t)data;
    if (tag == 1) {
        LONG next = hov ? 1 : 0;
        LONG prev = InterlockedExchange(&g_panel_hovered, next);
        if (!hov) {
            LONG old_idx = InterlockedExchange(&g_hovered_idx, -1);
            if (old_idx >= 0) {
                InterlockedIncrement64(&g_stat_hover_events);
                if (g_api.redraw) g_api.redraw(g_api.context);
            }
        } else if (prev != next) {
            InterlockedIncrement64(&g_stat_hover_events);
        }
    } else if (tag >= 100 && tag < 100 + MAX_VIEWERS) {
        LONG idx = (LONG)(tag - 100);
        if (hov) {
            LONG prev = InterlockedExchange(&g_hovered_idx, idx);
            if (prev != idx) {
                InterlockedIncrement64(&g_stat_hover_events);
                if (g_api.redraw) g_api.redraw(g_api.context);
            }
        } else {
            if (InterlockedCompareExchange(&g_hovered_idx, -1, idx) == idx && g_api.redraw) {
                g_api.redraw(g_api.context);
            }
        }
    }
}

static void on_mouse_down(void* data, const void* event, uint8_t phase,
                          const void* hitbox, const void* window, void* app) {
    (void)event; (void)app;
    if (InterlockedCompareExchange(&g_live, 0, 0) == 0) return;
    if (phase != PHASE_BUBBLE || !hitbox || !window || !g_gpui.hitbox_is_hovered) return;
    if (!g_gpui.hitbox_is_hovered(hitbox, window)) return;

    uintptr_t tag = (uintptr_t)data;
    InterlockedIncrement64(&g_stat_clicks);
    if (tag == 200) {
        AcquireSRWLockExclusive(&g_lock);
        snprintf(g_clicked_info, sizeof(g_clicked_info), "ALL\t");
        ReleaseSRWLockExclusive(&g_lock);
    } else if (tag >= 100 && tag < 100 + MAX_VIEWERS) {
        uint32_t idx = (uint32_t)(tag - 100);
        char mention[64] = "";
        AcquireSRWLockExclusive(&g_lock);
        if (idx < g_viewer_count) {
            snprintf(g_clicked_info, sizeof(g_clicked_info), "%s\t%s",
                     g_viewers[idx].id, g_viewers[idx].name);
            snprintf(mention, sizeof(mention), "<@%s>", g_viewers[idx].id);
        }
        ReleaseSRWLockExclusive(&g_lock);
        if (mention[0] != '\0') {
            copy_utf8_to_clipboard(mention);
        }
    }
}

static const RcFnVtbl g_move_vtbl = {
    (const void*)noop_drop,
    (const void*)0,
    (const void*)1,
    (const void*)on_panel_mouse_move,
    (const void*)on_panel_mouse_move,
    (const void*)on_panel_mouse_move,
    NULL
};

static const RcFnVtbl g_down_vtbl = {
    (const void*)noop_drop,
    (const void*)0,
    (const void*)1,
    (const void*)on_mouse_down,
    (const void*)on_mouse_down,
    (const void*)on_mouse_down,
    NULL
};

static void attach_listener(RawDiv* div, size_t vec_off, uintptr_t tag, const RcFnVtbl* vtbl) {
    if (!div || tag == 0 || !vtbl || vec_off == 0) return;
    if (!g_gpui.listener_grow || !g_gpui.hitbox_is_hovered || g_gpui.div_interactivity == 0) return;
    uint8_t* inter = NULL;
    memcpy(&inter, (const uint8_t*)div + g_gpui.div_interactivity, sizeof(inter));
    if ((uintptr_t)inter < 0x10000ULL) return;
    ListenerVec* vec = (ListenerVec*)(inter + vec_off);
    if (vec->len == vec->cap) {
        g_gpui.listener_grow(vec);
    }
    if (!vec->ptr) return;
    vec->ptr[vec->len].data = (void*)tag;
    vec->ptr[vec->len].vtbl = (const void*)vtbl;
    vec->len++;
}

static void* voice_cx_detour(void* out, void* cx) {
    if (cx) g_ui_cx = cx;
    return g_orig_voice_cx(out, cx);
}

static void* wrap_panel_slot_detour(void* sret, const char* name_ptr, size_t name_len, RawAnyElement* elem) {
    InterlockedIncrement64(&g_stat_wrap_calls);
    bool is_voice = (name_ptr != NULL && name_len == 11 && memcmp(name_ptr, "voice-panel", 11) == 0);
    if (is_voice) {
        InterlockedIncrement64(&g_stat_voice_panels);
    }

    if (InterlockedCompareExchange(&g_live, 0, 0) == 0 || !is_voice || !elem) {
        return g_orig_wrap_panel(sret, name_ptr, name_len, elem);
    }

    int streaming = 0, show_panel = 1, max_av = MAX_DISPLAY_AVATARS;
    uint32_t vcount = 0;
    ViewerInfo local_v[MAX_VIEWERS];

    AcquireSRWLockShared(&g_lock);
    streaming = g_streaming;
    show_panel = g_cfg_show_panel;
    max_av = g_cfg_max_avatars;
    if (streaming && show_panel) {
        vcount = g_viewer_count;
        if (vcount > MAX_VIEWERS) vcount = MAX_VIEWERS;
        if (vcount > 0) memcpy(local_v, g_viewers, vcount * sizeof(ViewerInfo));
    }
    ReleaseSRWLockShared(&g_lock);

    if (!streaming || !show_panel) {
        return g_orig_wrap_panel(sret, name_ptr, name_len, elem);
    }

    void* cx = g_ui_cx;
    LONG hovered_idx = InterlockedCompareExchange(&g_hovered_idx, 0, 0);

    RawDiv o0, outer;
    memset(&o0, 0, sizeof(o0));
    g_gpui.div_new(&o0, g_gpui.caller_loc);
    memset(&outer, 0, sizeof(outer));
    g_gpui.div_flex_col(&outer, &o0);
    uint8_t* ost = g_gpui.div_style_mut(&outer);
    if (ost) {
        st_put_u64(ost, g_gpui.size[0], W_FULL);
        st_put_float_opt(ost, g_gpui.flex_shrink, 0.0f);
    }

    /* Child 0: Discord's original voice/screenshare panel */
    g_gpui.div_push_any((uint8_t*)&outer + g_gpui.div_children, elem);

    /* Clear hovered name when pointer leaves the voice + spectators container */
    attach_listener(&outer, g_gpui.mouse_move_listeners, 1, &g_move_vtbl);

    /* Single compact Spectators panel */
    RawDiv p0, panel;
    memset(&p0, 0, sizeof(p0));
    g_gpui.div_new(&p0, g_gpui.caller_loc);
    memset(&panel, 0, sizeof(panel));
    g_gpui.div_flex_col(&panel, &p0);
    uint8_t* pst = g_gpui.div_style_mut(&panel);
    if (pst) {
        st_put_u64(pst, g_gpui.size[0], W_FULL);
        st_put_float_opt(pst, g_gpui.flex_shrink, 0.0f);
        st_put_u64(pst, g_gpui.gap[0], gpui_px(6.0f));
        st_put_u64(pst, g_gpui.gap[1], gpui_px(6.0f));
        st_put_u64(pst, g_gpui.padding[0], gpui_px(8.0f));  /* top */
        st_put_u64(pst, g_gpui.padding[1], gpui_px(12.0f)); /* right */
        st_put_u64(pst, g_gpui.padding[2], gpui_px(8.0f));  /* bottom */
        st_put_u64(pst, g_gpui.padding[3], gpui_px(12.0f)); /* left */
        st_put_u64(pst, g_gpui.border_widths[0], gpui_px(1.0f));
        st_put_hsla(pst, g_gpui.border_color, g_hsla_panel_border);
    }

    RawDiv h0, hrow;
    memset(&h0, 0, sizeof(h0));
    g_gpui.div_new(&h0, g_gpui.caller_loc);
    memset(&hrow, 0, sizeof(hrow));
    g_gpui.div_flex(&hrow, &h0);
    uint8_t* hrst = g_gpui.div_style_mut(&hrow);
    if (hrst) {
        st_put_u64(hrst, g_gpui.size[0], W_FULL);
        st_put_u8(hrst, g_gpui.align_items, ALIGN_CENTER);
        st_put_u64(hrst, g_gpui.gap[0], gpui_px(6.0f));
        st_put_u64(hrst, g_gpui.gap[1], gpui_px(6.0f));
    }

    char hdr_buf[64];
    snprintf(hdr_buf, sizeof(hdr_buf), "SPECTATORS - %u", vcount);
    RawDiv hdr_div = make_text_div(hdr_buf, 11.0f, 14.0f, 700.0f, g_hsla_header);
    push_div_child(&hrow, &hdr_div);

    if (hovered_idx >= 0 && (uint32_t)hovered_idx < vcount) {
        char hov_buf[128];
        snprintf(hov_buf, sizeof(hov_buf), "\xC2\xB7 %s", local_v[hovered_idx].name);
        RawDiv hnm = make_text_div(hov_buf, 11.0f, 14.0f, 600.0f, g_hsla_title);
        push_div_child(&hrow, &hnm);
    }
    push_div_child(&panel, &hrow);

    if (vcount > 0) {
        RawDiv r0, row;
        memset(&r0, 0, sizeof(r0));
        g_gpui.div_new(&r0, g_gpui.caller_loc);
        memset(&row, 0, sizeof(row));
        g_gpui.div_flex(&row, &r0);
        uint8_t* rst = g_gpui.div_style_mut(&row);
        if (rst) {
            st_put_u64(rst, g_gpui.size[0], W_FULL);
            st_put_u8(rst, g_gpui.align_items, ALIGN_CENTER);
            st_put_u8(rst, g_gpui.flex_wrap, FLEX_WRAP);
            st_put_u64(rst, g_gpui.gap[0], gpui_px(4.0f));
            st_put_u64(rst, g_gpui.gap[1], gpui_px(4.0f));
        }

        uint32_t lim = (max_av > 0 && max_av < MAX_VIEWERS) ? (uint32_t)max_av : MAX_DISPLAY_AVATARS;
        if (lim > vcount) lim = vcount;
        for (uint32_t i = 0; i < lim; i++) {
            RawDiv aw;
            memset(&aw, 0, sizeof(aw));
            g_gpui.div_new(&aw, g_gpui.caller_loc);
            uint8_t* ast = g_gpui.div_style_mut(&aw);
            if (ast) {
                st_put_u64(ast, g_gpui.size[0], gpui_px(24.0f));
                st_put_u64(ast, g_gpui.size[1], gpui_px(24.0f));
                st_put_float_opt(ast, g_gpui.flex_shrink, 0.0f);
                for (int c = 0; c < 4; c++) st_put_u64(ast, g_gpui.corner_radii[c], gpui_px(12.0f));
                if (g_gpui.overflow_x > 0) st_put_u8(ast, g_gpui.overflow_x, OVERFLOW_HIDDEN);
                st_put_u8(ast, g_gpui.overflow_y, OVERFLOW_HIDDEN);
                if (g_gpui.has_mouse_cursor) st_put_u8(ast, g_gpui.mouse_cursor, CURSOR_POINTER);
            }
            RawAnyElement av_any;
            if (make_avatar_elem(local_v[i].avatar_url, 24.0f, cx, &av_any)) {
                g_gpui.div_push_any((uint8_t*)&aw + g_gpui.div_children, &av_any);
            } else {
                char init_buf[4];
                init_buf[0] = local_v[i].name[0] ? local_v[i].name[0] : '?';
                init_buf[1] = '\0';
                uint8_t* fst = g_gpui.div_style_mut(&aw);
                if (fst) {
                    st_put_solid_bg(fst, g_hsla_pill_bg);
                    st_put_u8(fst, g_gpui.align_items, ALIGN_CENTER);
                    st_put_u8(fst, g_gpui.justify_content, JUSTIFY_CENTER);
                }
                RawDiv td = make_text_div(init_buf, 11.0f, 12.0f, 600.0f, g_hsla_title);
                push_div_child(&aw, &td);
            }
            attach_listener(&aw, g_gpui.mouse_move_listeners, (uintptr_t)(100 + i), &g_move_vtbl);
            attach_listener(&aw, g_gpui.mouse_down_listeners, (uintptr_t)(100 + i), &g_down_vtbl);
            push_div_child(&row, &aw);
        }

        if (vcount > lim) {
            RawDiv mp0, more_pill;
            memset(&mp0, 0, sizeof(mp0));
            g_gpui.div_new(&mp0, g_gpui.caller_loc);
            memset(&more_pill, 0, sizeof(more_pill));
            g_gpui.div_flex(&more_pill, &mp0);
            uint8_t* mst = g_gpui.div_style_mut(&more_pill);
            if (mst) {
                st_put_u64(mst, g_gpui.size[0], gpui_px(24.0f));
                st_put_u64(mst, g_gpui.size[1], gpui_px(24.0f));
                st_put_float_opt(mst, g_gpui.flex_shrink, 0.0f);
                for (int c = 0; c < 4; c++) st_put_u64(mst, g_gpui.corner_radii[c], gpui_px(12.0f));
                st_put_solid_bg(mst, g_hsla_pill_bg);
                st_put_u8(mst, g_gpui.align_items, ALIGN_CENTER);
                st_put_u8(mst, g_gpui.justify_content, JUSTIFY_CENTER);
                if (g_gpui.has_mouse_cursor) st_put_u8(mst, g_gpui.mouse_cursor, CURSOR_POINTER);
            }
            char mbuf[16];
            snprintf(mbuf, sizeof(mbuf), "+%u", vcount - lim);
            RawDiv mt = make_text_div(mbuf, 10.0f, 12.0f, 600.0f, g_hsla_title);
            push_div_child(&more_pill, &mt);
            attach_listener(&more_pill, g_gpui.mouse_down_listeners, 200, &g_down_vtbl);
            push_div_child(&row, &more_pill);
        }

        push_div_child(&panel, &row);
    } else {
        RawDiv no_txt = make_text_div("No spectators", 12.0f, 16.0f, 400.0f, g_hsla_muted);
        push_div_child(&panel, &no_txt);
    }

    push_div_child(&outer, &panel);

    RawAnyElement wrapped;
    memset(&wrapped, 0, sizeof(wrapped));
    g_gpui.div_into_any(&wrapped, &outer);
    InterlockedIncrement64(&g_stat_injected);
    return g_orig_wrap_panel(sret, name_ptr, name_len, &wrapped);
}

__declspec(dllexport) int32_t sunbird_native_init(const SunbirdApi* api) {
    if (!api || api->version < 1 || !api->hook || !api->query) return -1;
    g_api = *api;
    memset(&g_gpui, 0, sizeof(g_gpui));

    rgb_to_hsla(0x949BA4, 1.0f, g_hsla_header);
    rgb_to_hsla(0xF2F3F5, 1.0f, g_hsla_title);
    rgb_to_hsla(0x949BA4, 1.0f, g_hsla_muted);
    rgb_to_hsla(0x2B2D31, 1.0f, g_hsla_panel_border);
    rgb_to_hsla(0x2B2D31, 1.0f, g_hsla_pill_bg);
    rgb_to_hsla(0x111214, 0.98f, g_hsla_tooltip_bg);
    rgb_to_hsla(0x2B2D31, 1.0f, g_hsla_tooltip_border);
    rgb_to_hsla(0x232428, 1.0f, g_hsla_row_hover);

    if (!load_locators()) {
        sb_log(0, "whos-watching: failed to load GPUI locators");
        return -2;
    }
    if (!g_gpui.wrap_panel_func || !g_gpui.voice_cx_func) {
        sb_log(0, "whos-watching: binary signature mismatch (Discord updated?)");
        return -3;
    }

    void* orig = NULL;
    if (g_api.hook(g_api.context, (void*)g_gpui.wrap_panel_func, (void*)wrap_panel_slot_detour, &orig) != 0 || !orig) {
        sb_log(0, "whos-watching: failed to hook wrap_panel_slot");
        return -4;
    }
    g_orig_wrap_panel = (WrapPanelSlotFn)orig;

    orig = NULL;
    if (g_api.hook(g_api.context, (void*)g_gpui.voice_cx_func, (void*)voice_cx_detour, &orig) != 0 || !orig) {
        sb_log(0, "whos-watching: failed to hook voice_panel_cx");
        return -4;
    }
    g_orig_voice_cx = (VoicePanelCxFn)orig;

    InterlockedExchange(&g_live, 1);
    sb_log(2, "whos-watching v2.0.2: ready (compact spectators panel + click-to-copy)");
    return 0;
}

__declspec(dllexport) void sunbird_native_unload(void) {
    InterlockedExchange(&g_live, 0);
}

__declspec(dllexport) void ww_set_config(const uint8_t* arg, size_t len, SunbirdReply reply, void* slot) {
    char buf[64];
    size_t n = len < sizeof(buf) - 1 ? len : sizeof(buf) - 1;
    if (arg && n > 0) memcpy(buf, arg, n);
    buf[n] = '\0';

    int sp = 1, st = 1, ma = MAX_DISPLAY_AVATARS;
    if (sscanf(buf, "%d,%d,%d", &sp, &st, &ma) >= 2) {
        if (ma < 1) ma = 1;
        if (ma > MAX_VIEWERS) ma = MAX_VIEWERS;
        AcquireSRWLockExclusive(&g_lock);
        g_cfg_show_panel = sp ? 1 : 0;
        g_cfg_show_tooltip = st ? 1 : 0;
        g_cfg_max_avatars = ma;
        ReleaseSRWLockExclusive(&g_lock);
        if (g_api.redraw) g_api.redraw(g_api.context);
    }
    if (reply) reply(slot, (const uint8_t*)"ok", 2);
}

__declspec(dllexport) void ww_set_state(const uint8_t* arg, size_t len, SunbirdReply reply, void* slot) {
    AcquireSRWLockExclusive(&g_lock);
    g_streaming = 0;
    g_viewer_count = 0;

    if (arg && len > 0) {
        const char* p = (const char*)arg;
        const char* end = p + len;
        const char* nl = (const char*)memchr(p, '\n', (size_t)(end - p));
        const char* lend = nl ? nl : end;
        if (lend > p && *p == '1') {
            g_streaming = 1;
        }
        p = nl ? (nl + 1) : end;

        while (g_streaming && p < end && g_viewer_count < MAX_VIEWERS) {
            nl = (const char*)memchr(p, '\n', (size_t)(end - p));
            lend = nl ? nl : end;
            while (lend > p && (*(lend - 1) == '\r' || *(lend - 1) == ' ')) lend--;
            if (lend > p) {
                const char* t1 = (const char*)memchr(p, '\t', (size_t)(lend - p));
                if (t1) {
                    const char* t2 = (const char*)memchr(t1 + 1, '\t', (size_t)(lend - (t1 + 1)));
                    ViewerInfo* v = &g_viewers[g_viewer_count];
                    memset(v, 0, sizeof(*v));
                    size_t id_n = (size_t)(t1 - p);
                    if (id_n >= sizeof(v->id)) id_n = sizeof(v->id) - 1;
                    memcpy(v->id, p, id_n);

                    const char* nm_s = t1 + 1;
                    size_t nm_n = t2 ? (size_t)(t2 - nm_s) : (size_t)(lend - nm_s);
                    if (nm_n >= sizeof(v->name)) nm_n = sizeof(v->name) - 1;
                    memcpy(v->name, nm_s, nm_n);

                    if (t2 && t2 + 1 < lend) {
                        const char* u_s = t2 + 1;
                        size_t u_n = (size_t)(lend - u_s);
                        if (u_n >= sizeof(v->avatar_url)) u_n = sizeof(v->avatar_url) - 1;
                        memcpy(v->avatar_url, u_s, u_n);
                    }
                    if (v->name[0] == '\0') snprintf(v->name, sizeof(v->name), "%s", v->id);
                    g_viewer_count++;
                }
            }
            p = nl ? (nl + 1) : end;
        }
    }
    if (!g_streaming) {
        InterlockedExchange(&g_pinned_list, 0);
        InterlockedExchange(&g_panel_hovered, 0);
        InterlockedExchange(&g_hovered_idx, -1);
    }
    ReleaseSRWLockExclusive(&g_lock);
    if (g_api.redraw) g_api.redraw(g_api.context);
    if (reply) reply(slot, (const uint8_t*)"ok", 2);
}

__declspec(dllexport) void ww_poll_click(const uint8_t* arg, size_t len, SunbirdReply reply, void* slot) {
    (void)arg; (void)len;
    char out[256];
    out[0] = '\0';
    AcquireSRWLockExclusive(&g_lock);
    if (g_clicked_info[0] != '\0') {
        snprintf(out, sizeof(out), "%s", g_clicked_info);
        g_clicked_info[0] = '\0';
    }
    ReleaseSRWLockExclusive(&g_lock);
    if (reply) reply(slot, (const uint8_t*)out, strlen(out));
}

__declspec(dllexport) void ww_status(const uint8_t* arg, size_t len, SunbirdReply reply, void* slot) {
    (void)arg; (void)len;
    AcquireSRWLockShared(&g_lock);
    int st = g_streaming;
    uint32_t vc = g_viewer_count;
    ReleaseSRWLockShared(&g_lock);

    char out[384];
    snprintf(out, sizeof(out),
             "v2.0.2 hooks=%d%d gpui=%d%d cx=%d stream=%d viewers=%u | wrap=%lld vp=%lld inj=%lld hov=%ld(%lld) pin=%ld clk=%lld",
             g_orig_wrap_panel != NULL,
             g_orig_voice_cx != NULL,
             g_gpui.img_new_addr != 0 && g_gpui.img_into_any != NULL,
             g_gpui.hitbox_is_hovered != NULL && g_gpui.listener_grow != NULL,
             g_ui_cx != NULL,
             st, vc,
             (long long)InterlockedCompareExchange64(&g_stat_wrap_calls, 0, 0),
             (long long)InterlockedCompareExchange64(&g_stat_voice_panels, 0, 0),
             (long long)InterlockedCompareExchange64(&g_stat_injected, 0, 0),
             (long)InterlockedCompareExchange(&g_panel_hovered, 0, 0),
             (long long)InterlockedCompareExchange64(&g_stat_hover_events, 0, 0),
             (long)InterlockedCompareExchange(&g_pinned_list, 0, 0),
             (long long)InterlockedCompareExchange64(&g_stat_clicks, 0, 0));
    if (reply) reply(slot, (const uint8_t*)out, strlen(out));
}
