#ifndef MA_SCAN_H
#define MA_SCAN_H

#include "sb_scan.h"

#define MA_SCAN_VER   1u
#define MA_CACHE_KEY  "ma_scan_v1"
#define MA_MAX_ATTACH 16u

typedef struct MaScan {
    uint32_t ver;
    uint32_t tds;
    uint32_t img_size;
    uint32_t attach_count;
    uint32_t attach_fns[MA_MAX_ATTACH];
    uint32_t insert_inline_icon;
    uint32_t build_img_icon;
    uint32_t clone_string;
    uint32_t str_to_shared;
    uint32_t is_compact;
    uint32_t get_scale;
    uint32_t scale_a;
    uint32_t scale_b;
    uint32_t inline_icon_size;
    uint32_t links_off;
    uint32_t span_stride;
    uint32_t span_kind_off;
    uint32_t user_tag;
} MaScan;

static inline bool ma_scan_valid(const SbModule* mod, const MaScan* s) {
    if (!mod || !s) return false;
    if (s->ver != MA_SCAN_VER) return false;
    if (s->tds != mod->timestamp || s->img_size != mod->size_of_image) return false;
    if (s->attach_count < 1u || s->attach_count > MA_MAX_ATTACH) return false;
    for (uint32_t i = 0; i < s->attach_count; i++) {
        if (!sb_in_text(mod, s->attach_fns[i])) return false;
    }
    if (!sb_in_text(mod, s->insert_inline_icon) ||
        !sb_in_text(mod, s->build_img_icon) || !sb_in_text(mod, s->clone_string) ||
        !sb_in_text(mod, s->str_to_shared) || !sb_in_text(mod, s->is_compact) ||
        !sb_in_text(mod, s->get_scale)) {
        return false;
    }
    if (!sb_in_rdata(mod, s->scale_a) || !sb_in_rdata(mod, s->scale_b)) return false;
    if (s->inline_icon_size < 0x98u || s->inline_icon_size > 0x100u || (s->inline_icon_size % 8u) != 0) {
        return false;
    }
    if (s->links_off == 0 || s->span_stride == 0 || s->span_kind_off == 0) return false;
    return true;
}

static inline bool ma_va_to_rva(const SbLocators* loc, const SbModule* mod, uint64_t va, uint32_t* out_rva) {
    if (va < loc->saved_base) return false;
    uint64_t rva = (va - loc->saved_base) + (uint64_t)mod->first_sec_va;
    if (rva == 0 || rva >= (uint64_t)mod->size_of_image) return false;
    *out_rva = (uint32_t)rva;
    return true;
}

static inline bool ma_scan_resolve(const SbModule* mod, const SbLocators* loc, MaScan* out) {
    memset(out, 0, sizeof(*out));
    if (!mod || !loc || !sb_sec_has(&mod->text) || !sb_sec_has(&mod->rdata) || mod->pdata_count == 0) {
        return false;
    }

    /* 1. From locators.json: header::name_style.scale.Inline */
    size_t ok_s = 0, ok_e = 0, sc_s = 0, sc_e = 0, inl_s = 0, inl_e = 0;
    if (!sb_loc_get_ok(loc, "header::name_style", &ok_s, &ok_e)) return false;
    if (!sb_json_find_field(loc->buf, ok_s, ok_e, "scale", &sc_s, &sc_e)) return false;
    if (!sb_json_find_field(loc->buf, sc_s, sc_e, "Inline", &inl_s, &inl_e)) return false;

    uint64_t v = 0;
    if (!sb_json_get_u64(loc->buf, inl_s, inl_e, "first", &v) || !ma_va_to_rva(loc, mod, v, &out->scale_a)) return false;
    if (!sb_json_get_u64(loc->buf, inl_s, inl_e, "second", &v) || !ma_va_to_rva(loc, mod, v, &out->scale_b)) return false;
    if (!sb_json_get_u64(loc->buf, inl_s, inl_e, "read", &v) || !ma_va_to_rva(loc, mod, v, &out->get_scale)) return false;
    if (!sb_json_get_u64(loc->buf, inl_s, inl_e, "skip_second", &v) || !ma_va_to_rva(loc, mod, v, &out->is_compact)) return false;

    /* 2. From locators.json: role_colors::mention_style */
    if (!sb_loc_get_ok(loc, "role_colors::mention_style", &ok_s, &ok_e)) return false;
    if (!sb_json_get_u64(loc->buf, ok_s, ok_e, "links", &v)) return false;
    out->links_off = (uint32_t)v;
    if (!sb_json_get_u64(loc->buf, ok_s, ok_e, "stride", &v)) return false;
    out->span_stride = (uint32_t)v;
    if (!sb_json_get_u64(loc->buf, ok_s, ok_e, "kind", &v)) return false;
    out->span_kind_off = (uint32_t)v;
    if (!sb_json_get_u64(loc->buf, ok_s, ok_e, "user", &v)) return false;
    out->user_tag = (uint32_t)v;

    /* 3. attach_mention_icons via "game-mention-icon" LEA xref in a fn calling is_compact + get_scale */
    uint32_t gm_rvas[16] = {0};
    size_t n_gm = sb_find_str_rdata(mod, "game-mention-icon", gm_rvas, 16);
    if (n_gm == 0) return false;

    SbXref xrefs[64];
    size_t nx = sb_find_lea_xrefs(mod, gm_rvas, n_gm, xrefs, 64);
    uint32_t fb = 0, fe = 0, gm_site = 0;
    for (size_t i = 0; i < nx; i++) {
        uint32_t cfb = xrefs[i].fn_beg;
        uint32_t cfe = xrefs[i].fn_end;
        if (cfb == 0 || cfe <= cfb || (cfe - cfb) < 0x800u) continue;
        if (!sb_fn_calls(mod, cfb, cfe, out->is_compact)) continue;
        if (!sb_fn_calls(mod, cfb, cfe, out->get_scale)) continue;
        bool dup = false;
        for (uint32_t k = 0; k < out->attach_count; k++) {
            if (out->attach_fns[k] == cfb) { dup = true; break; }
        }
        if (dup) continue;
        if (out->attach_count < MA_MAX_ATTACH) {
            if (out->attach_count == 0) {
                fb = cfb;
                fe = cfe;
                gm_site = xrefs[i].site_rva;
            }
            out->attach_fns[out->attach_count++] = cfb;
        }
    }
    if (out->attach_count == 0 || fb == 0 || gm_site == 0) return false;

    /* 4. clone_string, build_img_icon, str_to_shared relative to is_compact and get_scale */
    SbCall calls[128];
    size_t ncalls = sb_list_calls(mod, fb, fe, calls, 128, false);
    if (ncalls < 5) return false;

    int compact_idx = -1;
    for (size_t i = 1; i < ncalls; i++) {
        if (sb_follow_jmp(mod, calls[i].target_rva) == out->is_compact) {
            compact_idx = (int)i;
            break;
        }
    }
    if (compact_idx < 1) return false;
    out->clone_string = sb_follow_jmp(mod, calls[compact_idx - 1].target_rva);

    int scale_idx = -1;
    for (size_t i = (size_t)compact_idx + 1u; i + 2u < ncalls; i++) {
        if (sb_follow_jmp(mod, calls[i].target_rva) == out->get_scale) {
            scale_idx = (int)i;
            break;
        }
    }
    if (scale_idx < 0) return false;
    while ((size_t)scale_idx + 1u < ncalls &&
           sb_follow_jmp(mod, calls[scale_idx + 1].target_rva) == out->get_scale) {
        scale_idx++;
    }
    if ((size_t)scale_idx + 2u >= ncalls) return false;
    out->build_img_icon = sb_follow_jmp(mod, calls[scale_idx + 1].target_rva);
    out->str_to_shared  = sb_follow_jmp(mod, calls[scale_idx + 2].target_rva);

    /* 5. insert_inline_icon: first call within +0x60 after "game-mention-icon" LEA */
    SbCall icalls[4];
    if (sb_list_calls(mod, gm_site, gm_site + 0x60u, icalls, 4, false) < 1) return false;
    uint32_t ins = sb_follow_jmp(mod, icalls[0].target_rva);
    uint32_t ib = 0, ie = 0;
    if (!sb_in_text(mod, ins) || !sb_find_func(mod, ins, &ib, &ie)) return false;
    out->insert_inline_icon = ib;

    /* 6. inline_icon_size: mov r8d, imm32 (41 B8 sz:u32) inside insert_inline_icon */
    uint32_t ispan = ie - ib;
    const uint8_t* ibuf = sb_rva_ptr(mod, ib, ispan);
    if (!ibuf) return false;
    for (uint32_t i = 0; i + 6u <= ispan; i++) {
        if (ibuf[i] == 0x41 && ibuf[i + 1] == 0xB8) {
            uint32_t sz = 0;
            memcpy(&sz, ibuf + i + 2, 4);
            if (sz >= 0x98u && sz <= 0x100u && (sz % 8u) == 0) {
                out->inline_icon_size = sz;
                break;
            }
        }
    }
    if (out->inline_icon_size == 0) return false;

    out->ver = MA_SCAN_VER;
    out->tds = mod->timestamp;
    out->img_size = mod->size_of_image;
    return ma_scan_valid(mod, out);
}

static inline int ma_scan_to_json(const MaScan* s, char* buf, size_t cap) {
    if (!s || !buf || cap < 512u) return 0;
    if (s->attach_count < 1u || s->attach_count > MA_MAX_ATTACH) return 0;
    int pos = snprintf(buf, cap,
        "{\"ver\":%u,\"tds\":%u,\"img_size\":%u,\"ac\":%u,\"af\":[",
        s->ver, s->tds, s->img_size, s->attach_count);
    if (pos <= 0 || (size_t)pos >= cap) return 0;
    for (uint32_t i = 0; i < s->attach_count; i++) {
        int n = snprintf(buf + pos, cap - (size_t)pos, "%s%u", i == 0 ? "" : ",", s->attach_fns[i]);
        if (n <= 0 || (size_t)(pos + n) >= cap) return 0;
        pos += n;
    }
    int n = snprintf(buf + pos, cap - (size_t)pos,
        "],\"ins\":%u,\"bld\":%u,\"cln\":%u,"
        "\"shr\":%u,\"cmp\":%u,\"gsc\":%u,\"sa\":%u,\"sb\":%u,\"isz\":%u,"
        "\"lo\":%u,\"st\":%u,\"ko\":%u,\"ut\":%u}",
        s->insert_inline_icon,
        s->build_img_icon, s->clone_string, s->str_to_shared, s->is_compact, s->get_scale,
        s->scale_a, s->scale_b, s->inline_icon_size,
        s->links_off, s->span_stride, s->span_kind_off, s->user_tag);
    if (n <= 0 || (size_t)(pos + n) >= cap) return 0;
    return pos + n;
}

static inline bool ma_scan_from_json(const char* s, size_t len, const SbModule* mod, MaScan* out) {
    memset(out, 0, sizeof(*out));
    if (!s || len == 0 || !mod) return false;
    uint64_t v = 0;
    if (!sb_json_get_u64(s, 0, len, "ver", &v)) return false; out->ver = (uint32_t)v;
    if (!sb_json_get_u64(s, 0, len, "tds", &v)) return false; out->tds = (uint32_t)v;
    if (!sb_json_get_u64(s, 0, len, "img_size", &v)) return false; out->img_size = (uint32_t)v;
    if (!sb_json_get_u64(s, 0, len, "ac", &v)) return false;
    if (v < 1u || v > MA_MAX_ATTACH) return false;
    out->attach_count = (uint32_t)v;
    size_t tmp_af[MA_MAX_ATTACH] = {0};
    if (!sb_json_get_u64_arr(s, 0, len, "af", tmp_af, (int)out->attach_count)) return false;
    for (uint32_t i = 0; i < out->attach_count; i++) {
        out->attach_fns[i] = (uint32_t)tmp_af[i];
    }
    if (!sb_json_get_u64(s, 0, len, "ins", &v)) return false; out->insert_inline_icon = (uint32_t)v;
    if (!sb_json_get_u64(s, 0, len, "bld", &v)) return false; out->build_img_icon = (uint32_t)v;
    if (!sb_json_get_u64(s, 0, len, "cln", &v)) return false; out->clone_string = (uint32_t)v;
    if (!sb_json_get_u64(s, 0, len, "shr", &v)) return false; out->str_to_shared = (uint32_t)v;
    if (!sb_json_get_u64(s, 0, len, "cmp", &v)) return false; out->is_compact = (uint32_t)v;
    if (!sb_json_get_u64(s, 0, len, "gsc", &v)) return false; out->get_scale = (uint32_t)v;
    if (!sb_json_get_u64(s, 0, len, "sa", &v)) return false; out->scale_a = (uint32_t)v;
    if (!sb_json_get_u64(s, 0, len, "sb", &v)) return false; out->scale_b = (uint32_t)v;
    if (!sb_json_get_u64(s, 0, len, "isz", &v)) return false; out->inline_icon_size = (uint32_t)v;
    if (!sb_json_get_u64(s, 0, len, "lo", &v)) return false; out->links_off = (uint32_t)v;
    if (!sb_json_get_u64(s, 0, len, "st", &v)) return false; out->span_stride = (uint32_t)v;
    if (!sb_json_get_u64(s, 0, len, "ko", &v)) return false; out->span_kind_off = (uint32_t)v;
    if (!sb_json_get_u64(s, 0, len, "ut", &v)) return false; out->user_tag = (uint32_t)v;
    return ma_scan_valid(mod, out);
}

#endif /* MA_SCAN_H */
