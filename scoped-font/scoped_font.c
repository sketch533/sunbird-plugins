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

#include "../common/sb_scan.h"
#include "sf_scan.h"

typedef struct __attribute__((aligned(16))) { uint8_t b[256]; } RawDiv;
typedef struct __attribute__((aligned(8)))  { uint8_t b[32];  } RawAnyElement;

typedef struct __attribute__((aligned(8))) {
    uint8_t tag;
    uint8_t pad[7];
    const char* ptr;
    size_t len;
} SharedString;

#define W_FULL 0x3F80000000000002ULL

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
static SfScan g_scan;
static char g_cache_tag[24] = "none";

static NodeFontFamilyFn g_node_font_family_1 = NULL;
static NodeFloatFn      g_node_font_size_1   = NULL;
static NodeFloatFn      g_node_font_weight_1 = NULL;
static NodeFontFamilyFn g_node_font_family_2 = NULL;
static NodeFloatFn      g_node_font_weight_2 = NULL;
static NodeFontFamilyFn g_node_font_family_3 = NULL;
static NodeFloatFn      g_node_font_weight_3 = NULL;
static DivFontFamilyFn  g_div_font_family    = NULL;
static NodeFontFamilyFn g_node_font_family_4 = NULL;
static NodeFloatFn      g_node_font_weight_4 = NULL;

static MsgBodyWrapperFn  g_orig_msg_body   = NULL;
static Typo1WrapFn       g_orig_typo1      = NULL;
static Typo2InnerFn      g_orig_typo2      = NULL;
static Typo1WrapFn       g_orig_typo2_wrap = NULL;
static Typo1WrapFn       g_orig_typo3_wrap = NULL;
static ComposerWrapperFn g_orig_composer   = NULL;
static DivTypographyFn   g_orig_div_typo   = NULL;
static ManaTextNewFn     g_orig_mana_text  = NULL;
static Typo2InnerFn      g_orig_typo4      = NULL;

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
            if (ret_rva == (uintptr_t)g_scan.header_name_ret && cfg.usernames) {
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

    if (InterlockedCompareExchange(&g_live, 0, 0) != 0 && res) {
        bool is_member = (ret_rva == (uintptr_t)g_scan.member_name_ret) ||
                         (g_scan.member_name_ret_grad != 0 && ret_rva == (uintptr_t)g_scan.member_name_ret_grad);
        bool is_act_grad = (!is_member && g_scan.activity_name_ret_grad != 0 &&
                            ret_rva == (uintptr_t)g_scan.activity_name_ret_grad);
        if (is_member || is_act_grad) {
            ScopedFontCfg cfg = snapshot_cfg();
            if (cfg.enabled && cfg.font_len > 0 &&
                ((is_member && cfg.member_names) || (is_act_grad && cfg.activity_names))) {
                res = g_node_font_family_2(res, cfg.font_ptr, cfg.font_len);
                if (res && cfg.bold_usernames) {
                    res = g_node_font_weight_2(res, 700.0f);
                }
                if (is_member) InterlockedIncrement(&g_cnt_member_name);
                else InterlockedIncrement(&g_cnt_activity_name);
            }
        }
    }
    return res;
}

static void* typo2_wrap_detour(void* node, uint32_t style) {
    uintptr_t ret_rva = (uintptr_t)__builtin_return_address(0) - g_image_base;
    void* res = g_orig_typo2_wrap(node, style);

    if (InterlockedCompareExchange(&g_live, 0, 0) != 0 && res &&
        ret_rva == (uintptr_t)g_scan.activity_name_ret) {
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

    if (InterlockedCompareExchange(&g_live, 0, 0) != 0 && res &&
        ret_rva == (uintptr_t)g_scan.reply_bar_name_ret) {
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

    if (InterlockedCompareExchange(&g_live, 0, 0) != 0 && g_gpui_ok && sret &&
        ret_rva == (uintptr_t)g_scan.vu_name_typo_ret) {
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

static void* typo4_inner_detour(void* node, uint32_t style, uint8_t compact) {
    uintptr_t ret_rva = (uintptr_t)__builtin_return_address(0) - g_image_base;
    void* res = g_orig_typo4(node, style, compact);

    if (InterlockedCompareExchange(&g_live, 0, 0) != 0 && res &&
        (ret_rva == (uintptr_t)g_scan.vu_leyline_ret_1 ||
         (g_scan.vu_leyline_ret_2 != 0 && ret_rva == (uintptr_t)g_scan.vu_leyline_ret_2))) {
        ScopedFontCfg cfg = snapshot_cfg();
        if (cfg.enabled && cfg.voice_names && cfg.font_len > 0) {
            res = g_node_font_family_4(res, cfg.font_ptr, cfg.font_len);
            if (res && cfg.bold_usernames) {
                res = g_node_font_weight_4(res, 700.0f);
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
        (ret_rva == (uintptr_t)g_scan.friend_text_ret_1 ||
         (g_scan.friend_text_ret_2 != 0 && ret_rva == (uintptr_t)g_scan.friend_text_ret_2))) {
        ScopedFontCfg cfg = snapshot_cfg();
        if (cfg.enabled && cfg.friend_names && cfg.font_len > 0) {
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

    HMODULE h_exe = GetModuleHandleW(NULL);
    SbModule mod;
    if (!h_exe || !sb_mod_from_hmodule(h_exe, &mod)) {
        sb_log(0, "scoped-font v2.0.0: PE parse failed");
        return -2;
    }
    g_image_base = (uintptr_t)mod.base;

    /* Default font: JetBrains Mono */
    AcquireSRWLockExclusive(&g_cfg_lock);
    size_t flen = 0;
    g_cfg.font_ptr = intern_font_locked("JetBrains Mono", 14, &flen);
    g_cfg.font_len = flen;
    ReleaseSRWLockExclusive(&g_cfg_lock);

    char cbuf[2048];
    size_t clen = 0;
    bool ok = false;
    char tag[24];
    if (sb_cache_get(&g_api, SF_CACHE_KEY, cbuf, sizeof(cbuf), &clen) &&
        sf_scan_from_json(cbuf, clen, &mod, &g_scan)) {
        ok = true;
        snprintf(tag, sizeof(tag), "hit");
    } else {
        SbLocators loc;
        if (!sb_loc_load_api(&g_api, &loc)) {
            sb_log(0, "scoped-font v2.0.0: locators.json load failed");
            return -2;
        }
        DWORD t0 = GetTickCount();
        ok = sf_scan_resolve(&mod, &loc, &g_scan);
        DWORD dt = GetTickCount() - t0;
        sb_loc_free(&loc);
        if (ok) {
            snprintf(tag, sizeof(tag), "%lums", (unsigned long)dt);
            if (sf_scan_to_json(&g_scan, cbuf, sizeof(cbuf)) > 0) {
                sb_cache_put(&g_api, SF_CACHE_KEY, cbuf);
            }
        } else {
            snprintf(tag, sizeof(tag), "fail");
        }
    }
    AcquireSRWLockExclusive(&g_cfg_lock);
    snprintf(g_cache_tag, sizeof(g_cache_tag), "%s", tag);
    ReleaseSRWLockExclusive(&g_cfg_lock);

    if (!ok) {
        sb_log(0, "scoped-font v2.0.0: dynamic scan failed");
        return -3;
    }

    uintptr_t base = g_image_base;
    g_gpui.caller_loc       = (const void*)(base + (uintptr_t)g_scan.gpui_caller_loc);
    g_gpui.div_new          = (DivNewFn)(base + (uintptr_t)g_scan.gpui_div_new);
    g_gpui.div_flex_col     = (DivMutFn)(base + (uintptr_t)g_scan.gpui_div_flex_col);
    g_gpui.div_style_mut    = (DivStyleMutFn)(base + (uintptr_t)g_scan.gpui_div_style_mut);
    g_gpui.div_into_any     = (DivIntoAnyFn)(base + (uintptr_t)g_scan.gpui_div_into_any);
    g_gpui.div_push_any     = (DivPushAnyFn)(base + (uintptr_t)g_scan.gpui_div_push_any);
    g_gpui.div_size         = (size_t)g_scan.div_size;
    g_gpui.off_div_children = (size_t)g_scan.off_div_children;
    g_gpui.style_bytes      = (size_t)g_scan.style_bytes;
    g_gpui.off_font_family  = (size_t)g_scan.off_font_family;
    g_gpui.off_font_size    = (size_t)g_scan.off_font_size;
    g_gpui.off_font_weight  = (size_t)g_scan.off_font_weight;
    g_gpui.off_flex_grow    = (size_t)g_scan.off_flex_grow;
    g_gpui.off_size0        = (size_t)g_scan.off_size0;
    g_gpui.off_min_size0    = (size_t)g_scan.off_min_size0;
    g_gpui_ok = true;

    g_node_font_family_1 = (NodeFontFamilyFn)(base + (uintptr_t)g_scan.node_font_family_1);
    g_node_font_size_1   = (NodeFloatFn)(base + (uintptr_t)g_scan.node_font_size_1);
    g_node_font_weight_1 = (NodeFloatFn)(base + (uintptr_t)g_scan.node_font_weight_1);
    g_node_font_family_2 = (NodeFontFamilyFn)(base + (uintptr_t)g_scan.node_font_family_2);
    g_node_font_weight_2 = (NodeFloatFn)(base + (uintptr_t)g_scan.node_font_weight_2);
    g_node_font_family_3 = (NodeFontFamilyFn)(base + (uintptr_t)g_scan.node_font_family_3);
    g_node_font_weight_3 = (NodeFloatFn)(base + (uintptr_t)g_scan.node_font_weight_3);
    g_div_font_family    = (DivFontFamilyFn)(base + (uintptr_t)g_scan.div_font_family);
    if (g_scan.typo4_inner != 0) {
        g_node_font_family_4 = (NodeFontFamilyFn)(base + (uintptr_t)g_scan.node_font_family_4);
        g_node_font_weight_4 = (NodeFloatFn)(base + (uintptr_t)g_scan.node_font_weight_4);
    }

    int h_ok = 0;
    int h_total = (g_scan.typo4_inner != 0) ? 9 : 8;
    void* orig = NULL;

    if (g_api.hook(g_api.context, (void*)(base + (uintptr_t)g_scan.msg_body_wrapper), (void*)msg_body_wrapper_detour, &orig) == 0 && orig) {
        g_orig_msg_body = (MsgBodyWrapperFn)orig;
        h_ok++;
    } else {
        sb_log(0, "scoped-font v2.0.0: failed to hook msg_body_wrapper");
    }

    orig = NULL;
    if (g_api.hook(g_api.context, (void*)(base + (uintptr_t)g_scan.typo1_wrap), (void*)typo1_wrap_detour, &orig) == 0 && orig) {
        g_orig_typo1 = (Typo1WrapFn)orig;
        h_ok++;
    } else {
        sb_log(0, "scoped-font v2.0.0: failed to hook typo1_wrap");
    }

    orig = NULL;
    if (g_api.hook(g_api.context, (void*)(base + (uintptr_t)g_scan.typo2_inner), (void*)typo2_inner_detour, &orig) == 0 && orig) {
        g_orig_typo2 = (Typo2InnerFn)orig;
        h_ok++;
    } else {
        sb_log(0, "scoped-font v2.0.0: failed to hook typo2_inner");
    }

    orig = NULL;
    if (g_api.hook(g_api.context, (void*)(base + (uintptr_t)g_scan.typo2_wrap), (void*)typo2_wrap_detour, &orig) == 0 && orig) {
        g_orig_typo2_wrap = (Typo1WrapFn)orig;
        h_ok++;
    } else {
        sb_log(1, "scoped-font v2.0.0: failed to hook typo2_wrap");
    }

    orig = NULL;
    if (g_api.hook(g_api.context, (void*)(base + (uintptr_t)g_scan.typo3_wrap), (void*)typo3_wrap_detour, &orig) == 0 && orig) {
        g_orig_typo3_wrap = (Typo1WrapFn)orig;
        h_ok++;
    } else {
        sb_log(1, "scoped-font v2.0.0: failed to hook typo3_wrap");
    }

    orig = NULL;
    if (g_api.hook(g_api.context, (void*)(base + (uintptr_t)g_scan.composer_wrapper), (void*)composer_wrapper_detour, &orig) == 0 && orig) {
        g_orig_composer = (ComposerWrapperFn)orig;
        h_ok++;
    } else {
        sb_log(1, "scoped-font v2.0.0: failed to hook composer_wrapper");
    }

    orig = NULL;
    if (g_api.hook(g_api.context, (void*)(base + (uintptr_t)g_scan.div_typography), (void*)div_typography_detour, &orig) == 0 && orig) {
        g_orig_div_typo = (DivTypographyFn)orig;
        h_ok++;
    } else {
        sb_log(1, "scoped-font v2.0.0: failed to hook div_typography");
    }

    orig = NULL;
    if (g_api.hook(g_api.context, (void*)(base + (uintptr_t)g_scan.mana_text_new), (void*)mana_text_new_detour, &orig) == 0 && orig) {
        g_orig_mana_text = (ManaTextNewFn)orig;
        h_ok++;
    } else {
        sb_log(1, "scoped-font v2.0.0: failed to hook mana_text_new");
    }

    if (g_scan.typo4_inner != 0) {
        orig = NULL;
        if (g_api.hook(g_api.context, (void*)(base + (uintptr_t)g_scan.typo4_inner), (void*)typo4_inner_detour, &orig) == 0 && orig) {
            g_orig_typo4 = (Typo2InnerFn)orig;
            h_ok++;
        } else {
            sb_log(1, "scoped-font v2.0.0: failed to hook typo4_inner (leyline voice)");
        }
    }

    if (h_ok == 0) return -3;

    InterlockedExchange(&g_live, 1);
    char msg[160];
    snprintf(msg, sizeof(msg), "scoped-font v2.0.0: ready (c=%s hooks=%d/%d)", tag, h_ok, h_total);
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
    char tag[24];
    AcquireSRWLockShared(&g_cfg_lock);
    snprintf(tag, sizeof(tag), "%s", g_cache_tag);
    ReleaseSRWLockShared(&g_cfg_lock);
    char out[288];
    snprintf(out, sizeof(out),
             "v2.0.0 c=%s hooks=%d%d%d%d%d%d%d%d%d gpui=%d en=%d font='%s' msg=%ld(+%ld) hdr=%ld rep=%ld mem=%ld act=%ld vc=%ld fr=%ld cmp=%ld msz=%.0f",
             tag,
             g_orig_msg_body != NULL,
             g_orig_typo1 != NULL,
             g_orig_typo2 != NULL,
             g_orig_typo2_wrap != NULL,
             g_orig_typo3_wrap != NULL,
             g_orig_composer != NULL,
             g_orig_div_typo != NULL,
             g_orig_mana_text != NULL,
             g_orig_typo4 != NULL,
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
