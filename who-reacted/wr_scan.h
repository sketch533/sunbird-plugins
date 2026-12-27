#ifndef WR_SCAN_H
#define WR_SCAN_H

#include "sb_scan.h"

#define WR_SCAN_VER  1u
#define WR_CACHE_KEY "wr_scan_v1"

typedef struct WrScan {
    uint32_t ver;
    uint32_t tds;
    uint32_t img_size;
    uint32_t normal_pill;
    uint32_t burst_pill;
    uint32_t normal_count;
    uint32_t pill_eid_off;
    uint32_t pill_str_off;
    uint32_t count_hash_off;
} WrScan;

static inline bool wr_scan_valid(const SbModule* mod, const WrScan* s) {
    if (!mod || !s) return false;
    if (s->ver != WR_SCAN_VER) return false;
    if (s->tds != mod->timestamp || s->img_size != mod->size_of_image) return false;
    if (!sb_in_text(mod, s->normal_pill)) return false;
    if (!sb_in_text(mod, s->burst_pill)) return false;
    if (!sb_in_text(mod, s->normal_count)) return false;
    if (s->normal_pill == s->burst_pill) return false;
    if (s->pill_eid_off < 0x100u || s->pill_eid_off > 0x400u) return false;
    if (s->pill_str_off < 0x100u || s->pill_str_off > 0x400u) return false;
    if (s->count_hash_off < 0x08u || s->count_hash_off > 0x100u) return false;
    return true;
}

static inline bool wr_is_rust_vtable(const SbModule* mod, uint32_t vt_rva,
                                     uint64_t min_sz, uint64_t max_sz,
                                     uint32_t* out_slot4) {
    if (!sb_in_rdata(mod, vt_rva)) return false;
    uint32_t drop_rva = 0, s4 = 0, s5 = 0;
    uint64_t vt_sz = 0, vt_al = 0;
    if (!sb_read_vtable_rva(mod, vt_rva, 0, &drop_rva) || !sb_in_text(mod, drop_rva)) return false;
    if (!sb_read_u64(mod, vt_rva + 8u, &vt_sz) || vt_sz < min_sz || vt_sz > max_sz) return false;
    if (!sb_read_u64(mod, vt_rva + 16u, &vt_al) || vt_al != 8u) return false;
    if (!sb_read_vtable_rva(mod, vt_rva, 4, &s4) || !sb_in_text(mod, s4)) return false;
    if (!sb_read_vtable_rva(mod, vt_rva, 5, &s5) || s4 != s5) return false;
    if (out_slot4) *out_slot4 = sb_follow_jmp(mod, s4);
    return true;
}

static inline bool wr_classify_pill(const SbModule* mod, uint32_t fb, uint32_t fe,
                                    bool* out_has_confetti, bool* out_has_count, bool* out_has_shake) {
    *out_has_confetti = false;
    *out_has_count = false;
    *out_has_shake = false;
    if (fe <= fb + 7u) return false;
    uint32_t span = fe - fb;
    const uint8_t* base = sb_rva_ptr(mod, fb, span);
    if (!base) return false;
    for (uint32_t i = 1; i + 6u <= span; i++) {
        if (base[i] != 0x8D) continue;
        uint8_t rex = base[i - 1u];
        if ((rex == 0x48 || rex == 0x4C) && (base[i + 1u] & 0xC7) == 0x05) {
            int32_t disp = 0;
            memcpy(&disp, base + i + 2u, 4);
            uint32_t site = fb + i - 1u;
            int64_t tgt64 = (int64_t)site + 7LL + (int64_t)disp;
            if (tgt64 <= 0 || tgt64 >= (int64_t)mod->size_of_image) continue;
            uint32_t tgt = (uint32_t)tgt64;
            if (!sb_in_rdata(mod, tgt)) continue;
            const uint8_t* p = sb_rva_ptr(mod, tgt, 8);
            if (!p) continue;
            if (memcmp(p, "confetti", 8) == 0) *out_has_confetti = true;
            else if (memcmp(p, "count", 5) == 0) *out_has_count = true;
            else if (memcmp(p, "shake", 5) == 0) *out_has_shake = true;
        }
    }
    return true;
}

static inline bool wr_scan_exe(const SbModule* mod, WrScan* out) {
    memset(out, 0, sizeof(*out));
    if (!mod || !sb_sec_has(&mod->text) || !sb_sec_has(&mod->rdata) || mod->pdata_count == 0) {
        return false;
    }

    /* 1. Locate reaction builder function via "reaction-{}-{}" */
    uint32_t rx_rvas[4] = {0};
    size_t n_rx = sb_find_str_rdata(mod, "reaction-{}-{}", rx_rvas, 4);
    if (n_rx == 0) return false;

    SbXref xrefs[8];
    size_t nx = sb_find_lea_xrefs(mod, rx_rvas, n_rx, xrefs, 8);
    if (nx == 0) return false;

    uint32_t b_beg = 0, b_end = 0;
    for (size_t i = 0; i < nx; i++) {
        if (xrefs[i].fn_beg == 0 || xrefs[i].fn_end <= xrefs[i].fn_beg) continue;
        if (b_beg != 0 && b_beg != xrefs[i].fn_beg) return false;
        b_beg = xrefs[i].fn_beg;
        b_end = xrefs[i].fn_end;
    }
    if (b_beg == 0 || b_end <= b_beg + 7u) return false;

    /* 2. Scan builder for Rust vtables with size in [0x200, 0x600] -> normal_pill & burst_pill */
    uint32_t seen_fns[32];
    size_t n_seen = 0;
    uint32_t normal_pill = 0, np_beg = 0, np_end = 0;
    uint32_t burst_pill = 0;

    uint32_t b_span = b_end - b_beg;
    const uint8_t* b_base = sb_rva_ptr(mod, b_beg, b_span);
    if (!b_base) return false;

    for (uint32_t i = 1; i + 6u <= b_span; i++) {
        if (b_base[i] != 0x8D) continue;
        uint8_t rex = b_base[i - 1u];
        if ((rex == 0x48 || rex == 0x4C) && (b_base[i + 1u] & 0xC7) == 0x05) {
            int32_t disp = 0;
            memcpy(&disp, b_base + i + 2u, 4);
            uint32_t site = b_beg + i - 1u;
            int64_t tgt64 = (int64_t)site + 7LL + (int64_t)disp;
            if (tgt64 <= 0 || tgt64 >= (int64_t)mod->size_of_image) continue;
            uint32_t fn = 0;
            if (!wr_is_rust_vtable(mod, (uint32_t)tgt64, 0x200u, 0x600u, &fn)) continue;
            bool dup = false;
            for (size_t k = 0; k < n_seen; k++) if (seen_fns[k] == fn) { dup = true; break; }
            if (dup || n_seen >= 32) continue;
            seen_fns[n_seen++] = fn;

            uint32_t fb = 0, fe = 0;
            if (!sb_find_func(mod, fn, &fb, &fe) || (fe - fb) < 0x600u) continue;
            bool has_confetti = false, has_count = false, has_shake = false;
            wr_classify_pill(mod, fb, fe, &has_confetti, &has_count, &has_shake);
            if (!has_confetti || !has_count) continue;
            if (has_shake) {
                if (burst_pill != 0 && burst_pill != fn) return false;
                burst_pill = fn;
            } else {
                if (normal_pill != 0 && normal_pill != fn) return false;
                normal_pill = fn;
                np_beg = fb;
                np_end = fe;
            }
        }
    }
    if (!normal_pill || !burst_pill || !np_beg) return false;

    /* 3. Inside normal_pill, locate "count" LEA + mov r8d, 5 + call -> count_wrap */
    uint32_t np_span = np_end - np_beg;
    const uint8_t* np_base = sb_rva_ptr(mod, np_beg, np_span);
    if (!np_base) return false;

    static const uint8_t pat_len5[6] = { 0x41, 0xB8, 0x05, 0x00, 0x00, 0x00 };
    uint32_t count_lea = 0, count_call_site = 0, count_wrap_rva = 0;

    for (uint32_t i = 1; i + 6u <= np_span; i++) {
        if (np_base[i] != 0x8D) continue;
        uint8_t rex = np_base[i - 1u];
        if ((rex == 0x48 || rex == 0x4C) && (np_base[i + 1u] & 0xC7) == 0x05) {
            int32_t disp = 0;
            memcpy(&disp, np_base + i + 2u, 4);
            uint32_t site = np_beg + i - 1u;
            int64_t tgt64 = (int64_t)site + 7LL + (int64_t)disp;
            if (tgt64 <= 0 || tgt64 >= (int64_t)mod->size_of_image) continue;
            uint32_t tgt = (uint32_t)tgt64;
            if (!sb_in_rdata(mod, tgt)) continue;
            const uint8_t* p = sb_rva_ptr(mod, tgt, 5);
            if (!p || memcmp(p, "count", 5) != 0) continue;

            uint32_t hit5 = 0;
            if (!sb_find_pattern(mod, site, site + 36u, pat_len5, NULL, sizeof(pat_len5), &hit5)) continue;
            SbCall c[2];
            if (sb_list_calls(mod, hit5, site + 36u, c, 2, false) < 1) continue;
            uint32_t cw = sb_follow_jmp(mod, c[0].target_rva);
            if (!sb_in_text(mod, cw)) continue;
            count_lea = site;
            count_call_site = c[0].site_rva;
            count_wrap_rva = cw;
            break;
        }
    }
    if (!count_lea || !count_wrap_rva) return false;

    /* 3a. Inside count_wrap, locate Rust vtable -> normal_count */
    uint32_t cw_beg = 0, cw_end = 0;
    if (!sb_find_func(mod, count_wrap_rva, &cw_beg, &cw_end) || cw_end <= cw_beg + 7u) return false;
    uint32_t cw_span = cw_end - cw_beg;
    const uint8_t* cw_base = sb_rva_ptr(mod, cw_beg, cw_span);
    if (!cw_base) return false;

    uint32_t normal_count = 0;
    for (uint32_t i = 1; i + 6u <= cw_span; i++) {
        if (cw_base[i] != 0x8D) continue;
        uint8_t rex = cw_base[i - 1u];
        if ((rex == 0x48 || rex == 0x4C) && (cw_base[i + 1u] & 0xC7) == 0x05) {
            int32_t disp = 0;
            memcpy(&disp, cw_base + i + 2u, 4);
            uint32_t site = cw_beg + i - 1u;
            int64_t tgt64 = (int64_t)site + 7LL + (int64_t)disp;
            if (tgt64 <= 0 || tgt64 >= (int64_t)mod->size_of_image) continue;
            uint32_t fn = 0;
            if (wr_is_rust_vtable(mod, (uint32_t)tgt64, 0x30u, 0x200u, &fn)) {
                normal_count = fn;
                break;
            }
        }
    }
    if (!normal_count) return false;

    /* 3b. Extract pill_eid_off before count_lea: last `lea rdx, [r13 + disp32]` followed by call */
    uint32_t pill_eid_off = 0;
    uint32_t scan_lo = (count_lea > np_beg + 0x160u) ? (count_lea - 0x160u) : np_beg;
    const uint8_t* eid_base = sb_rva_ptr(mod, scan_lo, count_lea - scan_lo);
    if (eid_base) {
        uint32_t es = count_lea - scan_lo;
        for (uint32_t i = 0; i + 7u <= es; i++) {
            if (eid_base[i] == 0x49 && eid_base[i + 1u] == 0x8D && eid_base[i + 2u] == 0x95) {
                uint32_t disp = 0;
                memcpy(&disp, eid_base + i + 3u, 4);
                if (disp >= 0x180u && disp <= 0x380u) {
                    uint32_t site = scan_lo + i;
                    SbCall c[1];
                    if (sb_list_calls(mod, site + 7u, site + 39u, c, 1, false) >= 1) {
                        pill_eid_off = disp;
                    }
                }
            }
        }
    }
    if (!pill_eid_off) return false;

    /* 3c. Extract pill_str_off after count_call_site: `cmp byte [r13 + disp32], 0x19` */
    uint32_t pill_str_off = 0;
    uint32_t s_end = (count_call_site + 0x60u <= np_end) ? (count_call_site + 0x60u) : np_end;
    if (s_end > count_call_site + 8u) {
        const uint8_t* sb_p = sb_rva_ptr(mod, count_call_site, s_end - count_call_site);
        if (sb_p) {
            uint32_t ss = s_end - count_call_site;
            for (uint32_t i = 0; i + 8u <= ss; i++) {
                if (sb_p[i] == 0x41 && sb_p[i + 1u] == 0x80 && sb_p[i + 2u] == 0xBD && sb_p[i + 7u] == 0x19) {
                    uint32_t disp = 0;
                    memcpy(&disp, sb_p + i + 3u, 4);
                    if (disp >= 0x180u && disp <= 0x380u) {
                        pill_str_off = disp;
                        break;
                    }
                }
            }
        }
    }
    if (!pill_str_off) return false;

    /* 4. Inside normal_count, extract count_hash_off: `lea rdx, [r14 + imm8]` + 8 */
    uint32_t nc_beg = 0, nc_end = 0;
    if (!sb_find_func(mod, normal_count, &nc_beg, &nc_end)) {
        nc_beg = normal_count;
        nc_end = normal_count + 0x60u;
    }
    uint32_t nc_lim = (nc_end < nc_beg + 0x60u) ? nc_end : (nc_beg + 0x60u);
    uint32_t count_hash_off = 0;
    if (nc_lim > nc_beg + 4u) {
        const uint8_t* nc_p = sb_rva_ptr(mod, nc_beg, nc_lim - nc_beg);
        if (nc_p) {
            uint32_t ns = nc_lim - nc_beg;
            for (uint32_t i = 0; i + 4u <= ns; i++) {
                if (nc_p[i] == 0x49 && nc_p[i + 1u] == 0x8D && nc_p[i + 2u] == 0x56) {
                    uint8_t imm8 = nc_p[i + 3u];
                    if (imm8 >= 0x08u && imm8 <= 0x78u) {
                        count_hash_off = (uint32_t)imm8 + 8u;
                        break;
                    }
                }
            }
            if (!count_hash_off) {
                for (uint32_t i = 0; i + 7u <= ns; i++) {
                    if (nc_p[i] == 0x49 && nc_p[i + 1u] == 0x8D && nc_p[i + 2u] == 0x96) {
                        uint32_t disp = 0;
                        memcpy(&disp, nc_p + i + 3u, 4);
                        if (disp >= 0x08u && disp <= 0xF8u) {
                            count_hash_off = disp + 8u;
                            break;
                        }
                    }
                }
            }
        }
    }
    if (!count_hash_off) return false;

    out->ver = WR_SCAN_VER;
    out->tds = mod->timestamp;
    out->img_size = mod->size_of_image;
    out->normal_pill = normal_pill;
    out->burst_pill = burst_pill;
    out->normal_count = normal_count;
    out->pill_eid_off = pill_eid_off;
    out->pill_str_off = pill_str_off;
    out->count_hash_off = count_hash_off;
    return wr_scan_valid(mod, out);
}

static inline int wr_scan_to_json(const WrScan* s, char* buf, size_t cap) {
    if (!s || !buf || cap < 160u) return 0;
    int n = snprintf(buf, cap,
        "{\"ver\":%u,\"tds\":%u,\"img_size\":%u,\"normal_pill\":%u,\"burst_pill\":%u,"
        "\"normal_count\":%u,\"pill_eid_off\":%u,\"pill_str_off\":%u,\"count_hash_off\":%u}",
        s->ver, s->tds, s->img_size, s->normal_pill, s->burst_pill,
        s->normal_count, s->pill_eid_off, s->pill_str_off, s->count_hash_off);
    return (n > 0 && (size_t)n < cap) ? n : 0;
}

static inline bool wr_scan_from_json(const char* s, size_t len, const SbModule* mod, WrScan* out) {
    memset(out, 0, sizeof(*out));
    if (!s || len == 0 || !mod) return false;
    uint64_t v = 0;
    if (!sb_json_get_u64(s, 0, len, "ver", &v)) return false; out->ver = (uint32_t)v;
    if (!sb_json_get_u64(s, 0, len, "tds", &v)) return false; out->tds = (uint32_t)v;
    if (!sb_json_get_u64(s, 0, len, "img_size", &v)) return false; out->img_size = (uint32_t)v;
    if (!sb_json_get_u64(s, 0, len, "normal_pill", &v)) return false; out->normal_pill = (uint32_t)v;
    if (!sb_json_get_u64(s, 0, len, "burst_pill", &v)) return false; out->burst_pill = (uint32_t)v;
    if (!sb_json_get_u64(s, 0, len, "normal_count", &v)) return false; out->normal_count = (uint32_t)v;
    if (!sb_json_get_u64(s, 0, len, "pill_eid_off", &v)) return false; out->pill_eid_off = (uint32_t)v;
    if (!sb_json_get_u64(s, 0, len, "pill_str_off", &v)) return false; out->pill_str_off = (uint32_t)v;
    if (!sb_json_get_u64(s, 0, len, "count_hash_off", &v)) return false; out->count_hash_off = (uint32_t)v;
    return wr_scan_valid(mod, out);
}

#endif /* WR_SCAN_H */
