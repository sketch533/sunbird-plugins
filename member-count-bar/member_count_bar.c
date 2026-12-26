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
typedef struct __attribute__((aligned(16))) { uint8_t b[2048]; } RawSvg;

typedef struct __attribute__((aligned(8))) {
    uint8_t tag;
    uint8_t pad[7];
    const char* ptr;
    size_t len;
} SharedString;

typedef void* (*DivNewFn)(RawDiv* out, const void* caller_loc);
typedef void* (*DivMutFn)(RawDiv* out, RawDiv* div);
typedef uint8_t* (*DivStyleMutFn)(RawDiv* div);
typedef void* (*DivIntoAnyFn)(RawAnyElement* sret, RawDiv* div);
typedef void  (*DivPushAnyFn)(void* children, RawAnyElement* child);
typedef void* (*StrIntoAnyFn)(RawAnyElement* sret, SharedString* ss);

typedef void* (*SvgNewFn)(RawSvg* out, const void* caller_loc);
typedef void* (*SvgPathFn)(RawSvg* out, RawSvg* svg, const char* ptr, size_t len);
typedef void* (*SvgIntoAnyFn)(RawAnyElement* sret, RawSvg* svg);

typedef void* (*MemberListRenderFn)(RawAnyElement* sret, uint8_t* self, void* window, void* cx);

#define MEMBER_LIST_RENDER_RVA 0x0CF2FBEEULL

#define W_FULL           0x3F80000000000002ULL
#define ALIGN_CENTER     4
#define JUSTIFY_CENTER   4
#define FLEX_WRAP        1
#define OVERFLOW_HIDDEN  2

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

    SvgNewFn svg_new;
    SvgPathFn svg_path;
    SvgIntoAnyFn svg_into_any;
    size_t svg_size;
    size_t svg_style_box;

    size_t div_children;
    size_t style_bytes;
    size_t align_items;
    size_t justify_content;
    size_t flex_wrap;
    size_t flex_grow;
    size_t flex_shrink;
    size_t overflow_y;
    size_t background;
    size_t border_color;
    size_t text_color;
    size_t font_size;
    size_t line_height;
    size_t font_weight;
    size_t gap[2];
    size_t padding[4];
    size_t size[2];
    size_t min_size[2];
    size_t border_widths[4];
    size_t corner_radii[4];

    uintptr_t member_list_func;
} GpuiSyms;

static SunbirdApi g_api;
static GpuiSyms g_gpui;
static SRWLOCK g_lock = SRWLOCK_INIT;
static volatile LONG g_live = 0;

static MemberListRenderFn g_orig_member_list = NULL;

static int g_cfg_enabled = 1;
static int g_cfg_voice_activity = 1;

static uint64_t g_cur_guild_id = 0;
static char g_online_str[32] = "?";
static char g_total_str[32] = "";
static uint32_t g_voice_count = 0;

static volatile LONG64 g_stat_renders = 0;

static float g_hsla_online[4];
static float g_hsla_ring[4];
static float g_hsla_muted[4];
static float g_hsla_border[4];

static char g_str_pool[256][32];
static volatile LONG g_str_cursor = 0;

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
            ok &= json_get_u64(buf, ds, de, "children", &v);        g_gpui.div_children    = (size_t)v;
            ok &= json_get_u64(buf, ss, se, "bytes", &v);           g_gpui.style_bytes     = (size_t)v;
            ok &= json_get_u64(buf, ss, se, "align_items", &v);     g_gpui.align_items     = (size_t)v;
            ok &= json_get_u64(buf, ss, se, "justify_content", &v); g_gpui.justify_content = (size_t)v;
            ok &= json_get_u64(buf, ss, se, "flex_wrap", &v);       g_gpui.flex_wrap       = (size_t)v;
            ok &= json_get_u64(buf, ss, se, "flex_grow", &v);       g_gpui.flex_grow       = (size_t)v;
            ok &= json_get_u64(buf, ss, se, "flex_shrink", &v);     g_gpui.flex_shrink     = (size_t)v;
            ok &= json_get_u64(buf, ss, se, "overflow_y", &v);      g_gpui.overflow_y      = (size_t)v;
            ok &= json_get_u64(buf, ss, se, "background", &v);      g_gpui.background      = (size_t)v;
            ok &= json_get_u64(buf, ss, se, "border_color", &v);    g_gpui.border_color    = (size_t)v;
            ok &= json_get_u64(buf, ss, se, "text_color", &v);      g_gpui.text_color      = (size_t)v;
            ok &= json_get_u64(buf, ss, se, "font_size", &v);       g_gpui.font_size       = (size_t)v;
            ok &= json_get_u64(buf, ss, se, "line_height", &v);     g_gpui.line_height     = (size_t)v;
            if (json_get_u64(buf, ss, se, "font_weight", &v))       g_gpui.font_weight     = (size_t)v;
            ok &= json_get_u64_arr(buf, ss, se, "gap", g_gpui.gap, 2);
            ok &= json_get_u64_arr(buf, ss, se, "padding", g_gpui.padding, 4);
            ok &= json_get_u64_arr(buf, ss, se, "size", g_gpui.size, 2);
            ok &= json_get_u64_arr(buf, ss, se, "min_size", g_gpui.min_size, 2);
            ok &= json_get_u64_arr(buf, ss, se, "border_widths", g_gpui.border_widths, 4);
            ok &= json_get_u64_arr(buf, ss, se, "corner_radii", g_gpui.corner_radii, 4);
        } else ok = false;
    } else ok = false;

    if (json_find_field(buf, res_s, res_e, "svg::svg_builders", &s1, &e1) &&
        json_find_field(buf, s1, e1, "Ok", &ok_s, &ok_e)) {
        if (json_get_u64(buf, ok_s, ok_e, "new", &v) && IN_IMG(REBASE(v)))       g_gpui.svg_new = (SvgNewFn)REBASE(v);
        if (json_get_u64(buf, ok_s, ok_e, "path", &v) && IN_IMG(REBASE(v)))      g_gpui.svg_path = (SvgPathFn)REBASE(v);
        if (json_get_u64(buf, ok_s, ok_e, "into_any", &v) && IN_IMG(REBASE(v)))  g_gpui.svg_into_any = (SvgIntoAnyFn)REBASE(v);
        if (json_get_u64(buf, ok_s, ok_e, "size", &v))                           g_gpui.svg_size = (size_t)v;
        if (json_get_u64(buf, ok_s, ok_e, "style_box", &v))                      g_gpui.svg_style_box = (size_t)v;
    }

    uintptr_t ml_fn = mod + (uintptr_t)MEMBER_LIST_RENDER_RVA;
    static const uint8_t ml_sig[16] = {
        0x55,0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x56,0x57,0x53,0xB8,0xF8,0x15,0x00
    };
    if (IN_IMG(ml_fn + sizeof(ml_sig)) && memcmp((const void*)ml_fn, ml_sig, sizeof(ml_sig)) == 0) {
        g_gpui.member_list_func = ml_fn;
    }

    free(buf);
    return ok && IN_IMG((uintptr_t)g_gpui.div_new) && IN_IMG((uintptr_t)g_gpui.div_into_any) &&
           IN_IMG((uintptr_t)g_gpui.div_push_any) && IN_IMG((uintptr_t)g_gpui.str_into_any);
}

static inline void st_put_u8(uint8_t* st, size_t off, uint8_t v) {
    if (off + 1 <= g_gpui.style_bytes) st[off] = v;
}
static inline void st_put_u64(uint8_t* st, size_t off, uint64_t v) {
    if (off + 8 <= g_gpui.style_bytes) memcpy(st + off, &v, 8);
}
static inline void st_put_float(uint8_t* st, size_t off, float val) {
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

static bool make_text_any(const char* txt, const float hsla[4], float font_px, float weight, RawAnyElement* out_any) {
    if (!txt || !txt[0] || !out_any) return false;
    LONG idx = (InterlockedIncrement(&g_str_cursor) - 1) & 255;
    char* slot = g_str_pool[idx];
    snprintf(slot, 32, "%s", txt);

    RawDiv d;
    memset(&d, 0, sizeof(d));
    g_gpui.div_new(&d, g_gpui.caller_loc);
    uint8_t* st = g_gpui.div_style_mut(&d);
    if (st) {
        st_put_u64(st, g_gpui.font_size, gpui_px(font_px));
        st_put_u64(st, g_gpui.line_height, gpui_px(font_px + 3.0f));
        st_put_hsla(st, g_gpui.text_color, hsla);
        if (g_gpui.font_weight > 0) {
            st_put_float(st, g_gpui.font_weight, weight);
        }
    }

    SharedString ss;
    memset(&ss, 0, sizeof(ss));
    ss.tag = 0x18; /* SharedString::STATIC */
    ss.ptr = slot;
    ss.len = strlen(slot);

    RawAnyElement str_any;
    memset(&str_any, 0, sizeof(str_any));
    g_gpui.str_into_any(&str_any, &ss);
    g_gpui.div_push_any((uint8_t*)&d + g_gpui.div_children, &str_any);

    memset(out_any, 0, sizeof(*out_any));
    g_gpui.div_into_any(out_any, &d);
    return true;
}

static bool make_voice_svg_any(const float hsla[4], float px, RawAnyElement* out_any) {
    static const char k_voice_svg[] = "icons/Microphone.svg";
    if (!out_any || !g_gpui.svg_new || !g_gpui.svg_path || !g_gpui.svg_into_any ||
        g_gpui.svg_style_box == 0 || g_gpui.svg_size == 0 || g_gpui.svg_size > sizeof(RawSvg)) {
        return false;
    }
    RawSvg fresh, icon;
    memset(&fresh, 0, sizeof(fresh));
    memset(&icon, 0, sizeof(icon));
    g_gpui.svg_new(&fresh, g_gpui.caller_loc);
    g_gpui.svg_path(&icon, &fresh, k_voice_svg, sizeof(k_voice_svg) - 1);

    uint8_t* st = NULL;
    memcpy(&st, icon.b + g_gpui.svg_style_box, sizeof(st));
    if ((uintptr_t)st >= 0x10000) {
        uint64_t sz = gpui_px(px);
        st_put_u64(st, g_gpui.size[0], sz);
        st_put_u64(st, g_gpui.size[1], sz);
        st_put_float(st, g_gpui.flex_shrink, 0.0f);
        st_put_hsla(st, g_gpui.text_color, hsla);
    }

    memset(out_any, 0, sizeof(*out_any));
    g_gpui.svg_into_any(out_any, &icon);
    return true;
}

static void build_item_div(RawDiv* out_row, bool is_dot, bool is_ring, bool is_voice,
                           const char* text, const float icon_hsla[4], const float text_hsla[4]) {
    RawDiv d0;
    memset(&d0, 0, sizeof(d0));
    g_gpui.div_new(&d0, g_gpui.caller_loc);
    memset(out_row, 0, sizeof(*out_row));
    g_gpui.div_flex(out_row, &d0);
    uint8_t* st = g_gpui.div_style_mut(out_row);
    if (st) {
        st_put_u8(st, g_gpui.align_items, ALIGN_CENTER);
        st_put_u64(st, g_gpui.gap[0], gpui_px(9.0f));
    }

    if (is_dot || is_ring) {
        RawDiv ico;
        memset(&ico, 0, sizeof(ico));
        g_gpui.div_new(&ico, g_gpui.caller_loc);
        uint8_t* ist = g_gpui.div_style_mut(&ico);
        if (ist) {
            float sz_px = is_ring ? 13.0f : 12.0f;
            uint64_t dsz = gpui_px(sz_px);
            uint64_t drad = gpui_px(sz_px * 0.5f);
            st_put_u64(ist, g_gpui.size[0], dsz);
            st_put_u64(ist, g_gpui.size[1], dsz);
            st_put_float(ist, g_gpui.flex_shrink, 0.0f);
            for (int i = 0; i < 4; i++) st_put_u64(ist, g_gpui.corner_radii[i], drad);
            if (is_dot) {
                st_put_solid_bg(ist, icon_hsla);
            } else {
                uint64_t bw = gpui_px(2.5f);
                for (int i = 0; i < 4; i++) st_put_u64(ist, g_gpui.border_widths[i], bw);
                st_put_hsla(ist, g_gpui.border_color, icon_hsla);
            }
        }
        RawAnyElement ico_any;
        memset(&ico_any, 0, sizeof(ico_any));
        g_gpui.div_into_any(&ico_any, &ico);
        g_gpui.div_push_any((uint8_t*)out_row + g_gpui.div_children, &ico_any);
    } else if (is_voice) {
        RawAnyElement svg_any;
        if (make_voice_svg_any(icon_hsla, 15.0f, &svg_any)) {
            g_gpui.div_push_any((uint8_t*)out_row + g_gpui.div_children, &svg_any);
        }
    }

    RawAnyElement txt_any;
    if (make_text_any(text, text_hsla, 15.0f, 400.0f, &txt_any)) {
        g_gpui.div_push_any((uint8_t*)out_row + g_gpui.div_children, &txt_any);
    }
}

static void* member_list_detour(RawAnyElement* sret, uint8_t* self, void* window, void* cx) {
    void* ret = g_orig_member_list(sret, self, window, cx);
    if (InterlockedCompareExchange(&g_live, 0, 0) == 0 || !sret) return ret;

    int en = 0, va = 0;
    uint64_t gid = 0;
    char online_s[32];
    char total_s[32];
    uint32_t vc = 0;

    AcquireSRWLockShared(&g_lock);
    en = g_cfg_enabled;
    va = g_cfg_voice_activity;
    gid = g_cur_guild_id;
    snprintf(online_s, sizeof(online_s), "%s", g_online_str);
    snprintf(total_s, sizeof(total_s), "%s", g_total_str);
    vc = g_voice_count;
    ReleaseSRWLockShared(&g_lock);

    if (!en || gid == 0 || total_s[0] == '\0') return ret;

    RawAnyElement orig_list = *sret;

    /* 1. Top member count bar (centered, wraps gracefully if narrow) */
    RawDiv bar0, bar;
    memset(&bar0, 0, sizeof(bar0));
    g_gpui.div_new(&bar0, g_gpui.caller_loc);
    memset(&bar, 0, sizeof(bar));
    g_gpui.div_flex(&bar, &bar0);
    uint8_t* bst = g_gpui.div_style_mut(&bar);
    if (!bst) { *sret = orig_list; return ret; }

    st_put_u64(bst, g_gpui.size[0], W_FULL);
    st_put_u8(bst, g_gpui.align_items, ALIGN_CENTER);
    st_put_u8(bst, g_gpui.justify_content, JUSTIFY_CENTER);
    st_put_u8(bst, g_gpui.flex_wrap, FLEX_WRAP);
    st_put_float(bst, g_gpui.flex_shrink, 0.0f);
    st_put_u64(bst, g_gpui.border_widths[3], gpui_px(1.0f));
    st_put_hsla(bst, g_gpui.border_color, g_hsla_border);
    st_put_u64(bst, g_gpui.padding[0], gpui_px(16.0f));
    st_put_u64(bst, g_gpui.padding[1], gpui_px(12.0f));
    st_put_u64(bst, g_gpui.padding[2], gpui_px(2.0f));
    st_put_u64(bst, g_gpui.padding[3], gpui_px(12.0f));
    st_put_u64(bst, g_gpui.gap[0], gpui_px(16.0f));
    st_put_u64(bst, g_gpui.gap[1], gpui_px(6.0f));

    RawDiv item_on, item_tot;
    RawAnyElement any_on, any_tot;
    build_item_div(&item_on, true, false, false, online_s[0] ? online_s : "?", g_hsla_online, g_hsla_online);
    memset(&any_on, 0, sizeof(any_on));
    g_gpui.div_into_any(&any_on, &item_on);
    g_gpui.div_push_any((uint8_t*)&bar + g_gpui.div_children, &any_on);

    build_item_div(&item_tot, false, true, false, total_s, g_hsla_ring, g_hsla_muted);
    memset(&any_tot, 0, sizeof(any_tot));
    g_gpui.div_into_any(&any_tot, &item_tot);
    g_gpui.div_push_any((uint8_t*)&bar + g_gpui.div_children, &any_tot);

    if (va && vc > 0) {
        char vc_buf[16];
        snprintf(vc_buf, sizeof(vc_buf), "%u", vc);
        RawDiv item_vc;
        RawAnyElement any_vc;
        build_item_div(&item_vc, false, false, true, vc_buf, g_hsla_muted, g_hsla_muted);
        memset(&any_vc, 0, sizeof(any_vc));
        g_gpui.div_into_any(&any_vc, &item_vc);
        g_gpui.div_push_any((uint8_t*)&bar + g_gpui.div_children, &any_vc);
    }

    RawAnyElement bar_any;
    memset(&bar_any, 0, sizeof(bar_any));
    g_gpui.div_into_any(&bar_any, &bar);

    /* 2. Body container for original member list (keeps ListScroller height flex-grow + min-h-0) */
    RawDiv body0, body1, body;
    memset(&body0, 0, sizeof(body0));
    g_gpui.div_new(&body0, g_gpui.caller_loc);
    memset(&body1, 0, sizeof(body1));
    g_gpui.div_flex(&body1, &body0);
    memset(&body, 0, sizeof(body));
    g_gpui.div_flex_col(&body, &body1);
    uint8_t* yst = g_gpui.div_style_mut(&body);
    if (yst) {
        st_put_u64(yst, g_gpui.size[0], W_FULL);
        st_put_float(yst, g_gpui.flex_grow, 1.0f);
        st_put_u64(yst, g_gpui.min_size[1], gpui_px(0.0f));
        st_put_u8(yst, g_gpui.overflow_y, OVERFLOW_HIDDEN);
    }
    g_gpui.div_push_any((uint8_t*)&body + g_gpui.div_children, &orig_list);

    RawAnyElement body_any;
    memset(&body_any, 0, sizeof(body_any));
    g_gpui.div_into_any(&body_any, &body);

    /* 3. Root vertical stack */
    RawDiv root0, root1, root;
    memset(&root0, 0, sizeof(root0));
    g_gpui.div_new(&root0, g_gpui.caller_loc);
    memset(&root1, 0, sizeof(root1));
    g_gpui.div_flex(&root1, &root0);
    memset(&root, 0, sizeof(root));
    g_gpui.div_flex_col(&root, &root1);
    uint8_t* rst = g_gpui.div_style_mut(&root);
    if (rst) {
        st_put_u64(rst, g_gpui.size[0], W_FULL);
        st_put_u64(rst, g_gpui.size[1], W_FULL);
        st_put_float(rst, g_gpui.flex_grow, 1.0f);
        st_put_u64(rst, g_gpui.min_size[1], gpui_px(0.0f));
    }
    g_gpui.div_push_any((uint8_t*)&root + g_gpui.div_children, &bar_any);
    g_gpui.div_push_any((uint8_t*)&root + g_gpui.div_children, &body_any);

    g_gpui.div_into_any(sret, &root);
    InterlockedIncrement64(&g_stat_renders);
    return ret;
}

__declspec(dllexport) int32_t sunbird_native_init(const SunbirdApi* api) {
    if (!api || api->version < 1 || !api->hook) return -1;
    g_api = *api;
    memset(&g_gpui, 0, sizeof(g_gpui));
    rgb_to_hsla(0x538866U, 1.0f, g_hsla_online);
    rgb_to_hsla(0x5E5E8DU, 1.0f, g_hsla_ring);
    rgb_to_hsla(0x52527CU, 1.0f, g_hsla_muted);
    rgb_to_hsla(0x1D1D28U, 1.0f, g_hsla_border);

    if (!load_locators()) {
        sb_log(0, "member-count-bar: failed to load locators");
        return -2;
    }
    if (!g_gpui.member_list_func) {
        sb_log(0, "member-count-bar: binary signature mismatch (Discord updated?)");
        return -3;
    }

    void* orig = NULL;
    if (g_api.hook(g_api.context, (void*)g_gpui.member_list_func, (void*)member_list_detour, &orig) != 0 || !orig) {
        sb_log(0, "member-count-bar: failed to hook ManaMemberList render");
        return -4;
    }
    g_orig_member_list = (MemberListRenderFn)orig;

    InterlockedExchange(&g_live, 1);
    sb_log(2, "member-count-bar v1.1.1: ready (ManaMemberList top bar)");
    return 0;
}

__declspec(dllexport) void sunbird_native_unload(void) {
    InterlockedExchange(&g_live, 0);
}

__declspec(dllexport) void mc_set_config(const uint8_t* arg, size_t len, SunbirdReply reply, void* slot) {
    char buf[64];
    size_t n = len < sizeof(buf) - 1 ? len : sizeof(buf) - 1;
    if (arg && n > 0) memcpy(buf, arg, n);
    buf[n] = '\0';

    int en = 1, va = 1;
    if (sscanf(buf, "%d,%d", &en, &va) >= 2) {
        AcquireSRWLockExclusive(&g_lock);
        g_cfg_enabled = en ? 1 : 0;
        g_cfg_voice_activity = va ? 1 : 0;
        ReleaseSRWLockExclusive(&g_lock);
        if (g_api.redraw) g_api.redraw(g_api.context);
    }
    if (reply) reply(slot, (const uint8_t*)"ok", 2);
}

__declspec(dllexport) void mc_set_counts(const uint8_t* arg, size_t len, SunbirdReply reply, void* slot) {
    char buf[160];
    size_t n = len < sizeof(buf) - 1 ? len : sizeof(buf) - 1;
    if (arg && n > 0) memcpy(buf, arg, n);
    buf[n] = '\0';

    char* p1 = strchr(buf, '\t');
    char* p2 = p1 ? strchr(p1 + 1, '\t') : NULL;
    char* p3 = p2 ? strchr(p2 + 1, '\t') : NULL;
    if (p1 && p2 && p3) {
        *p1 = '\0';
        *p2 = '\0';
        *p3 = '\0';
        uint64_t gid = strtoull(buf, NULL, 10);
        const char* on_s = p1 + 1;
        const char* tot_s = p2 + 1;
        uint32_t vc = (uint32_t)strtoul(p3 + 1, NULL, 10);

        AcquireSRWLockExclusive(&g_lock);
        g_cur_guild_id = gid;
        snprintf(g_online_str, sizeof(g_online_str), "%s", on_s[0] ? on_s : "?");
        snprintf(g_total_str, sizeof(g_total_str), "%s", tot_s);
        g_voice_count = vc;
        ReleaseSRWLockExclusive(&g_lock);

        if (g_api.redraw) g_api.redraw(g_api.context);
    }
    if (reply) reply(slot, (const uint8_t*)"ok", 2);
}

__declspec(dllexport) void mc_status(const uint8_t* arg, size_t len, SunbirdReply reply, void* slot) {
    (void)arg; (void)len;
    AcquireSRWLockShared(&g_lock);
    int en = g_cfg_enabled;
    int va = g_cfg_voice_activity;
    uint64_t gid = g_cur_guild_id;
    char on_s[32];
    char tot_s[32];
    uint32_t vc = g_voice_count;
    snprintf(on_s, sizeof(on_s), "%s", g_online_str);
    snprintf(tot_s, sizeof(tot_s), "%s", g_total_str[0] ? g_total_str : "-");
    ReleaseSRWLockShared(&g_lock);

    char out[256];
    snprintf(out, sizeof(out),
             "v1.1.1 hook=%d svg=%d en=%d va=%d | guild=%llu on=%s tot=%s vc=%u | renders=%lld",
             g_orig_member_list != NULL,
             (g_gpui.svg_new && g_gpui.svg_path && g_gpui.svg_into_any),
             en, va, (unsigned long long)gid, on_s, tot_s, vc,
             (long long)InterlockedCompareExchange64(&g_stat_renders, 0, 0));
    if (reply) reply(slot, (const uint8_t*)out, strlen(out));
}
