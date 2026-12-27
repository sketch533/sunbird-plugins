#ifndef VB_SCAN_H
#define VB_SCAN_H

#include "sb_scan.h"

#define VB_SCAN_VER 1u

#define VB_EXE_CACHE_KEY   "vb_exe_v1"
#define VB_MEDIA_CACHE_KEY "vb_media_v1"

typedef struct VbExeScan {
    uint32_t ver;
    uint32_t tds;
    uint32_t img_size;
    uint32_t menu_func;
    uint32_t builder_beg;
    uint32_t builder_end;
    uint32_t slider_new;
    uint32_t get_vol;
    uint32_t get_stream_vol;
    uint32_t set_vol;
    uint32_t set_stream_vol;
    uint32_t perc_to_amp;
} VbExeScan;

typedef struct VbMediaScan {
    uint32_t ver;
    uint32_t tds;
    uint32_t img_size;
    uint32_t conn_user;
    uint32_t conn_vol;
    uint32_t conn_gain;
    uint32_t src_clamp;
    uint32_t mix_clamp1;
    uint32_t mix_clamp2;
    uint32_t conn_inner_off;
} VbMediaScan;

static inline bool vb_exe_valid(const SbModule* mod, const VbExeScan* s) {
    if (!mod || !s) return false;
    if (s->ver != VB_SCAN_VER) return false;
    if (s->tds != mod->timestamp || s->img_size != mod->size_of_image) return false;
    if (!sb_in_text(mod, s->menu_func)) return false;
    if (!sb_in_text(mod, s->builder_beg) || !sb_in_text(mod, s->builder_end - 1u)) return false;
    if (s->builder_end <= s->builder_beg) return false;
    if (!sb_in_text(mod, s->slider_new)) return false;
    if (!sb_in_text(mod, s->get_vol) || !sb_in_text(mod, s->get_stream_vol)) return false;
    if (!sb_in_text(mod, s->set_vol) || !sb_in_text(mod, s->set_stream_vol)) return false;
    if (!sb_in_text(mod, s->perc_to_amp)) return false;
    return true;
}

static inline bool vb_media_valid(const SbModule* mod, const VbMediaScan* s) {
    if (!mod || !s) return false;
    if (s->ver != VB_SCAN_VER) return false;
    if (s->tds != mod->timestamp || s->img_size != mod->size_of_image) return false;
    if (!sb_in_text(mod, s->conn_user) || !sb_in_text(mod, s->conn_vol) || !sb_in_text(mod, s->conn_gain)) return false;
    if (!sb_in_text(mod, s->src_clamp) || !sb_in_text(mod, s->mix_clamp1) || !sb_in_text(mod, s->mix_clamp2)) return false;
    if (s->conn_inner_off == 0 || s->conn_inner_off >= 0x1000u) return false;
    return true;
}

static inline bool vb_exe_find_slider(const SbModule* mod, uint32_t bbeg, uint32_t bend, uint32_t* out_slider) {
    static const uint8_t pat_cmpss[5] = { 0xF3, 0x0F, 0xC2, 0xC1, 0x03 };
    SbCall calls[64];
    size_t n = sb_list_calls(mod, bbeg, bend, calls, 64, true);
    uint32_t found = 0;
    for (size_t i = 0; i < n; i++) {
        uint32_t sb = 0, se = 0;
        if (!sb_find_func(mod, calls[i].target_rva, &sb, &se)) continue;
        if (sb != calls[i].target_rva) continue;
        uint32_t sz = se - sb;
        if (sz < 0x70u || sz > 0x180u) continue;
        uint32_t hit = 0;
        uint32_t scan_end = (sb + 0x30u < se) ? (sb + 0x30u) : se;
        if (sb_find_pattern(mod, sb, scan_end, pat_cmpss, NULL, sizeof(pat_cmpss), &hit)) {
            if (found != 0 && found != sb) return false;
            found = sb;
        }
    }
    if (found == 0) return false;
    *out_slider = found;
    return true;
}

static inline bool vb_exe_find_perc_to_amp(const SbModule* mod, uint32_t reg_beg, uint32_t reg_end, uint32_t* out_perc) {
    static const uint8_t sig_perc[12] = {
        0x48, 0x83, 0xEC, 0x28, 0x0F, 0x28, 0xC8, 0x0F, 0x57, 0xC0, 0x0F, 0x2E
    };
    if (reg_end <= reg_beg || (reg_end - reg_beg) < 7u) return false;
    uint32_t span = reg_end - reg_beg;
    const uint8_t* code = sb_rva_ptr(mod, reg_beg, span);
    if (!code) return false;

    uint32_t found = 0;
    for (uint32_t i = 0; i + 7u <= span; i++) {
        uint8_t rex = code[i];
        if ((rex != 0x48 && rex != 0x4C) || code[i + 1u] != 0x8D || (code[i + 2u] & 0xC7u) != 0x05u) continue;
        int32_t disp = 0;
        memcpy(&disp, code + i + 3u, 4);
        int64_t tgt64 = (int64_t)reg_beg + (int64_t)i + 7LL + (int64_t)disp;
        if (tgt64 <= 0 || tgt64 >= (int64_t)mod->size_of_image) continue;
        uint32_t vt_rva = (uint32_t)tgt64;
        if (!sb_in_rdata(mod, vt_rva) || (vt_rva & 7u) != 0) continue;

        uint32_t vt4 = 0;
        if (!sb_read_vtable_rva(mod, vt_rva, 4, &vt4) || !sb_in_text(mod, vt4)) continue;
        uint32_t fb = 0, fe = 0;
        if (!sb_find_func(mod, vt4, &fb, &fe) || fb != vt4) continue;

        SbCall calls[64];
        size_t nc = sb_list_calls(mod, fb, fe, calls, 64, true);
        for (size_t k = 0; k < nc; k++) {
            uint32_t cb = 0, ce = 0;
            if (!sb_find_func(mod, calls[k].target_rva, &cb, &ce) || cb != calls[k].target_rva) continue;
            uint32_t csz = ce - cb;
            if (csz < 0x50u || csz > 0xA0u) continue;
            const uint8_t* p = sb_rva_ptr(mod, cb, sizeof(sig_perc) + 1u);
            if (!p) continue;
            if (memcmp(p, sig_perc, sizeof(sig_perc)) == 0 && p[sizeof(sig_perc)] == 0xC1u) {
                if (found != 0 && found != cb) return false;
                found = cb;
            }
        }
    }
    if (found == 0) return false;
    *out_perc = found;
    return true;
}

static inline bool vb_scan_exe(const SbModule* mod, VbExeScan* out) {
    memset(out, 0, sizeof(*out));
    if (!mod || !sb_sec_has(&mod->text) || !sb_sec_has(&mod->rdata) || mod->pdata_count == 0) {
        return false;
    }

    /* 1. Locate menu_func via unique .rdata string anchor */
    uint32_t str_rvas[8];
    size_t ns = sb_find_str_rdata(mod, "User VolumeUSER_VOLUMEuser-volumeStream Volume", str_rvas, 8);
    if (ns == 0) return false;

    SbXref xrefs[32];
    size_t nx = sb_find_lea_xrefs(mod, str_rvas, ns, xrefs, 32);
    uint32_t menu_beg = 0, menu_end = 0;
    for (size_t i = 0; i < nx; i++) {
        if (xrefs[i].fn_beg == 0 || xrefs[i].fn_end <= xrefs[i].fn_beg) continue;
        if ((xrefs[i].fn_end - xrefs[i].fn_beg) >= 0x300u) {
            if (menu_beg != 0 && menu_beg != xrefs[i].fn_beg) return false;
            menu_beg = xrefs[i].fn_beg;
            menu_end = xrefs[i].fn_end;
        }
    }
    if (menu_beg == 0) return false;

    /* 2. Inside menu_func, find get_stream_vol + get_vol pair */
    static const uint8_t sig_get[16] = {
        0x55, 0x56, 0x57, 0x48, 0x83, 0xEC, 0x60, 0x48,
        0x8D, 0x6C, 0x24, 0x60, 0x0F, 0x29, 0x75, 0xF0
    };
    SbCall mcalls[96];
    size_t nm = sb_list_calls(mod, menu_beg, menu_end, mcalls, 96, false);
    size_t pair_idx = (size_t)-1;
    uint32_t get_stream_vol = 0, get_vol = 0;
    for (size_t i = 0; i + 1u < nm; i++) {
        if (mcalls[i + 1u].site_rva - mcalls[i].site_rva > 0x20u) continue;
        uint32_t t1 = mcalls[i].target_rva;
        uint32_t t2 = mcalls[i + 1u].target_rva;
        if (t1 == t2) continue;
        uint32_t b1 = 0, e1 = 0, b2 = 0, e2 = 0;
        if (!sb_find_func(mod, t1, &b1, &e1) || b1 != t1) continue;
        if (!sb_find_func(mod, t2, &b2, &e2) || b2 != t2) continue;
        uint32_t s1 = e1 - b1, s2 = e2 - b2;
        if (s1 < 0x80u || s1 > 0x300u || s2 < 0x80u || s2 > 0x300u) continue;
        const uint8_t* p1 = sb_rva_ptr(mod, t1, 16);
        const uint8_t* p2 = sb_rva_ptr(mod, t2, 16);
        if (!p1 || !p2) continue;
        if (memcmp(p1, sig_get, 16) == 0 && memcmp(p2, sig_get, 16) == 0) {
            if (pair_idx != (size_t)-1) return false;
            pair_idx = i;
            get_stream_vol = t1;
            get_vol = t2;
        }
    }
    if (pair_idx == (size_t)-1) return false;

    /* 3. Find builder + slider_new among next few calls after get_vol */
    uint32_t builder_beg = 0, builder_end = 0, slider_new = 0;
    size_t builder_idx = (size_t)-1;
    size_t b_limit = (pair_idx + 6u < nm) ? (pair_idx + 6u) : nm;
    for (size_t i = pair_idx + 2u; i < b_limit; i++) {
        uint32_t bb = 0, be = 0;
        if (!sb_find_func(mod, mcalls[i].target_rva, &bb, &be) || bb != mcalls[i].target_rva) continue;
        uint32_t bsz = be - bb;
        if (bsz < 0x100u || bsz > 0x600u) continue;
        uint32_t sl = 0;
        if (vb_exe_find_slider(mod, bb, be, &sl)) {
            builder_beg = bb;
            builder_end = be;
            slider_new = sl;
            builder_idx = i;
            break;
        }
    }
    if (builder_beg == 0 || slider_new == 0) return false;

    /* 4. Find perc_to_amp via reg_on_change vtable[4] among next few calls after builder */
    uint32_t perc_to_amp = 0;
    size_t r_limit = (builder_idx + 5u < nm) ? (builder_idx + 5u) : nm;
    for (size_t i = builder_idx + 1u; i < r_limit; i++) {
        uint32_t rb = 0, re = 0;
        if (!sb_find_func(mod, mcalls[i].target_rva, &rb, &re) || rb != mcalls[i].target_rva) continue;
        uint32_t pa = 0;
        if (vb_exe_find_perc_to_amp(mod, rb, re, &pa)) {
            perc_to_amp = pa;
            break;
        }
    }
    if (perc_to_amp == 0) return false;

    /* 5. Scan .pdata near get_vol / get_stream_vol for set_vol and set_stream_vol */
    static const uint8_t sig_set_body[11] = {
        0x0F, 0x28, 0xF3, 0x4C, 0x89, 0xC6, 0x41, 0x89, 0xD7, 0x48, 0x89
    };
    uint32_t scan_lo = (get_vol < get_stream_vol) ? get_vol : get_stream_vol;
    uint32_t scan_hi = ((get_vol > get_stream_vol) ? get_vol : get_stream_vol) + 0x6000u;
    const uint8_t* ptab = sb_rva_ptr(mod, mod->pdata.va, (size_t)mod->pdata_count * 12u);
    if (!ptab) return false;
    uint32_t set_hits[4] = {0};
    size_t n_set = 0;
    for (uint32_t i = 0; i < mod->pdata_count; i++) {
        uint32_t beg = 0, end = 0;
        memcpy(&beg, ptab + (size_t)i * 12u, 4);
        memcpy(&end, ptab + (size_t)i * 12u + 4u, 4);
        if (beg < scan_lo) continue;
        if (beg > scan_hi) break;
        if ((end - beg) < 0x400u) continue;
        uint32_t hit = 0;
        uint32_t body_end = (beg + 0x40u < end) ? (beg + 0x40u) : end;
        if (sb_find_pattern(mod, beg, body_end, sig_set_body, NULL, sizeof(sig_set_body), &hit)) {
            uint8_t b11 = 0;
            if (sb_read_u8(mod, hit + 11u, &b11) && b11 == 0xCFu) {
                if (n_set < 4) set_hits[n_set] = beg;
                n_set++;
            }
        }
    }
    if (n_set != 2) return false;

    out->ver = VB_SCAN_VER;
    out->tds = mod->timestamp;
    out->img_size = mod->size_of_image;
    out->menu_func = menu_beg;
    out->builder_beg = builder_beg;
    out->builder_end = builder_end;
    out->slider_new = slider_new;
    out->get_vol = get_vol;
    out->get_stream_vol = get_stream_vol;
    out->set_vol = set_hits[0];
    out->set_stream_vol = set_hits[1];
    out->perc_to_amp = perc_to_amp;
    return vb_exe_valid(mod, out);
}

static inline bool vb_media_find_clamp(const SbModule* mod, const uint8_t* prefix, size_t plen,
                                       const uint8_t* suffix, size_t slen, uint32_t* out_rva) {
    /* Layout: prefix(4) + disp32(4) + F3 0F <5D|10> + suffix(slen) */
    uint32_t sz = sb_sec_scan_size(mod, &mod->text);
    size_t total = plen + 4u + 3u + slen;
    if (sz < total) return false;
    const uint8_t* base = sb_rva_ptr(mod, mod->text.va, sz);
    if (!base) return false;

    const uint8_t* p = base;
    const uint8_t* end = base + sz - total + 1u;
    uint32_t found = 0;
    while (p < end) {
        const uint8_t* hit = (const uint8_t*)memchr(p, prefix[0], (size_t)(end - p));
        if (!hit) break;
        if (memcmp(hit, prefix, plen) == 0 &&
            hit[plen + 4u] == 0xF3u &&
            hit[plen + 5u] == 0x0Fu &&
            (hit[plen + 6u] == 0x5Du || hit[plen + 6u] == 0x10u) &&
            memcmp(hit + plen + 7u, suffix, slen) == 0) {
            uint32_t site = mod->text.va + (uint32_t)(hit - base);
            int32_t disp = 0;
            memcpy(&disp, hit + plen, 4);
            int64_t tgt64 = (int64_t)site + (int64_t)(plen + 4u) + (int64_t)disp;
            if (tgt64 > 0 && tgt64 < (int64_t)mod->size_of_image) {
                uint32_t tgt = (uint32_t)tgt64;
                uint32_t val = 0;
                if (sb_in_rdata(mod, tgt) && sb_read_u32(mod, tgt, &val) && val == 0x41200000u) {
                    if (found != 0) return false;
                    found = site;
                }
            }
        }
        p = hit + 1u;
    }
    if (found == 0) return false;
    *out_rva = found;
    return true;
}

static inline bool vb_scan_media(const SbModule* mod, VbMediaScan* out) {
    memset(out, 0, sizeof(*out));
    if (!mod || !sb_sec_has(&mod->text) || !sb_sec_has(&mod->rdata) || mod->pdata_count == 0) {
        return false;
    }

    /* 1. Locate conn_vol via unique body pattern + tail tag 0x0B */
    static const uint8_t pat_vol[21] = {
        0x0F, 0x28, 0xC3, 0x4C, 0x89, 0xC6, 0x48, 0x89, 0xD7,
        0x48, 0x8B, 0x99, 0x00, 0x00, 0x00, 0x00,
        0x48, 0x83, 0xC3, 0x10, 0xE8
    };
    static const uint8_t msk_vol[21] = {
        1, 1, 1, 1, 1, 1, 1, 1, 1,
        1, 1, 1, 0, 0, 1, 1,
        1, 1, 1, 1, 1
    };
    static const uint8_t tag_vol[9] = { 0x48, 0xC7, 0x44, 0x24, 0x30, 0x0B, 0x00, 0x00, 0x00 };

    uint32_t text_beg = mod->text.va;
    uint32_t text_end = mod->text.va + sb_sec_scan_size(mod, &mod->text);
    uint32_t conn_vol = 0;
    uint32_t conn_inner_off = 0;
    uint32_t cur = text_beg;
    while (cur < text_end) {
        uint32_t hit = 0;
        if (!sb_find_pattern(mod, cur, text_end, pat_vol, msk_vol, sizeof(pat_vol), &hit)) break;
        uint32_t vb = 0, ve = 0;
        if (sb_find_func(mod, hit, &vb, &ve)) {
            uint32_t off = 0;
            sb_read_u32(mod, hit + 12u, &off);
            bool tag_ok = false;
            uint8_t jmp_op = 0;
            if (ve >= vb + 5u && sb_read_u8(mod, ve - 5u, &jmp_op) && jmp_op == 0xE9u) {
                uint32_t tgt = sb_follow_jmp(mod, ve - 5u);
                uint32_t thit = 0;
                if (sb_in_text(mod, tgt) &&
                    sb_find_pattern(mod, tgt, tgt + 0xA0u, tag_vol, NULL, sizeof(tag_vol), &thit)) {
                    tag_ok = true;
                }
            }
            if (tag_ok && off != 0 && off < 0x1000u) {
                if (conn_vol != 0 && conn_vol != vb) return false;
                conn_vol = vb;
                conn_inner_off = off;
            }
        }
        cur = hit + 1u;
    }
    if (conn_vol == 0 || conn_inner_off == 0) return false;

    /* 2. Locate MediaConnection vtable in .rdata for slot -6 (conn_user) and slot +5 (conn_gain) */
    uint64_t ptr_base = mod->is_file ? mod->image_base : (uint64_t)(uintptr_t)mod->base;
    uint64_t needle = ptr_base + (uint64_t)conn_vol;
    uint32_t rdata_sz = sb_sec_scan_size(mod, &mod->rdata);
    const uint8_t* rbase = sb_rva_ptr(mod, mod->rdata.va, rdata_sz);
    if (!rbase) return false;

    uint32_t conn_user = 0, conn_gain = 0;
    uint8_t off_bytes[4];
    memcpy(off_bytes, &conn_inner_off, 4);
    static const uint8_t sig_xmm6[4] = { 0xF3, 0x0F, 0x10, 0xB5 };
    static const uint8_t sig_gain_body[3] = { 0x0F, 0x28, 0xF3 };
    static const uint8_t tag_gain[9] = { 0x48, 0xC7, 0x44, 0x24, 0x30, 0x10, 0x00, 0x00, 0x00 };

    for (uint32_t i = 0; i + 8u <= rdata_sz; i += 8u) {
        uint64_t val = 0;
        memcpy(&val, rbase + i, 8);
        if (val != needle) continue;
        uint32_t vt_slot = mod->rdata.va + i;
        if (vt_slot < mod->rdata.va + 6u * 8u) continue;
        uint32_t cu = 0, cg = 0;
        if (!sb_read_vtable_rva(mod, vt_slot - 6u * 8u, 0, &cu)) continue;
        if (!sb_read_vtable_rva(mod, vt_slot + 5u * 8u, 0, &cg)) continue;
        if (!sb_in_text(mod, cu) || !sb_in_text(mod, cg)) continue;

        /* Validate conn_user */
        uint32_t ub = 0, ue = 0;
        if (!sb_find_func(mod, cu, &ub, &ue) || ub != cu) continue;
        uint32_t usz = ue - ub;
        if (usz < 0x200u || usz > 0x600u) continue;
        uint32_t u_hit = 0;
        uint32_t u_off_end = (ub + 0x48u < ue) ? (ub + 0x48u) : ue;
        if (!sb_find_pattern(mod, ub, u_off_end, off_bytes, NULL, 4, &u_hit)) continue;
        if (!sb_find_pattern(mod, ub, ue, sig_xmm6, NULL, sizeof(sig_xmm6), &u_hit)) continue;

        /* Validate conn_gain thunk */
        const uint8_t* gp = sb_rva_ptr(mod, cg, 16);
        if (!gp) continue;
        if (gp[0] != 0x48u || gp[1] != 0x8Bu || gp[2] != 0x89u) continue;
        if (memcmp(gp + 3u, off_bytes, 4) != 0) continue;
        if (gp[7] != 0x48u || gp[8] != 0x83u || gp[9] != 0xC1u || gp[10] != 0x10u || gp[11] != 0xE9u) continue;
        uint32_t gtgt = sb_follow_jmp(mod, cg + 11u);
        if (!sb_in_text(mod, gtgt)) continue;
        uint32_t ghit = 0;
        if (!sb_find_pattern(mod, gtgt, gtgt + 0x30u, sig_gain_body, NULL, sizeof(sig_gain_body), &ghit)) continue;
        if (!sb_find_pattern(mod, gtgt, gtgt + 0xA0u, tag_gain, NULL, sizeof(tag_gain), &ghit)) continue;

        if (conn_user != 0 && (conn_user != cu || conn_gain != cg)) return false;
        conn_user = cu;
        conn_gain = cg;
    }
    if (conn_user == 0 || conn_gain == 0) return false;

    /* 3. Locate the three 10.0f clamp sites (accepting 0x5D minss or 0x10 movss) */
    static const uint8_t p_src[4]  = { 0xF3, 0x0F, 0x10, 0x05 };
    static const uint8_t s_src2[5] = { 0xC2, 0xF3, 0x0F, 0x11, 0x81 };
    static const uint8_t s_m1[4]   = { 0xC1, 0x0F, 0x29, 0x85 };
    static const uint8_t p_m2[4]   = { 0xF3, 0x0F, 0x10, 0x35 };
    static const uint8_t s_m2[1]   = { 0xF1 };

    uint32_t src_clamp = 0, mix_clamp1 = 0, mix_clamp2 = 0;
    if (!vb_media_find_clamp(mod, p_src, 4, s_src2, 5, &src_clamp)) return false;
    if (!vb_media_find_clamp(mod, p_src, 4, s_m1, 4, &mix_clamp1)) return false;
    if (!vb_media_find_clamp(mod, p_m2, 4, s_m2, 1, &mix_clamp2)) return false;

    out->ver = VB_SCAN_VER;
    out->tds = mod->timestamp;
    out->img_size = mod->size_of_image;
    out->conn_user = conn_user;
    out->conn_vol = conn_vol;
    out->conn_gain = conn_gain;
    out->src_clamp = src_clamp;
    out->mix_clamp1 = mix_clamp1;
    out->mix_clamp2 = mix_clamp2;
    out->conn_inner_off = conn_inner_off;
    return vb_media_valid(mod, out);
}

static inline int vb_exe_to_json(const VbExeScan* s, char* buf, size_t cap) {
    if (!s || !buf || cap < 64u) return 0;
    int n = snprintf(buf, cap,
        "{\"ver\":%u,\"tds\":%u,\"img_size\":%u,"
        "\"menu_func\":%u,\"builder_beg\":%u,\"builder_end\":%u,\"slider_new\":%u,"
        "\"get_vol\":%u,\"get_stream_vol\":%u,\"set_vol\":%u,\"set_stream_vol\":%u,"
        "\"perc_to_amp\":%u}",
        s->ver, s->tds, s->img_size,
        s->menu_func, s->builder_beg, s->builder_end, s->slider_new,
        s->get_vol, s->get_stream_vol, s->set_vol, s->set_stream_vol,
        s->perc_to_amp);
    return (n > 0 && (size_t)n < cap) ? n : 0;
}

static inline bool vb_exe_from_json(const char* s, size_t len, const SbModule* mod, VbExeScan* out) {
    memset(out, 0, sizeof(*out));
    if (!s || len == 0 || !mod) return false;
    uint64_t v = 0;
    if (!sb_json_get_u64(s, 0, len, "ver", &v)) return false; out->ver = (uint32_t)v;
    if (!sb_json_get_u64(s, 0, len, "tds", &v)) return false; out->tds = (uint32_t)v;
    if (!sb_json_get_u64(s, 0, len, "img_size", &v)) return false; out->img_size = (uint32_t)v;
    if (!sb_json_get_u64(s, 0, len, "menu_func", &v)) return false; out->menu_func = (uint32_t)v;
    if (!sb_json_get_u64(s, 0, len, "builder_beg", &v)) return false; out->builder_beg = (uint32_t)v;
    if (!sb_json_get_u64(s, 0, len, "builder_end", &v)) return false; out->builder_end = (uint32_t)v;
    if (!sb_json_get_u64(s, 0, len, "slider_new", &v)) return false; out->slider_new = (uint32_t)v;
    if (!sb_json_get_u64(s, 0, len, "get_vol", &v)) return false; out->get_vol = (uint32_t)v;
    if (!sb_json_get_u64(s, 0, len, "get_stream_vol", &v)) return false; out->get_stream_vol = (uint32_t)v;
    if (!sb_json_get_u64(s, 0, len, "set_vol", &v)) return false; out->set_vol = (uint32_t)v;
    if (!sb_json_get_u64(s, 0, len, "set_stream_vol", &v)) return false; out->set_stream_vol = (uint32_t)v;
    if (!sb_json_get_u64(s, 0, len, "perc_to_amp", &v)) return false; out->perc_to_amp = (uint32_t)v;
    return vb_exe_valid(mod, out);
}

static inline int vb_media_to_json(const VbMediaScan* s, char* buf, size_t cap) {
    if (!s || !buf || cap < 64u) return 0;
    int n = snprintf(buf, cap,
        "{\"ver\":%u,\"tds\":%u,\"img_size\":%u,"
        "\"conn_user\":%u,\"conn_vol\":%u,\"conn_gain\":%u,"
        "\"src_clamp\":%u,\"mix_clamp1\":%u,\"mix_clamp2\":%u,"
        "\"conn_inner_off\":%u}",
        s->ver, s->tds, s->img_size,
        s->conn_user, s->conn_vol, s->conn_gain,
        s->src_clamp, s->mix_clamp1, s->mix_clamp2,
        s->conn_inner_off);
    return (n > 0 && (size_t)n < cap) ? n : 0;
}

static inline bool vb_media_from_json(const char* s, size_t len, const SbModule* mod, VbMediaScan* out) {
    memset(out, 0, sizeof(*out));
    if (!s || len == 0 || !mod) return false;
    uint64_t v = 0;
    if (!sb_json_get_u64(s, 0, len, "ver", &v)) return false; out->ver = (uint32_t)v;
    if (!sb_json_get_u64(s, 0, len, "tds", &v)) return false; out->tds = (uint32_t)v;
    if (!sb_json_get_u64(s, 0, len, "img_size", &v)) return false; out->img_size = (uint32_t)v;
    if (!sb_json_get_u64(s, 0, len, "conn_user", &v)) return false; out->conn_user = (uint32_t)v;
    if (!sb_json_get_u64(s, 0, len, "conn_vol", &v)) return false; out->conn_vol = (uint32_t)v;
    if (!sb_json_get_u64(s, 0, len, "conn_gain", &v)) return false; out->conn_gain = (uint32_t)v;
    if (!sb_json_get_u64(s, 0, len, "src_clamp", &v)) return false; out->src_clamp = (uint32_t)v;
    if (!sb_json_get_u64(s, 0, len, "mix_clamp1", &v)) return false; out->mix_clamp1 = (uint32_t)v;
    if (!sb_json_get_u64(s, 0, len, "mix_clamp2", &v)) return false; out->mix_clamp2 = (uint32_t)v;
    if (!sb_json_get_u64(s, 0, len, "conn_inner_off", &v)) return false; out->conn_inner_off = (uint32_t)v;
    return vb_media_valid(mod, out);
}

#endif /* VB_SCAN_H */
