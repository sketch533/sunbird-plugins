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

/* ---------------- Config & Immutable Font Name Intern Pool ---------------- */

#define SF_INTERN_SLOTS 64
#define SF_INTERN_LEN   64

typedef struct {
    int enabled;
    int messages;
    int usernames;
    int member_names;
    int activity_names;
    int voice_names;
    int friend_names;
    int bold_usernames;
    int composer;
    float msg_size;
    float composer_size;
    const char* font_ptr;
    size_t font_len;
} ScopedFontCfg;

#ifndef SF_UNIT_TEST
static SRWLOCK g_cfg_lock = SRWLOCK_INIT;
#endif
static char g_intern[SF_INTERN_SLOTS][SF_INTERN_LEN];
static size_t g_intern_count = 0;

#ifndef SF_UNIT_TEST
static ScopedFontCfg g_cfg = {
    .enabled = 1,
    .messages = 1,
    .usernames = 1,
    .member_names = 1,
    .activity_names = 1,
    .voice_names = 1,
    .friend_names = 1,
    .bold_usernames = 1,
    .composer = 1,
    .msg_size = 0.0f,
    .composer_size = 15.0f,
    .font_ptr = "",
    .font_len = 0,
};
#endif

/*
 * Append-only intern pool: pointers handed to GPUI/Mana as SharedString::STATIC
 * are never overwritten or freed for the lifetime of the process.
 */
static const char* intern_font_locked(const char* name, size_t len, size_t* out_len) {
    if (!name) {
        if (out_len) *out_len = 0;
        return "";
    }
    while (len > 0 && (name[0] == ' ' || name[0] == '\t')) { name++; len--; }
    while (len > 0 && (name[len - 1] == ' ' || name[len - 1] == '\t' || name[len - 1] == '\r' || name[len - 1] == '\n')) {
        len--;
    }
    if (len == 0) {
        if (out_len) *out_len = 0;
        return "";
    }
    if (len >= SF_INTERN_LEN) len = SF_INTERN_LEN - 1;

    for (size_t i = 0; i < g_intern_count; i++) {
        if (strlen(g_intern[i]) == len && memcmp(g_intern[i], name, len) == 0) {
            if (out_len) *out_len = len;
            return g_intern[i];
        }
    }
    if (g_intern_count < SF_INTERN_SLOTS) {
        char* slot = g_intern[g_intern_count++];
        memcpy(slot, name, len);
        slot[len] = '\0';
        if (out_len) *out_len = len;
        return slot;
    }
    /* Pool full: keep first slot safely */
    if (out_len) *out_len = strlen(g_intern[0]);
    return g_intern[0];
}

/*
 * Parses "<enabled>,<messages>,<usernames>,<memberNames>,<activityNames>,<voiceNames>,<friendNames>,<boldUsernames>,<composer>,<msgSize>,<composerSize>,<fontName>"
 */
static bool parse_config_str(const char* raw, size_t len, ScopedFontCfg* out, char* font_buf, size_t font_cap) {
    if (!raw || !out || !font_buf || font_cap == 0) return false;
    char buf[512];
    size_t n = (len < sizeof(buf) - 1) ? len : (sizeof(buf) - 1);
    memcpy(buf, raw, n);
    buf[n] = '\0';

    int vals[9] = {1, 1, 1, 1, 1, 1, 1, 1, 1};
    float fvals[2] = {0.0f, 15.0f};
    char* p = buf;
    for (int i = 0; i < 9; i++) {
        char* comma = strchr(p, ',');
        if (!comma) return false;
        *comma = '\0';
        vals[i] = atoi(p) ? 1 : 0;
        p = comma + 1;
    }
    for (int i = 0; i < 2; i++) {
        char* comma = strchr(p, ',');
        if (!comma) return false;
        *comma = '\0';
        float v = (float)atof(p);
        if (v < 0.0f) v = 0.0f;
        if (v > 64.0f) v = 64.0f;
        fvals[i] = v;
        p = comma + 1;
    }

    size_t flen = strlen(p);
    while (flen > 0 && (p[flen - 1] == '\r' || p[flen - 1] == '\n' || p[flen - 1] == ' ')) {
        p[--flen] = '\0';
    }
    while (*p == ' ' || *p == '\t') p++;
    snprintf(font_buf, font_cap, "%s", p);

    out->enabled = vals[0];
    out->messages = vals[1];
    out->usernames = vals[2];
    out->member_names = vals[3];
    out->activity_names = vals[4];
    out->voice_names = vals[5];
    out->friend_names = vals[6];
    out->bold_usernames = vals[7];
    out->composer = vals[8];
    out->msg_size = fvals[0];
    out->composer_size = fvals[1];
    return true;
}

#ifdef SF_UNIT_TEST
int main(void) {
    int fails = 0;
    size_t l1 = 0, l2 = 0, l3 = 0;
    const char* p1 = intern_font_locked("JetBrains Mono", 14, &l1);
    const char* p2 = intern_font_locked("Fira Code", 9, &l2);
    const char* p3 = intern_font_locked("  JetBrains Mono  ", 18, &l3);

    if (l1 != 14 || strcmp(p1, "JetBrains Mono") != 0) { printf("FAIL p1\n"); fails++; }
    if (l2 != 9  || strcmp(p2, "Fira Code") != 0)      { printf("FAIL p2\n"); fails++; }
    if (p3 != p1 || l3 != 14)                          { printf("FAIL intern dedup\n"); fails++; }
    if (p1 == p2)                                      { printf("FAIL p1==p2\n"); fails++; }
    if (strcmp(p1, "JetBrains Mono") != 0)             { printf("FAIL p1 mutated\n"); fails++; }

    ScopedFontCfg c = {0};
    char fbuf[64] = {0};
    const char* sample = "1,1,0,1,1,1,0,1,1,0,14,JetBrains Mono";
    if (!parse_config_str(sample, strlen(sample), &c, fbuf, sizeof(fbuf))) {
        printf("FAIL parse_config_str\n"); fails++;
    } else {
        if (c.enabled != 1 || c.messages != 1 || c.usernames != 0 || c.member_names != 1 ||
            c.activity_names != 1 || c.voice_names != 1 || c.friend_names != 0 ||
            c.bold_usernames != 1 || c.composer != 1 || c.msg_size != 0.0f || c.composer_size != 14.0f ||
            strcmp(fbuf, "JetBrains Mono") != 0) {
            printf("FAIL parsed values mismatch\n"); fails++;
        }
    }

    ScopedFontCfg c2 = {0};
    char fbuf2[64] = {0};
    const char* sample2 = "1,1,1,1,0,1,1,0,1,15.5,15,Fira Code";
    if (!parse_config_str(sample2, strlen(sample2), &c2, fbuf2, sizeof(fbuf2))) {
        printf("FAIL parse_config_str sample2\n"); fails++;
    } else {
        if (c2.enabled != 1 || c2.activity_names != 0 || c2.bold_usernames != 0 ||
            c2.msg_size != 15.5f || c2.composer_size != 15.0f || strcmp(fbuf2, "Fira Code") != 0) {
            printf("FAIL parsed values mismatch sample2\n"); fails++;
        }
    }

    if (parse_config_str("1,2,3", 5, &c, fbuf, sizeof(fbuf))) {
        printf("FAIL short config accepted\n"); fails++;
    }

    const char* old_cfg = "1,1,0,1,1,0,1,1,15.5,14,JetBrains Mono";
    if (parse_config_str(old_cfg, strlen(old_cfg), &c, fbuf, sizeof(fbuf))) {
        printf("FAIL old 8-bool config accepted\n"); fails++;
    }

    if (fails == 0) {
        printf("SF unit tests: ALL PASSED\n");
        return 0;
    }
    printf("SF unit tests: %d FAILED\n", fails);
    return 1;
}
#else

/* ---------------- Sunbird Native ABI & Discord.exe Hooks ---------------- */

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
    uint8_t pad[7];
    const char* ptr;
    size_t len;
} SharedString;

/* Verified RVAs for Discord Phoenix 2.0.36116.0 (ZERO overlap with Sunbird hooks) */
#define MSG_BODY_WRAPPER_RVA   0x06B5DB4Au
#define TYPO_1_WRAP_RVA        0x083A18E0u
#define TYPO_2_INNER_RVA       0x10AA5F8Eu
#define TYPO_2_WRAP_RVA        0x10AA5D75u
#define TYPO_3_WRAP_RVA        0x0735149Eu
#define COMPOSER_WRAPPER_RVA   0x073576E0u
#define DIV_TYPOGRAPHY_RVA     0x0A1BC090u
#define DIV_FONT_FAMILY_RVA    0x0A052540u
#define MANA_TEXT_NEW_RVA      0x0A1CD9C0u

#define HEADER_NAME_RET_RVA    0x06F9BC36u
#define MEMBER_NAME_RET_RVA    0x0EA9CCD7u
#define ACTIVITY_NAME_RET_RVA  0x0EAB08BAu
#define REPLY_BAR_NAME_RET_RVA 0x06F0A0A3u
#define VU_NAME_TYPO_RET_RVA   0x059F8EF2u
#define FRIEND_TEXT_RET_1_RVA  0x0320B1B6u
#define FRIEND_TEXT_RET_2_RVA  0x0320B71Du

#define NODE_FONT_FAMILY_1_RVA 0x08323282u
#define NODE_FONT_SIZE_1_RVA   0x083237C6u
#define NODE_FONT_WEIGHT_1_RVA 0x083A130Bu

#define NODE_FONT_FAMILY_2_RVA 0x10A97014u
#define NODE_FONT_WEIGHT_2_RVA 0x10AA5192u

#define NODE_FONT_FAMILY_3_RVA 0x06FDB006u
#define NODE_FONT_WEIGHT_3_RVA 0x07350BAEu

#define W_FULL                 0x3F80000000000002ULL

static inline uint64_t gpui_px(float px) {
    uint32_t bits = 0;
    memcpy(&bits, &px, sizeof(bits));
    return ((uint64_t)bits) << 32;
}

/* Function typedefs */
typedef void* (*NodeFontFamilyFn)(void* node, const char* ptr, size_t len);
typedef void* (*NodeFloatFn)(void* node, float val);

typedef void* (*MsgBodyWrapperFn)(uintptr_t a0, uintptr_t a1);
typedef void* (*Typo1WrapFn)(void* node, uint32_t style);
typedef void* (*Typo2InnerFn)(void* node, uint32_t style, uint8_t compact);
typedef void* (*ComposerWrapperFn)(RawAnyElement* sret, uintptr_t a1, uintptr_t a2, uintptr_t a3, uintptr_t a4, uintptr_t a5);
typedef void* (*DivFontFamilyFn)(RawDiv* sret, RawDiv* div, const char* ptr, size_t len);
typedef void* (*DivTypographyFn)(RawDiv* sret, RawDiv* div, uint16_t style, uint8_t flag);
typedef void* (*ManaTextNewFn)(void* sret, uint16_t variant, void* text_ss, const void* caller_loc);

typedef void*    (*DivNewFn)(RawDiv* out, const void* caller_loc);
typedef void*    (*DivMutFn)(RawDiv* out, RawDiv* div);
typedef uint8_t* (*DivStyleMutFn)(RawDiv* div);
typedef void*    (*DivIntoAnyFn)(RawAnyElement* sret, RawDiv* div);
typedef void     (*DivPushAnyFn)(void* children, RawAnyElement* child);

typedef struct {
    const void* caller_loc;
    DivNewFn div_new;
    DivMutFn div_flex_col;
    DivStyleMutFn div_style_mut;
    DivIntoAnyFn div_into_any;
    DivPushAnyFn div_push_any;
    size_t div_size;
    size_t off_div_children;
    size_t off_font_family;
    size_t off_font_size;
    size_t off_font_weight;
    size_t off_flex_grow;
    size_t off_size0;
    size_t off_min_size0;
    size_t style_bytes;
} GpuiSyms;

static SunbirdApi g_api;
static uintptr_t g_image_base = 0;
static volatile LONG g_live = 0;
static bool g_gpui_ok = false;
static GpuiSyms g_gpui;

static NodeFontFamilyFn g_node_font_family_1 = NULL;
static NodeFloatFn      g_node_font_size_1   = NULL;
static NodeFloatFn      g_node_font_weight_1 = NULL;
static NodeFontFamilyFn g_node_font_family_2 = NULL;
static NodeFloatFn      g_node_font_weight_2 = NULL;
static NodeFontFamilyFn g_node_font_family_3 = NULL;
static NodeFloatFn      g_node_font_weight_3 = NULL;
static DivFontFamilyFn  g_div_font_family    = NULL;

static MsgBodyWrapperFn  g_orig_msg_body  = NULL;
static Typo1WrapFn       g_orig_typo1     = NULL;
static Typo2InnerFn      g_orig_typo2     = NULL;
static Typo1WrapFn       g_orig_typo2_wrap = NULL;
static Typo1WrapFn       g_orig_typo3_wrap = NULL;
static ComposerWrapperFn g_orig_composer  = NULL;
static DivTypographyFn   g_orig_div_typo  = NULL;
static ManaTextNewFn     g_orig_mana_text = NULL;

static _Thread_local int tls_in_msg_body = 0;

static volatile LONG g_cnt_msg = 0;
static volatile LONG g_cnt_msg_nested = 0;
static volatile LONG g_cnt_header_name = 0;
static volatile LONG g_cnt_reply_name = 0;
static volatile LONG g_cnt_member_name = 0;
static volatile LONG g_cnt_activity_name = 0;
static volatile LONG g_cnt_voice_name = 0;
static volatile LONG g_cnt_friend_name = 0;
static volatile LONG g_cnt_composer = 0;

static void sb_log(uint32_t level, const char* msg) {
    if (g_api.log && msg) g_api.log(g_api.context, level, (const uint8_t*)msg, strlen(msg));
}

/* ---------------- Minimal JSON Parser (matches whos_watching.c) ---------------- */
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
static bool json_find_field(const char* s, size_t os, size_t oe, const char* key, size_t* vs, size_t* ve) {
    size_t klen = strlen(key);
    size_t p = skip_ws(s, os, oe);
    if (p >= oe || s[p] != '{') return false;
    p++;
    while (p < oe) {
        p = skip_ws(s, p, oe);
        if (p >= oe || s[p] == '}') return false;
        if (s[p] == ',') { p++; continue; }
        if (s[p] != '"') return false;
        size_t ks = p + 1;
        size_t ke_q = skip_str(s, p, oe);
        if (ke_q <= ks) return false;
        size_t ke = ke_q - 1;
        p = skip_ws(s, ke_q, oe);
        if (p >= oe || s[p] != ':') return false;
        p = skip_ws(s, p + 1, oe);
        size_t val_s = p;
        size_t val_e = skip_value(s, p, oe);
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

static bool load_gpui_locators(void) {
    StrSlot home = {0};
    if (!g_api.query || g_api.query(g_api.context, (const uint8_t*)"home", 4, reply_str, &home) != 0 || home.len == 0) {
        return false;
    }
    char path_utf8[2100];
    snprintf(path_utf8, sizeof(path_utf8), "%s\\locators.json", home.buf);
    wchar_t path_w[2100];
    if (MultiByteToWideChar(CP_UTF8, 0, path_utf8, -1, path_w, 2100) <= 0) return false;

    HANDLE hf = CreateFileW(path_w, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (hf == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER fsz;
    if (!GetFileSizeEx(hf, &fsz) || fsz.QuadPart <= 0 || fsz.QuadPart > 8 * 1024 * 1024) {
        CloseHandle(hf);
        return false;
    }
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

    uint64_t saved_base = 0;
    if (!json_get_u64(buf, 0, len, "base", &saved_base) || saved_base == 0) { free(buf); return false; }
    size_t res_s = 0, res_e = len;
    if (!json_find_field(buf, 0, len, "results", &res_s, &res_e)) { res_s = 0; res_e = len; }

    #define REBASE(val) ((uintptr_t)(cur_base + ((uint64_t)(val) - saved_base)))

    bool ok = true;
    size_t s1, e1, ok_s, ok_e;
    uint64_t v = 0;

    if (json_find_field(buf, res_s, res_e, "locate::gpui::gpui", &s1, &e1) &&
        json_find_field(buf, s1, e1, "Ok", &ok_s, &ok_e)) {
        ok &= json_get_u64(buf, ok_s, ok_e, "caller_loc", &v);    g_gpui.caller_loc    = (const void*)REBASE(v);
        ok &= json_get_u64(buf, ok_s, ok_e, "div_new", &v);       g_gpui.div_new       = (DivNewFn)REBASE(v);
        ok &= json_get_u64(buf, ok_s, ok_e, "div_flex_col", &v);  g_gpui.div_flex_col  = (DivMutFn)REBASE(v);
        ok &= json_get_u64(buf, ok_s, ok_e, "div_style_mut", &v); g_gpui.div_style_mut = (DivStyleMutFn)REBASE(v);
        ok &= json_get_u64(buf, ok_s, ok_e, "div_into_any", &v);  g_gpui.div_into_any  = (DivIntoAnyFn)REBASE(v);
        ok &= json_get_u64(buf, ok_s, ok_e, "div_push_any", &v);  g_gpui.div_push_any  = (DivPushAnyFn)REBASE(v);
    } else ok = false;

    if (json_find_field(buf, res_s, res_e, "gpui_layout::gpui_layouts", &s1, &e1) &&
        json_find_field(buf, s1, e1, "Ok", &ok_s, &ok_e)) {
        size_t div_s, div_e, st_s, st_e;
        if (json_find_field(buf, ok_s, ok_e, "div", &div_s, &div_e)) {
            ok &= json_get_u64(buf, div_s, div_e, "size", &v);
            g_gpui.div_size = (size_t)v;
            ok &= json_get_u64(buf, div_s, div_e, "children", &v);
            g_gpui.off_div_children = (size_t)v;
        } else ok = false;
        if (json_find_field(buf, ok_s, ok_e, "style", &st_s, &st_e)) {
            size_t sz_arr[2] = {0}, min_arr[2] = {0};
            ok &= json_get_u64(buf, st_s, st_e, "bytes", &v);       g_gpui.style_bytes     = (size_t)v;
            ok &= json_get_u64(buf, st_s, st_e, "font_family", &v); g_gpui.off_font_family = (size_t)v;
            ok &= json_get_u64(buf, st_s, st_e, "font_size", &v);   g_gpui.off_font_size   = (size_t)v;
            ok &= json_get_u64(buf, st_s, st_e, "font_weight", &v); g_gpui.off_font_weight = (size_t)v;
            ok &= json_get_u64(buf, st_s, st_e, "flex_grow", &v);   g_gpui.off_flex_grow   = (size_t)v;
            ok &= json_get_u64_arr(buf, st_s, st_e, "size", sz_arr, 2);      g_gpui.off_size0     = sz_arr[0];
            ok &= json_get_u64_arr(buf, st_s, st_e, "min_size", min_arr, 2); g_gpui.off_min_size0 = min_arr[0];
        } else ok = false;
    } else ok = false;

    #undef REBASE
    free(buf);

    if (ok) {
        if (g_gpui.div_size == 0 || g_gpui.div_size > sizeof(RawDiv) ||
            g_gpui.off_font_family + sizeof(SharedString) > g_gpui.style_bytes ||
            g_gpui.off_font_size + sizeof(uint64_t) > g_gpui.style_bytes ||
            g_gpui.off_font_weight + 8 > g_gpui.style_bytes ||
            g_gpui.off_flex_grow + 8 > g_gpui.style_bytes ||
            g_gpui.off_size0 + 8 > g_gpui.style_bytes ||
            g_gpui.off_min_size0 + 8 > g_gpui.style_bytes) {
            ok = false;
        }
    }
    return ok;
}

static ScopedFontCfg snapshot_cfg(void) {
    AcquireSRWLockShared(&g_cfg_lock);
    ScopedFontCfg c = g_cfg;
    ReleaseSRWLockShared(&g_cfg_lock);
    return c;
}

/* ---------------- Hook Detours ---------------- */

static void* msg_body_wrapper_detour(uintptr_t a0, uintptr_t a1) {
    tls_in_msg_body++;
    void* node = g_orig_msg_body(a0, a1);
    tls_in_msg_body--;

    if (InterlockedCompareExchange(&g_live, 0, 0) != 0 && node) {
        ScopedFontCfg cfg = snapshot_cfg();
        if (cfg.enabled && cfg.messages && cfg.font_len > 0) {
            node = g_node_font_family_1(node, cfg.font_ptr, cfg.font_len);
            if (node && cfg.msg_size > 0.0f) {
                node = g_node_font_size_1(node, cfg.msg_size);
                if (node) node = g_node_font_weight_1(node, 400.0f);
            }
            InterlockedIncrement(&g_cnt_msg);
        }
    }
    return node;
}

static void* typo1_wrap_detour(void* node, uint32_t style) {
    uintptr_t ret_rva = (uintptr_t)__builtin_return_address(0) - g_image_base;
    void* res = g_orig_typo1(node, style);

    if (InterlockedCompareExchange(&g_live, 0, 0) != 0 && res) {
        ScopedFontCfg cfg = snapshot_cfg();
        if (cfg.enabled && cfg.font_len > 0) {
            if (ret_rva == HEADER_NAME_RET_RVA && cfg.usernames) {
                res = g_node_font_family_1(res, cfg.font_ptr, cfg.font_len);
                if (res && cfg.bold_usernames) {
                    res = g_node_font_weight_1(res, 700.0f);
                }
                InterlockedIncrement(&g_cnt_header_name);
            } else if (tls_in_msg_body > 0 && cfg.messages) {
                res = g_node_font_family_1(res, cfg.font_ptr, cfg.font_len);
                InterlockedIncrement(&g_cnt_msg_nested);
            }
        }
    }
    return res;
}

static void* typo2_inner_detour(void* node, uint32_t style, uint8_t compact) {
    uintptr_t ret_rva = (uintptr_t)__builtin_return_address(0) - g_image_base;
    void* res = g_orig_typo2(node, style, compact);

    if (InterlockedCompareExchange(&g_live, 0, 0) != 0 && res && ret_rva == MEMBER_NAME_RET_RVA) {
        ScopedFontCfg cfg = snapshot_cfg();
        if (cfg.enabled && cfg.member_names && cfg.font_len > 0) {
            res = g_node_font_family_2(res, cfg.font_ptr, cfg.font_len);
            if (res && cfg.bold_usernames) {
                res = g_node_font_weight_2(res, 700.0f);
            }
            InterlockedIncrement(&g_cnt_member_name);
        }
    }
    return res;
}

static void* typo2_wrap_detour(void* node, uint32_t style) {
    uintptr_t ret_rva = (uintptr_t)__builtin_return_address(0) - g_image_base;
    void* res = g_orig_typo2_wrap(node, style);

    if (InterlockedCompareExchange(&g_live, 0, 0) != 0 && res && ret_rva == ACTIVITY_NAME_RET_RVA) {
        ScopedFontCfg cfg = snapshot_cfg();
        if (cfg.enabled && cfg.activity_names && cfg.font_len > 0) {
            res = g_node_font_family_2(res, cfg.font_ptr, cfg.font_len);
            if (res && cfg.bold_usernames) {
                res = g_node_font_weight_2(res, 700.0f);
            }
            InterlockedIncrement(&g_cnt_activity_name);
        }
    }
    return res;
}

static void* typo3_wrap_detour(void* node, uint32_t style) {
    uintptr_t ret_rva = (uintptr_t)__builtin_return_address(0) - g_image_base;
    void* res = g_orig_typo3_wrap(node, style);

    if (InterlockedCompareExchange(&g_live, 0, 0) != 0 && res && ret_rva == REPLY_BAR_NAME_RET_RVA) {
        ScopedFontCfg cfg = snapshot_cfg();
        if (cfg.enabled && cfg.usernames && cfg.font_len > 0) {
            res = g_node_font_family_3(res, cfg.font_ptr, cfg.font_len);
            if (res && cfg.bold_usernames) {
                res = g_node_font_weight_3(res, 700.0f);
            }
            InterlockedIncrement(&g_cnt_reply_name);
        }
    }
    return res;
}

static void* composer_wrapper_detour(RawAnyElement* sret, uintptr_t a1, uintptr_t a2, uintptr_t a3, uintptr_t a4, uintptr_t a5) {
    g_orig_composer(sret, a1, a2, a3, a4, a5);

    if (InterlockedCompareExchange(&g_live, 0, 0) != 0 && g_gpui_ok && sret) {
        ScopedFontCfg cfg = snapshot_cfg();
        if (cfg.enabled && cfg.composer && cfg.font_len > 0) {
            RawAnyElement child = *sret;

            RawDiv d0;
            RawDiv wrap;
            memset(&d0, 0, sizeof(d0));
            memset(&wrap, 0, sizeof(wrap));
            g_gpui.div_new(&d0, g_gpui.caller_loc);
            g_gpui.div_flex_col(&wrap, &d0);

            uint8_t* st = g_gpui.div_style_mut(&wrap);
            if (st) {
                uint64_t wfull = W_FULL;
                uint64_t zero_px = gpui_px(0.0f);
                uint32_t some_tag = 1;
                float one_f = 1.0f;
                memcpy(st + g_gpui.off_size0, &wfull, sizeof(wfull));
                memcpy(st + g_gpui.off_min_size0, &zero_px, sizeof(zero_px));
                memcpy(st + g_gpui.off_flex_grow, &some_tag, sizeof(some_tag));
                memcpy(st + g_gpui.off_flex_grow + 4, &one_f, sizeof(one_f));

                SharedString ss;
                ss.tag = 0x18; /* SharedString::STATIC */
                memset(ss.pad, 0, sizeof(ss.pad));
                ss.ptr = cfg.font_ptr;
                ss.len = cfg.font_len;
                memcpy(st + g_gpui.off_font_family, &ss, sizeof(ss));

                if (cfg.composer_size > 0.0f) {
                    uint64_t csz = gpui_px(cfg.composer_size);
                    memcpy(st + g_gpui.off_font_size, &csz, sizeof(csz));
                }
            }

            void* children_vec = (uint8_t*)&wrap + g_gpui.off_div_children;
            g_gpui.div_push_any(children_vec, &child);
            g_gpui.div_into_any(sret, &wrap);
            InterlockedIncrement(&g_cnt_composer);
        }
    }
    return sret;
}

static void* div_typography_detour(RawDiv* sret, RawDiv* div, uint16_t style, uint8_t flag) {
    uintptr_t ret_rva = (uintptr_t)__builtin_return_address(0) - g_image_base;
    void* res = g_orig_div_typo(sret, div, style, flag);

    if (InterlockedCompareExchange(&g_live, 0, 0) != 0 && g_gpui_ok && sret && ret_rva == VU_NAME_TYPO_RET_RVA) {
        ScopedFontCfg cfg = snapshot_cfg();
        if (cfg.enabled && cfg.voice_names && cfg.font_len > 0) {
            RawDiv tmp;
            memset(&tmp, 0, sizeof(tmp));
            g_div_font_family(&tmp, sret, cfg.font_ptr, cfg.font_len);
            memcpy(sret, &tmp, g_gpui.div_size);
            if (cfg.bold_usernames) {
                uint8_t* st = g_gpui.div_style_mut(sret);
                if (st) {
                    uint32_t some_tag = 1;
                    float w = 700.0f;
                    memcpy(st + g_gpui.off_font_weight, &some_tag, sizeof(some_tag));
                    memcpy(st + g_gpui.off_font_weight + 4, &w, sizeof(w));
                }
            }
            InterlockedIncrement(&g_cnt_voice_name);
        }
    }
    return res;
}

static void* mana_text_new_detour(void* sret, uint16_t variant, void* text_ss, const void* caller_loc) {
    uintptr_t ret_rva = (uintptr_t)__builtin_return_address(0) - g_image_base;
    void* res = g_orig_mana_text(sret, variant, text_ss, caller_loc);

    if (InterlockedCompareExchange(&g_live, 0, 0) != 0 && g_gpui_ok && sret &&
        (ret_rva == FRIEND_TEXT_RET_1_RVA || ret_rva == FRIEND_TEXT_RET_2_RVA)) {
        ScopedFontCfg cfg = snapshot_cfg();
        if (cfg.enabled && cfg.friend_names && cfg.font_len > 0) {
            /*
             * ManaText stores its StyleRefinement (640 bytes) directly at sret + 0x10,
             * freshly initialized by StyleRefinement::default(), and ManaText::render_once
             * merges it via StyleRefinement::refine after Div::typography.
             */
            uint8_t* st = (uint8_t*)sret + 0x10;
            uint8_t old_tag = st[g_gpui.off_font_family];
            if (old_tag == 0xFF || old_tag < 0x19) {
                SharedString ss;
                ss.tag = 0x18; /* SharedString::STATIC */
                memset(ss.pad, 0, sizeof(ss.pad));
                ss.ptr = cfg.font_ptr;
                ss.len = cfg.font_len;
                memcpy(st + g_gpui.off_font_family, &ss, sizeof(ss));
            }
            if (cfg.bold_usernames) {
                uint32_t some_tag = 1;
                float w = 700.0f;
                memcpy(st + g_gpui.off_font_weight, &some_tag, sizeof(some_tag));
                memcpy(st + g_gpui.off_font_weight + 4, &w, sizeof(w));
            }
            InterlockedIncrement(&g_cnt_friend_name);
        }
    }
    return res;
}

/* ---------------- Exports ---------------- */

__declspec(dllexport) int32_t sunbird_native_init(const SunbirdApi* api) {
    if (!api || api->version < 1 || !api->hook) return -1;
    g_api = *api;

    uintptr_t base = (uintptr_t)GetModuleHandleW(NULL);
    if (!base) {
        sb_log(0, "scoped-font: GetModuleHandleW(NULL) failed");
        return -2;
    }
    g_image_base = base;

    /* Default font: JetBrains Mono */
    AcquireSRWLockExclusive(&g_cfg_lock);
    size_t flen = 0;
    g_cfg.font_ptr = intern_font_locked("JetBrains Mono", 14, &flen);
    g_cfg.font_len = flen;
    ReleaseSRWLockExclusive(&g_cfg_lock);

    /* Resolve direct Mana node helpers */
    g_node_font_family_1 = (NodeFontFamilyFn)(base + NODE_FONT_FAMILY_1_RVA);
    g_node_font_size_1   = (NodeFloatFn)(base + NODE_FONT_SIZE_1_RVA);
    g_node_font_weight_1 = (NodeFloatFn)(base + NODE_FONT_WEIGHT_1_RVA);
    g_node_font_family_2 = (NodeFontFamilyFn)(base + NODE_FONT_FAMILY_2_RVA);
    g_node_font_weight_2 = (NodeFloatFn)(base + NODE_FONT_WEIGHT_2_RVA);
    g_node_font_family_3 = (NodeFontFamilyFn)(base + NODE_FONT_FAMILY_3_RVA);
    g_node_font_weight_3 = (NodeFloatFn)(base + NODE_FONT_WEIGHT_3_RVA);
    g_div_font_family    = (DivFontFamilyFn)(base + DIV_FONT_FAMILY_RVA);

    g_gpui_ok = load_gpui_locators();
    if (!g_gpui_ok) {
        sb_log(1, "scoped-font: GPUI locators unavailable (composer font wrapper skipped)");
    }

    int h_ok = 0;
    void* orig = NULL;

    uint8_t* t_msg = (uint8_t*)(base + MSG_BODY_WRAPPER_RVA);
    if (*t_msg == 0x55 && g_api.hook(g_api.context, t_msg, (void*)msg_body_wrapper_detour, &orig) == 0 && orig) {
        g_orig_msg_body = (MsgBodyWrapperFn)orig;
        h_ok++;
    } else {
        sb_log(0, "scoped-font: failed to hook msg_body_wrapper");
    }

    orig = NULL;
    uint8_t* t_t1 = (uint8_t*)(base + TYPO_1_WRAP_RVA);
    if (*t_t1 == 0x55 && g_api.hook(g_api.context, t_t1, (void*)typo1_wrap_detour, &orig) == 0 && orig) {
        g_orig_typo1 = (Typo1WrapFn)orig;
        h_ok++;
    } else {
        sb_log(0, "scoped-font: failed to hook typo1_wrap");
    }

    orig = NULL;
    uint8_t* t_t2 = (uint8_t*)(base + TYPO_2_INNER_RVA);
    if (*t_t2 == 0x55 && g_api.hook(g_api.context, t_t2, (void*)typo2_inner_detour, &orig) == 0 && orig) {
        g_orig_typo2 = (Typo2InnerFn)orig;
        h_ok++;
    } else {
        sb_log(0, "scoped-font: failed to hook typo2_inner");
    }

    orig = NULL;
    uint8_t* t_t2w = (uint8_t*)(base + TYPO_2_WRAP_RVA);
    if (*t_t2w == 0x55 && g_api.hook(g_api.context, t_t2w, (void*)typo2_wrap_detour, &orig) == 0 && orig) {
        g_orig_typo2_wrap = (Typo1WrapFn)orig;
        h_ok++;
    } else {
        sb_log(1, "scoped-font: failed to hook typo2_wrap");
    }

    orig = NULL;
    uint8_t* t_t3w = (uint8_t*)(base + TYPO_3_WRAP_RVA);
    if (*t_t3w == 0x55 && g_api.hook(g_api.context, t_t3w, (void*)typo3_wrap_detour, &orig) == 0 && orig) {
        g_orig_typo3_wrap = (Typo1WrapFn)orig;
        h_ok++;
    } else {
        sb_log(1, "scoped-font: failed to hook typo3_wrap");
    }

    if (g_gpui_ok) {
        orig = NULL;
        uint8_t* t_cmp = (uint8_t*)(base + COMPOSER_WRAPPER_RVA);
        if (*t_cmp == 0x56 && g_api.hook(g_api.context, t_cmp, (void*)composer_wrapper_detour, &orig) == 0 && orig) {
            g_orig_composer = (ComposerWrapperFn)orig;
            h_ok++;
        } else {
            sb_log(1, "scoped-font: failed to hook composer_wrapper");
        }

        orig = NULL;
        uint8_t* t_dt = (uint8_t*)(base + DIV_TYPOGRAPHY_RVA);
        if (*t_dt == 0x55 && g_api.hook(g_api.context, t_dt, (void*)div_typography_detour, &orig) == 0 && orig) {
            g_orig_div_typo = (DivTypographyFn)orig;
            h_ok++;
        } else {
            sb_log(1, "scoped-font: failed to hook div_typography");
        }

        orig = NULL;
        uint8_t* t_mt = (uint8_t*)(base + MANA_TEXT_NEW_RVA);
        if (*t_mt == 0x55 && g_api.hook(g_api.context, t_mt, (void*)mana_text_new_detour, &orig) == 0 && orig) {
            g_orig_mana_text = (ManaTextNewFn)orig;
            h_ok++;
        } else {
            sb_log(1, "scoped-font: failed to hook mana_text_new");
        }
    }

    if (h_ok == 0) return -3;

    InterlockedExchange(&g_live, 1);
    char msg[128];
    snprintf(msg, sizeof(msg), "scoped-font v1.1.0: ready (%d/8 hooks, gpui=%d)", h_ok, g_gpui_ok ? 1 : 0);
    sb_log(2, msg);
    return 0;
}

__declspec(dllexport) void sunbird_native_unload(void) {
    InterlockedExchange(&g_live, 0);
}

__declspec(dllexport) void sf_set_config(const uint8_t* arg, size_t len, SunbirdReply reply, void* slot) {
    ScopedFontCfg parsed = {0};
    char fbuf[SF_INTERN_LEN] = {0};
    if (arg && len > 0 && parse_config_str((const char*)arg, len, &parsed, fbuf, sizeof(fbuf))) {
        AcquireSRWLockExclusive(&g_cfg_lock);
        size_t flen = 0;
        parsed.font_ptr = intern_font_locked(fbuf, strlen(fbuf), &flen);
        parsed.font_len = flen;
        g_cfg = parsed;
        ReleaseSRWLockExclusive(&g_cfg_lock);
        if (g_api.redraw) g_api.redraw(g_api.context);
    }
    if (reply) reply(slot, (const uint8_t*)"ok", 2);
}

__declspec(dllexport) void sf_status(const uint8_t* arg, size_t len, SunbirdReply reply, void* slot) {
    (void)arg; (void)len;
    ScopedFontCfg cfg = snapshot_cfg();
    char out[256];
    snprintf(out, sizeof(out),
             "v1.1.0 hooks=%d%d%d%d%d%d%d%d gpui=%d en=%d font='%s' msg=%ld(+%ld) hdr=%ld rep=%ld mem=%ld act=%ld vc=%ld fr=%ld cmp=%ld msz=%.0f",
             g_orig_msg_body != NULL,
             g_orig_typo1 != NULL,
             g_orig_typo2 != NULL,
             g_orig_typo2_wrap != NULL,
             g_orig_typo3_wrap != NULL,
             g_orig_composer != NULL,
             g_orig_div_typo != NULL,
             g_orig_mana_text != NULL,
             g_gpui_ok ? 1 : 0,
             cfg.enabled,
             cfg.font_ptr ? cfg.font_ptr : "",
             InterlockedCompareExchange(&g_cnt_msg, 0, 0),
             InterlockedCompareExchange(&g_cnt_msg_nested, 0, 0),
             InterlockedCompareExchange(&g_cnt_header_name, 0, 0),
             InterlockedCompareExchange(&g_cnt_reply_name, 0, 0),
             InterlockedCompareExchange(&g_cnt_member_name, 0, 0),
             InterlockedCompareExchange(&g_cnt_activity_name, 0, 0),
             InterlockedCompareExchange(&g_cnt_voice_name, 0, 0),
             InterlockedCompareExchange(&g_cnt_friend_name, 0, 0),
             InterlockedCompareExchange(&g_cnt_composer, 0, 0),
             cfg.msg_size);
    if (reply) reply(slot, (const uint8_t*)out, strlen(out));
}

#endif /* !SF_UNIT_TEST */
