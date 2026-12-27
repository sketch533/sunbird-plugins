#ifndef DFD_SCAN_H
#define DFD_SCAN_H

#include "sb_scan.h"

#define DFD_SCAN_VER  2u
#define DFD_CACHE_KEY "dfd_scan_v2"

typedef struct DfdScan {
    uint32_t ver;
    uint32_t tds;
    uint32_t img_size;
    uint32_t open_url_inner;
    uint32_t gpui_open_url;
} DfdScan;

static inline bool dfd_scan_valid(const SbModule* mod, const DfdScan* s) {
    if (!mod || !s) return false;
    if (s->ver != DFD_SCAN_VER) return false;
    if (s->tds != mod->timestamp || s->img_size != mod->size_of_image) return false;
    if (!sb_in_text(mod, s->open_url_inner) && !sb_in_text(mod, s->gpui_open_url)) return false;
    if (s->open_url_inner != 0 && !sb_in_text(mod, s->open_url_inner)) return false;
    if (s->gpui_open_url != 0 && !sb_in_text(mod, s->gpui_open_url)) return false;
    return true;
}

static inline bool dfd_scan_exe(const SbModule* mod, DfdScan* out) {
    memset(out, 0, sizeof(*out));
    if (!mod || !sb_sec_has(&mod->text) || !sb_sec_has(&mod->rdata) || mod->pdata_count == 0) {
        return false;
    }

    static const uint8_t anchor1[15] = {
        0x0D, 'O','p','e','n','i','n','g',' ','u','r','l',':',' ', 0xC0
    };
    static const uint8_t anchor2[41] = {
        0x27, 't','h','e',' ','s','h','e','l','l',' ','f','o','u','n','d',' ','n','o',' ',
        'h','a','n','d','l','e','r',' ','t','o',' ','o','p','e','n',' ','i','t',':',' ', 0xC0
    };
    uint32_t str1[8] = {0}, str2[8] = {0};
    size_t n1 = sb_find_bytes_in_sec(mod, &mod->rdata, anchor1, sizeof(anchor1), str1, 8);
    size_t n2 = sb_find_bytes_in_sec(mod, &mod->rdata, anchor2, sizeof(anchor2), str2, 8);
    if (n1 == 0 && n2 == 0) return false;

    uint32_t tgts[16];
    size_t nt = 0;
    for (size_t i = 0; i < n1 && nt < 16; i++) tgts[nt++] = str1[i];
    for (size_t i = 0; i < n2 && nt < 16; i++) tgts[nt++] = str2[i];

    SbXref xrefs[32];
    size_t nx = sb_find_lea_xrefs(mod, tgts, nt, xrefs, 32);
    if (nx == 0) return false;

    static const uint8_t pat_call_ind[2] = { 0xFF, 0x15 };
    static const uint8_t pat_url_ptr[4]  = { 0x48, 0x8B, 0x4E, 0x08 };
    static const uint8_t pat_url_len[4]  = { 0x48, 0x8B, 0x56, 0x10 };

    uint32_t found_inner = 0, found_gpui = 0;
    for (size_t i = 0; i < nx; i++) {
        uint32_t fb = xrefs[i].fn_beg;
        uint32_t fe = xrefs[i].fn_end;
        if (fb == 0 || fe <= fb) continue;
        uint32_t sz = fe - fb;
        uint32_t hit = 0;
        if (!sb_find_pattern(mod, fb, fe, pat_call_ind, NULL, sizeof(pat_call_ind), &hit)) continue;

        bool is_a1 = false;
        for (size_t k = 0; k < n1; k++) if (str1[k] == xrefs[i].target_rva) { is_a1 = true; break; }
        if (is_a1) {
            if (sz < 0x120u || sz > 0x600u) continue;
            if (!sb_find_pattern(mod, fb, fe, pat_url_ptr, NULL, sizeof(pat_url_ptr), &hit) &&
                !sb_find_pattern(mod, fb, fe, pat_url_len, NULL, sizeof(pat_url_len), &hit)) continue;
            if (found_inner != 0 && found_inner != fb) return false;
            found_inner = fb;
        } else {
            if (sz < 0x120u || sz > 0x500u) continue;
            if (found_gpui != 0 && found_gpui != fb) return false;
            found_gpui = fb;
        }
    }
    if (found_inner == 0 && found_gpui == 0) return false;

    out->ver = DFD_SCAN_VER;
    out->tds = mod->timestamp;
    out->img_size = mod->size_of_image;
    out->open_url_inner = found_inner;
    out->gpui_open_url = found_gpui;
    return dfd_scan_valid(mod, out);
}

static inline int dfd_scan_to_json(const DfdScan* s, char* buf, size_t cap) {
    if (!s || !buf || cap < 96u) return 0;
    int n = snprintf(buf, cap,
        "{\"ver\":%u,\"tds\":%u,\"img_size\":%u,\"open_url_inner\":%u,\"gpui_open_url\":%u}",
        s->ver, s->tds, s->img_size, s->open_url_inner, s->gpui_open_url);
    return (n > 0 && (size_t)n < cap) ? n : 0;
}

static inline bool dfd_scan_from_json(const char* s, size_t len, const SbModule* mod, DfdScan* out) {
    memset(out, 0, sizeof(*out));
    if (!s || len == 0 || !mod) return false;
    uint64_t v = 0;
    if (!sb_json_get_u64(s, 0, len, "ver", &v)) return false; out->ver = (uint32_t)v;
    if (!sb_json_get_u64(s, 0, len, "tds", &v)) return false; out->tds = (uint32_t)v;
    if (!sb_json_get_u64(s, 0, len, "img_size", &v)) return false; out->img_size = (uint32_t)v;
    if (!sb_json_get_u64(s, 0, len, "open_url_inner", &v)) return false; out->open_url_inner = (uint32_t)v;
    if (!sb_json_get_u64(s, 0, len, "gpui_open_url", &v)) return false; out->gpui_open_url = (uint32_t)v;
    return dfd_scan_valid(mod, out);
}

#endif /* DFD_SCAN_H */
