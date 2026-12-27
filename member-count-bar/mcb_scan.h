#ifndef MCB_SCAN_H
#define MCB_SCAN_H

#include "sb_scan.h"

#define MCB_SCAN_VER  1u
#define MCB_CACHE_KEY "mcb_scan_v1"

typedef struct McbScan {
    uint32_t ver;
    uint32_t tds;
    uint32_t img_size;
    uint32_t member_list_render;
} McbScan;

static inline bool mcb_scan_valid(const SbModule* mod, const McbScan* s) {
    if (!mod || !s) return false;
    if (s->ver != MCB_SCAN_VER) return false;
    if (s->tds != mod->timestamp || s->img_size != mod->size_of_image) return false;
    if (!sb_in_text(mod, s->member_list_render)) return false;
    return true;
}

static inline bool mcb_scan_exe(const SbModule* mod, McbScan* out) {
    memset(out, 0, sizeof(*out));
    if (!mod || !sb_sec_has(&mod->text) || !sb_sec_has(&mod->rdata) || mod->pdata_count == 0) {
        return false;
    }

    uint32_t sc_rvas[8] = {0};
    uint32_t hd_rvas[8] = {0};
    size_t n_sc = sb_find_str_rdata(mod, "member-list-scroller", sc_rvas, 8);
    if (n_sc == 0) return false;
    size_t n_hd = sb_find_str_rdata(mod, "member-list-heading", hd_rvas, 8);

    uint32_t tgts[16];
    size_t ntgts = 0;
    for (size_t i = 0; i < n_sc && ntgts < 16; i++) tgts[ntgts++] = sc_rvas[i];
    for (size_t i = 0; i < n_hd && ntgts < 16; i++) tgts[ntgts++] = hd_rvas[i];

    SbXref xrefs[32];
    size_t nx = sb_find_lea_xrefs(mod, tgts, ntgts, xrefs, 32);
    if (nx == 0) return false;

    uint32_t cand_beg[32];
    uint32_t cand_end[32];
    uint8_t cand_flags[32]; /* bit 0: scroller, bit 1: heading */
    size_t nc = 0;

    for (size_t i = 0; i < nx; i++) {
        uint32_t fb = xrefs[i].fn_beg;
        uint32_t fe = xrefs[i].fn_end;
        if (fb == 0 || fe <= fb || (fe - fb) < 0x800u) continue;

        uint8_t bit = 0;
        for (size_t k = 0; k < n_sc; k++) {
            if (sc_rvas[k] == xrefs[i].target_rva) { bit |= 1u; break; }
        }
        for (size_t k = 0; k < n_hd; k++) {
            if (hd_rvas[k] == xrefs[i].target_rva) { bit |= 2u; break; }
        }
        if (bit == 0) continue;

        size_t idx = nc;
        for (size_t k = 0; k < nc; k++) {
            if (cand_beg[k] == fb) { idx = k; break; }
        }
        if (idx == nc) {
            if (nc >= 32) continue;
            cand_beg[nc] = fb;
            cand_end[nc] = fe;
            cand_flags[nc] = bit;
            nc++;
        } else {
            cand_flags[idx] |= bit;
            if (fe > cand_end[idx]) cand_end[idx] = fe;
        }
    }

    uint8_t want = (n_hd > 0) ? 3u : 1u;
    uint32_t found = 0;
    for (size_t i = 0; i < nc; i++) {
        if ((cand_flags[i] & want) != want) continue;
        if (found != 0 && found != cand_beg[i]) return false;
        found = cand_beg[i];
    }
    if (found == 0) return false;

    out->ver = MCB_SCAN_VER;
    out->tds = mod->timestamp;
    out->img_size = mod->size_of_image;
    out->member_list_render = found;
    return mcb_scan_valid(mod, out);
}

static inline int mcb_scan_to_json(const McbScan* s, char* buf, size_t cap) {
    if (!s || !buf || cap < 64u) return 0;
    int n = snprintf(buf, cap,
        "{\"ver\":%u,\"tds\":%u,\"img_size\":%u,\"member_list_render\":%u}",
        s->ver, s->tds, s->img_size, s->member_list_render);
    return (n > 0 && (size_t)n < cap) ? n : 0;
}

static inline bool mcb_scan_from_json(const char* s, size_t len, const SbModule* mod, McbScan* out) {
    memset(out, 0, sizeof(*out));
    if (!s || len == 0 || !mod) return false;
    uint64_t v = 0;
    if (!sb_json_get_u64(s, 0, len, "ver", &v)) return false; out->ver = (uint32_t)v;
    if (!sb_json_get_u64(s, 0, len, "tds", &v)) return false; out->tds = (uint32_t)v;
    if (!sb_json_get_u64(s, 0, len, "img_size", &v)) return false; out->img_size = (uint32_t)v;
    if (!sb_json_get_u64(s, 0, len, "member_list_render", &v)) return false; out->member_list_render = (uint32_t)v;
    return mcb_scan_valid(mod, out);
}

#endif /* MCB_SCAN_H */
