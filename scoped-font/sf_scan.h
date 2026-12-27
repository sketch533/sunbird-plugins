#ifndef SF_SCAN_H
#define SF_SCAN_H

#include "sb_scan.h"

#define SF_SCAN_VER  1u
#define SF_CACHE_KEY "sf_scan_v1"

typedef struct SfScan {
    uint32_t ver;
    uint32_t tds;
    uint32_t img_size;

    /* Hook targets (8 required + 1 optional Leyline voice) */
    uint32_t msg_body_wrapper;
    uint32_t typo1_wrap;
    uint32_t typo2_inner;
    uint32_t typo2_wrap;
    uint32_t typo3_wrap;
    uint32_t composer_wrapper;
    uint32_t div_typography;
    uint32_t mana_text_new;
    uint32_t typo4_inner;

    /* Direct helper functions */
    uint32_t node_font_family_1;
    uint32_t node_font_size_1;
    uint32_t node_font_weight_1;
    uint32_t node_font_family_2;
    uint32_t node_font_weight_2;
    uint32_t node_font_family_3;
    uint32_t node_font_weight_3;
    uint32_t div_font_family;
    uint32_t node_font_family_4;
    uint32_t node_font_weight_4;

    /* Return address RVAs */
    uint32_t header_name_ret;
    uint32_t member_name_ret;
    uint32_t member_name_ret_grad;
    uint32_t activity_name_ret;
    uint32_t activity_name_ret_grad;
    uint32_t reply_bar_name_ret;
    uint32_t vu_name_typo_ret;
    uint32_t vu_leyline_ret_1;
    uint32_t vu_leyline_ret_2;
    uint32_t friend_text_ret_1;
    uint32_t friend_text_ret_2;

    /* GPUI symbols & layout offsets (cached from locators.json) */
    uint32_t gpui_caller_loc;
    uint32_t gpui_div_new;
    uint32_t gpui_div_flex_col;
    uint32_t gpui_div_style_mut;
    uint32_t gpui_div_into_any;
    uint32_t gpui_div_push_any;
    uint32_t div_size;
    uint32_t off_div_children;
    uint32_t style_bytes;
    uint32_t off_font_family;
    uint32_t off_font_size;
    uint32_t off_font_weight;
    uint32_t off_flex_grow;
    uint32_t off_size0;
    uint32_t off_min_size0;
} SfScan;

static inline bool sf_va_to_rva(const SbLocators* loc, const SbModule* mod, uint64_t va, uint32_t* out_rva) {
    if (!loc || !mod || !out_rva || va < loc->saved_base) return false;
    uint64_t rva = (va - loc->saved_base) + (uint64_t)mod->first_sec_va;
    if (rva == 0 || rva >= (uint64_t)mod->size_of_image) return false;
    *out_rva = (uint32_t)rva;
    return true;
}

static inline uint32_t sf_follow_thunk(const SbModule* mod, uint32_t rva) {
    uint32_t cur = sb_follow_jmp(mod, rva);
    for (int hop = 0; hop < 4; hop++) {
        const uint8_t* p = sb_rva_ptr(mod, cur, 8u);
        if (!p) break;
        if (p[0] == 0xE9) {
            int32_t rel = 0;
            memcpy(&rel, p + 1, 4);
            int64_t next = (int64_t)cur + 5LL + (int64_t)rel;
            if (next <= 0 || next >= (int64_t)mod->size_of_image || !sb_in_text(mod, (uint32_t)next)) break;
            cur = (uint32_t)next;
            continue;
        }
        /* Handle stub: mov r9b, imm8; jmp rel32 (41 B1 xx E9 rel32) */
        if (p[0] == 0x41 && p[1] == 0xB1 && p[3] == 0xE9) {
            int32_t rel = 0;
            memcpy(&rel, p + 4, 4);
            int64_t next = (int64_t)cur + 8LL + (int64_t)rel;
            if (next <= 0 || next >= (int64_t)mod->size_of_image || !sb_in_text(mod, (uint32_t)next)) break;
            cur = (uint32_t)next;
            continue;
        }
        break;
    }
    return cur;
}

static inline bool sf_fn_calls_thunk(const SbModule* mod, uint32_t beg, uint32_t end, uint32_t target_rva) {
    if (!mod || end <= beg || (end - beg) < 5u || target_rva == 0) return false;
    uint32_t span = end - beg;
    const uint8_t* base = sb_rva_ptr(mod, beg, span);
    if (!base) return false;
    const uint8_t* p = base;
    const uint8_t* stop = base + span - 4u;
    while (p < stop) {
        const uint8_t* hit = (const uint8_t*)memchr(p, 0xE8, (size_t)(stop - p));
        if (!hit) break;
        int32_t rel = 0;
        memcpy(&rel, hit + 1, 4);
        uint32_t site = beg + (uint32_t)(hit - base);
        int64_t tgt64 = (int64_t)site + 5LL + (int64_t)rel;
        if (tgt64 > 0 && tgt64 < (int64_t)mod->size_of_image) {
            uint32_t tgt = (uint32_t)tgt64;
            if (tgt == target_rva) return true;
            if (sb_in_text(mod, tgt) && sf_follow_thunk(mod, tgt) == target_rva) return true;
        }
        p = hit + 1u;
    }
    return false;
}

static inline uint32_t sf_count_calls_to(const SbModule* mod, uint32_t beg, uint32_t end, uint32_t target_rva) {
    if (!mod || end <= beg || (end - beg) < 5u || target_rva == 0) return 0;
    uint32_t span = end - beg;
    const uint8_t* base = sb_rva_ptr(mod, beg, span);
    if (!base) return 0;
    uint32_t count = 0;
    const uint8_t* p = base;
    const uint8_t* stop = base + span - 4u;
    while (p < stop) {
        const uint8_t* hit = (const uint8_t*)memchr(p, 0xE8, (size_t)(stop - p));
        if (!hit) break;
        int32_t rel = 0;
        memcpy(&rel, hit + 1, 4);
        uint32_t site = beg + (uint32_t)(hit - base);
        int64_t tgt64 = (int64_t)site + 5LL + (int64_t)rel;
        if (tgt64 > 0 && tgt64 < (int64_t)mod->size_of_image) {
            uint32_t tgt = (uint32_t)tgt64;
            if (tgt == target_rva || (sb_in_text(mod, tgt) && sf_follow_thunk(mod, tgt) == target_rva)) {
                count++;
            }
        }
        p = hit + 1u;
    }
    return count;
}

static inline bool sf_find_single_small_caller(const SbModule* mod, uint32_t target_rva,
                                               uint32_t max_fn_sz, uint32_t* out_fn_beg) {
    if (!mod || !sb_sec_has(&mod->text) || !out_fn_beg || target_rva == 0) return false;
    uint32_t t_va = mod->text.va;
    uint32_t t_sz = sb_sec_scan_size(mod, &mod->text);
    const uint8_t* t_ptr = sb_rva_ptr(mod, t_va, t_sz);
    if (!t_ptr || t_sz < 5u) return false;

    uint32_t found = 0;
    const uint8_t* p = t_ptr;
    const uint8_t* stop = t_ptr + t_sz - 4u;
    while (p < stop) {
        const uint8_t* hit = (const uint8_t*)memchr(p, 0xE8, (size_t)(stop - p));
        if (!hit) break;
        uint32_t site = t_va + (uint32_t)(hit - t_ptr);
        int32_t rel = 0;
        memcpy(&rel, hit + 1, 4);
        int64_t tgt64 = (int64_t)site + 5LL + (int64_t)rel;
        if (tgt64 > 0 && tgt64 < (int64_t)mod->size_of_image) {
            uint32_t tgt = (uint32_t)tgt64;
            if (tgt == target_rva || (sb_in_text(mod, tgt) && sb_follow_jmp(mod, tgt) == target_rva)) {
                uint32_t fb = 0, fe = 0;
                if (sb_find_func(mod, site, &fb, &fe) && fe > fb && (fe - fb) <= max_fn_sz) {
                    if (found != 0 && found != fb) return false;
                    found = fb;
                }
            }
        }
        p = hit + 1u;
    }
    if (found == 0) return false;
    *out_fn_beg = found;
    return true;
}

static inline bool sf_is_typo_inner(const SbModule* mod, uint32_t fn_rva, uint32_t get_scale) {
    uint32_t fb = 0, fe = 0;
    if (!sb_in_text(mod, fn_rva) || !sb_find_func(mod, fn_rva, &fb, &fe)) return false;
    if (fb != fn_rva) return false;
    uint32_t sz = fe - fb;
    if (sz < 0x140u || sz > 0x300u) return false;
    return sf_count_calls_to(mod, fb, fe, get_scale) >= 2u;
}

static inline bool sf_is_typo_wrap(const SbModule* mod, uint32_t fn_rva,
                                   uint32_t is_compact, uint32_t get_scale, uint32_t* out_inner) {
    uint32_t fb = 0, fe = 0;
    if (!sb_in_text(mod, fn_rva) || !sb_find_func(mod, fn_rva, &fb, &fe)) return false;
    if (fb != fn_rva) return false;
    uint32_t sz = fe - fb;
    if (sz < 0x20u || sz > 0x80u) return false;
    if (!sf_fn_calls_thunk(mod, fb, fe, is_compact)) return false;

    SbCall calls[16];
    size_t n = sb_list_calls(mod, fb, fe, calls, 16, false);
    for (size_t i = 0; i < n; i++) {
        uint32_t tgt = sf_follow_thunk(mod, calls[i].target_rva);
        if (sf_is_typo_inner(mod, tgt, get_scale)) {
            if (out_inner) *out_inner = tgt;
            return true;
        }
    }
    return false;
}

static inline bool sf_extract_typo_helpers(const SbModule* mod, uint32_t typo_inner,
                                           uint32_t get_scale,
                                           uint32_t* out_ff, uint32_t* out_fs, uint32_t* out_fw) {
    uint32_t fb = 0, fe = 0;
    if (!sb_find_func(mod, typo_inner, &fb, &fe)) return false;
    uint32_t sz = fe - fb;
    if (sz < 0x140u || sz > 0x300u) return false;

    SbCall calls[64];
    size_t n = sb_list_calls(mod, fb, fe, calls, 64, false);
    if (n < 6u) return false;

    int g1 = -1;
    for (size_t i = 1; i < n; i++) {
        if (sf_follow_thunk(mod, calls[i].target_rva) == get_scale) {
            g1 = (int)i;
            break;
        }
    }
    if (g1 < 1) return false;

    uint32_t ff = sf_follow_thunk(mod, calls[g1 - 1].target_rva);
    size_t k = (size_t)g1;
    while (k < n && sf_follow_thunk(mod, calls[k].target_rva) == get_scale) k++;
    if (k >= n) return false;
    size_t fs_idx = k;
    uint32_t fs = sf_follow_thunk(mod, calls[fs_idx].target_rva);

    int g2 = -1;
    for (size_t i = fs_idx + 1u; i < n; i++) {
        if (sf_follow_thunk(mod, calls[i].target_rva) == get_scale) {
            g2 = (int)i;
            break;
        }
    }
    if (g2 < 0) return false;
    size_t lh_idx = (size_t)g2;
    while (lh_idx < n && sf_follow_thunk(mod, calls[lh_idx].target_rva) == get_scale) lh_idx++;
    if (lh_idx + 1u >= n) return false;
    uint32_t fw = sf_follow_thunk(mod, calls[lh_idx + 1u].target_rva);

    if (!sb_in_text(mod, ff) || !sb_in_text(mod, fs) || !sb_in_text(mod, fw)) return false;
    if (out_ff) *out_ff = ff;
    if (out_fs) *out_fs = fs;
    if (out_fw) *out_fw = fw;
    return true;
}

static inline bool sf_is_mana_text_new(const SbModule* mod, uint32_t fn_rva, uint32_t style_bytes) {
    uint32_t fb = 0, fe = 0;
    if (!sb_in_text(mod, fn_rva) || !sb_find_func(mod, fn_rva, &fb, &fe)) return false;
    if (fb != fn_rva) return false;
    uint32_t sz = fe - fb;
    if (sz < 0x100u || sz > 0x240u) return false;

    static const uint8_t pat_lea[4] = { 0x48, 0x8D, 0x4F, 0x10 };
    uint8_t pat_sz[6] = { 0x41, 0xB8, 0, 0, 0, 0 };
    memcpy(pat_sz + 2, &style_bytes, 4);
    uint32_t hit = 0;
    return sb_find_pattern(mod, fb, fe, pat_lea, NULL, sizeof(pat_lea), &hit) &&
           sb_find_pattern(mod, fb, fe, pat_sz, NULL, sizeof(pat_sz), &hit);
}

static inline bool sf_scan_valid(const SbModule* mod, const SfScan* s) {
    if (!mod || !s) return false;
    if (s->ver != SF_SCAN_VER) return false;
    if (s->tds != mod->timestamp || s->img_size != mod->size_of_image) return false;

    /* Required hook targets */
    if (!sb_in_text(mod, s->msg_body_wrapper) ||
        !sb_in_text(mod, s->typo1_wrap) ||
        !sb_in_text(mod, s->typo2_inner) ||
        !sb_in_text(mod, s->typo2_wrap) ||
        !sb_in_text(mod, s->typo3_wrap) ||
        !sb_in_text(mod, s->composer_wrapper) ||
        !sb_in_text(mod, s->div_typography) ||
        !sb_in_text(mod, s->mana_text_new)) {
        return false;
    }
    /* Optional Leyline voice hook + helpers */
    if (s->typo4_inner != 0) {
        if (!sb_in_text(mod, s->typo4_inner) ||
            !sb_in_text(mod, s->node_font_family_4) ||
            !sb_in_text(mod, s->node_font_weight_4) ||
            !sb_in_text(mod, s->vu_leyline_ret_1)) {
            return false;
        }
        if (s->vu_leyline_ret_2 != 0 && !sb_in_text(mod, s->vu_leyline_ret_2)) return false;
    }

    /* Required helpers */
    if (!sb_in_text(mod, s->node_font_family_1) ||
        !sb_in_text(mod, s->node_font_size_1) ||
        !sb_in_text(mod, s->node_font_weight_1) ||
        !sb_in_text(mod, s->node_font_family_2) ||
        !sb_in_text(mod, s->node_font_weight_2) ||
        !sb_in_text(mod, s->node_font_family_3) ||
        !sb_in_text(mod, s->node_font_weight_3) ||
        !sb_in_text(mod, s->div_font_family)) {
        return false;
    }

    /* Required return addresses */
    if (!sb_in_text(mod, s->header_name_ret) ||
        !sb_in_text(mod, s->member_name_ret) ||
        !sb_in_text(mod, s->activity_name_ret) ||
        !sb_in_text(mod, s->reply_bar_name_ret) ||
        !sb_in_text(mod, s->vu_name_typo_ret) ||
        !sb_in_text(mod, s->friend_text_ret_1)) {
        return false;
    }
    if (s->member_name_ret_grad != 0 && !sb_in_text(mod, s->member_name_ret_grad)) return false;
    if (s->activity_name_ret_grad != 0 && !sb_in_text(mod, s->activity_name_ret_grad)) return false;
    if (s->friend_text_ret_2 != 0 && !sb_in_text(mod, s->friend_text_ret_2)) return false;

    /* GPUI symbols & layout bounds */
    if (!sb_in_rdata(mod, s->gpui_caller_loc) ||
        !sb_in_text(mod, s->gpui_div_new) ||
        !sb_in_text(mod, s->gpui_div_flex_col) ||
        !sb_in_text(mod, s->gpui_div_style_mut) ||
        !sb_in_text(mod, s->gpui_div_into_any) ||
        !sb_in_text(mod, s->gpui_div_push_any)) {
        return false;
    }
    if (s->div_size == 0 || s->div_size > 256u ||
        s->style_bytes == 0 || s->style_bytes > 4096u ||
        s->off_font_family + 24u > s->style_bytes ||
        s->off_font_size + 8u > s->style_bytes ||
        s->off_font_weight + 8u > s->style_bytes ||
        s->off_flex_grow + 8u > s->style_bytes ||
        s->off_size0 + 8u > s->style_bytes ||
        s->off_min_size0 + 8u > s->style_bytes) {
        return false;
    }
    return true;
}

static inline bool sf_scan_resolve(const SbModule* mod, const SbLocators* loc, SfScan* out) {
    memset(out, 0, sizeof(*out));
    if (!mod || !loc || !sb_sec_has(&mod->text) || !sb_sec_has(&mod->rdata) || mod->pdata_count == 0) {
        return false;
    }

    /* 1. GPUI symbols & layouts from locators.json */
    size_t ok_s = 0, ok_e = 0;
    uint64_t v = 0;
    if (!sb_loc_get_ok(loc, "locate::gpui::gpui", &ok_s, &ok_e)) return false;
    if (!sb_json_get_u64(loc->buf, ok_s, ok_e, "caller_loc", &v) || !sf_va_to_rva(loc, mod, v, &out->gpui_caller_loc)) return false;
    if (!sb_json_get_u64(loc->buf, ok_s, ok_e, "div_new", &v) || !sf_va_to_rva(loc, mod, v, &out->gpui_div_new)) return false;
    if (!sb_json_get_u64(loc->buf, ok_s, ok_e, "div_flex_col", &v) || !sf_va_to_rva(loc, mod, v, &out->gpui_div_flex_col)) return false;
    if (!sb_json_get_u64(loc->buf, ok_s, ok_e, "div_style_mut", &v) || !sf_va_to_rva(loc, mod, v, &out->gpui_div_style_mut)) return false;
    if (!sb_json_get_u64(loc->buf, ok_s, ok_e, "div_into_any", &v) || !sf_va_to_rva(loc, mod, v, &out->gpui_div_into_any)) return false;
    if (!sb_json_get_u64(loc->buf, ok_s, ok_e, "div_push_any", &v) || !sf_va_to_rva(loc, mod, v, &out->gpui_div_push_any)) return false;

    if (!sb_loc_get_ok(loc, "gpui_layout::gpui_layouts", &ok_s, &ok_e)) return false;
    size_t div_s = 0, div_e = 0, st_s = 0, st_e = 0;
    if (!sb_json_find_field(loc->buf, ok_s, ok_e, "div", &div_s, &div_e)) return false;
    if (!sb_json_get_u64(loc->buf, div_s, div_e, "size", &v)) return false;
    out->div_size = (uint32_t)v;
    if (!sb_json_get_u64(loc->buf, div_s, div_e, "children", &v)) return false;
    out->off_div_children = (uint32_t)v;

    if (!sb_json_find_field(loc->buf, ok_s, ok_e, "style", &st_s, &st_e)) return false;
    size_t sz_arr[2] = {0}, min_arr[2] = {0};
    if (!sb_json_get_u64(loc->buf, st_s, st_e, "bytes", &v)) return false;
    out->style_bytes = (uint32_t)v;
    if (!sb_json_get_u64(loc->buf, st_s, st_e, "font_family", &v)) return false;
    out->off_font_family = (uint32_t)v;
    if (!sb_json_get_u64(loc->buf, st_s, st_e, "font_size", &v)) return false;
    out->off_font_size = (uint32_t)v;
    if (!sb_json_get_u64(loc->buf, st_s, st_e, "font_weight", &v)) return false;
    out->off_font_weight = (uint32_t)v;
    if (!sb_json_get_u64(loc->buf, st_s, st_e, "flex_grow", &v)) return false;
    out->off_flex_grow = (uint32_t)v;
    if (!sb_json_get_u64_arr(loc->buf, st_s, st_e, "size", sz_arr, 2)) return false;
    out->off_size0 = (uint32_t)sz_arr[0];
    if (!sb_json_get_u64_arr(loc->buf, st_s, st_e, "min_size", min_arr, 2)) return false;
    out->off_min_size0 = (uint32_t)min_arr[0];

    /* 2. Shared anchors from locators.json */
    uint32_t get_scale = 0, is_compact = 0;
    uint32_t header_producer = 0, msg_body_func = 0, member_row_func = 0;
    uint32_t composer_field = 0, voice_name_site = 0, friend_row_site = 0;

    if (!sb_loc_get_ok(loc, "header::name_style", &ok_s, &ok_e)) return false;
    if (!sb_json_get_u64(loc->buf, ok_s, ok_e, "typography", &v) || !sf_va_to_rva(loc, mod, v, &out->typo1_wrap)) return false;
    size_t sc_s = 0, sc_e = 0, inl_s = 0, inl_e = 0;
    if (!sb_json_find_field(loc->buf, ok_s, ok_e, "scale", &sc_s, &sc_e)) return false;
    if (!sb_json_find_field(loc->buf, sc_s, sc_e, "Inline", &inl_s, &inl_e)) return false;
    if (!sb_json_get_u64(loc->buf, inl_s, inl_e, "read", &v) || !sf_va_to_rva(loc, mod, v, &get_scale)) return false;
    if (!sb_json_get_u64(loc->buf, inl_s, inl_e, "skip_second", &v) || !sf_va_to_rva(loc, mod, v, &is_compact)) return false;

    if (!sb_loc_get_ok(loc, "header::message_header", &ok_s, &ok_e)) return false;
    size_t sites_s = 0, sites_e = 0;
    if (!sb_json_find_field(loc->buf, ok_s, ok_e, "sites", &sites_s, &sites_e)) return false;
    size_t p = sb_json_skip_ws(loc->buf, sites_s, sites_e);
    if (p >= sites_e || loc->buf[p] != '[') return false;
    size_t first_obj_s = sb_json_skip_ws(loc->buf, p + 1u, sites_e);
    size_t first_obj_e = sb_json_skip_value(loc->buf, first_obj_s, sites_e);
    if (!sb_json_get_u64(loc->buf, first_obj_s, first_obj_e, "producer", &v) ||
        !sf_va_to_rva(loc, mod, v, &header_producer)) return false;

    if (!sb_loc_get_rva(loc, mod, "message::message_body", "func", &msg_body_func)) return false;
    if (!sb_loc_get_rva(loc, mod, "rows::member_row", "func", &member_row_func)) return false;
    if (!sb_loc_get_rva(loc, mod, "gpui::composer_input", "field", &composer_field)) return false;
    if (!sb_loc_get_rva(loc, mod, "role_colors::voice_name", "site", &voice_name_site)) return false;
    if (!sb_loc_get_rva(loc, mod, "profiles::friend_row", "site", &friend_row_site)) return false;

    /* 3. Group 1: Messages & Header names */
    uint32_t typo1_inner = 0;
    if (!sf_is_typo_wrap(mod, out->typo1_wrap, is_compact, get_scale, &typo1_inner)) return false;
    if (!sf_extract_typo_helpers(mod, typo1_inner, get_scale,
                                 &out->node_font_family_1, &out->node_font_size_1, &out->node_font_weight_1)) {
        return false;
    }

    uint32_t hpb = 0, hpe = 0;
    if (!sb_find_func(mod, header_producer, &hpb, &hpe)) return false;
    {
        SbCall calls[128];
        size_t n = sb_list_calls(mod, hpb, hpe, calls, 128, false);
        for (size_t i = 0; i < n; i++) {
            if (sf_follow_thunk(mod, calls[i].target_rva) == out->typo1_wrap) {
                out->header_name_ret = calls[i].site_rva + 5u;
                break;
            }
        }
    }
    if (out->header_name_ret == 0) return false;

    if (!sf_find_single_small_caller(mod, msg_body_func, 0x200u, &out->msg_body_wrapper)) return false;

    /* 4. Group 2: Member list & Activity cards */
    uint32_t mrb = 0, mre = 0;
    if (!sb_find_func(mod, member_row_func, &mrb, &mre)) return false;
    {
        SbCall calls[128];
        size_t n = sb_list_calls(mod, mrb, mre, calls, 128, false);
        for (size_t i = 0; i < n; i++) {
            uint32_t tgt = sf_follow_thunk(mod, calls[i].target_rva);
            if (sf_is_typo_inner(mod, tgt, get_scale)) {
                out->typo2_inner = tgt;
                out->member_name_ret = calls[i].site_rva + 5u;
                break;
            }
        }
        if (out->typo2_inner == 0 || out->member_name_ret == 0) return false;
        if (!sf_extract_typo_helpers(mod, out->typo2_inner, get_scale,
                                     &out->node_font_family_2, NULL, &out->node_font_weight_2)) {
            return false;
        }
        /* Optional gradient member name wrapper inside member_row_func */
        for (size_t i = 0; i < n; i++) {
            uint32_t tgt = sf_follow_thunk(mod, calls[i].target_rva);
            uint32_t tb = 0, te = 0;
            if (sb_find_func(mod, tgt, &tb, &te) && (te - tb) >= 0x300u && (te - tb) <= 0x600u) {
                if (sf_fn_calls_thunk(mod, tb, te, out->typo2_inner)) {
                    /* Look for direct call site to typo2_inner inside that gradient helper */
                    SbCall gcalls[64];
                    size_t gn = sb_list_calls(mod, tb, te, gcalls, 64, false);
                    for (size_t j = 0; j < gn; j++) {
                        if (sf_follow_thunk(mod, gcalls[j].target_rva) == out->typo2_inner) {
                            out->member_name_ret_grad = gcalls[j].site_rva + 5u;
                            break;
                        }
                    }
                    if (out->member_name_ret_grad != 0) break;
                }
            }
        }
    }

    /* Find typo2_wrap: unique tiny wrapper calling typo2_inner + is_compact */
    {
        uint32_t t_va = mod->text.va, t_sz = sb_sec_scan_size(mod, &mod->text);
        const uint8_t* t_ptr = sb_rva_ptr(mod, t_va, t_sz);
        if (!t_ptr || t_sz < 5u) return false;
        const uint8_t* p_cur = t_ptr;
        const uint8_t* stop = t_ptr + t_sz - 4u;
        while (p_cur < stop) {
            const uint8_t* hit = (const uint8_t*)memchr(p_cur, 0xE8, (size_t)(stop - p_cur));
            if (!hit) break;
            uint32_t site = t_va + (uint32_t)(hit - t_ptr);
            int32_t rel = 0;
            memcpy(&rel, hit + 1, 4);
            int64_t tgt64 = (int64_t)site + 5LL + (int64_t)rel;
            if (tgt64 > 0 && tgt64 < (int64_t)mod->size_of_image) {
                uint32_t tgt = (uint32_t)tgt64;
                if (tgt == out->typo2_inner || (sb_in_text(mod, tgt) && sf_follow_thunk(mod, tgt) == out->typo2_inner)) {
                    uint32_t fb = 0, fe = 0, dummy = 0;
                    if (sb_find_func(mod, site, &fb, &fe) &&
                        sf_is_typo_wrap(mod, fb, is_compact, get_scale, &dummy)) {
                        out->typo2_wrap = fb;
                        break;
                    }
                }
            }
            p_cur = hit + 1u;
        }
        if (out->typo2_wrap == 0) return false;
    }

    /* Activity card names via "member-activity-name-" */
    {
        uint32_t act_rvas[8] = {0};
        size_t n_act = sb_find_str_rdata(mod, "member-activity-name-", act_rvas, 8);
        if (n_act == 0) return false;
        SbXref xrefs[16];
        size_t nx = sb_find_lea_xrefs(mod, act_rvas, n_act, xrefs, 16);
        if (nx == 0) return false;
        uint32_t afb = 0, afe = 0, asite = 0;
        for (size_t i = 0; i < nx; i++) {
            if (xrefs[i].fn_beg != 0 && xrefs[i].fn_end > xrefs[i].fn_beg &&
                (xrefs[i].fn_end - xrefs[i].fn_beg) >= 0x1000u) {
                afb = xrefs[i].fn_beg;
                afe = xrefs[i].fn_end;
                asite = xrefs[i].site_rva;
                break;
            }
        }
        if (afb == 0 || asite <= afb) return false;

        SbCall calls[512];
        size_t n = sb_list_calls(mod, afb, asite, calls, 512, false);
        for (size_t i = 0; i < n; i++) {
            if (sf_follow_thunk(mod, calls[i].target_rva) == out->typo2_wrap) {
                out->activity_name_ret = calls[i].site_rva + 5u;
            }
        }
        if (out->activity_name_ret == 0) return false;

        /* Optional gradient activity name wrapper right after asite */
        uint32_t after_end = asite + 0x180u;
        if (after_end > afe) after_end = afe;
        SbCall acalls[32];
        size_t an = sb_list_calls(mod, asite, after_end, acalls, 32, false);
        for (size_t i = 0; i < an; i++) {
            uint32_t tgt = sf_follow_thunk(mod, acalls[i].target_rva);
            uint32_t tb = 0, te = 0;
            if (sb_find_func(mod, tgt, &tb, &te) && (te - tb) >= 0x300u && (te - tb) <= 0x600u) {
                if (sf_fn_calls_thunk(mod, tb, te, out->typo2_inner)) {
                    SbCall gcalls[64];
                    size_t gn = sb_list_calls(mod, tb, te, gcalls, 64, false);
                    for (size_t j = 0; j < gn; j++) {
                        if (sf_follow_thunk(mod, gcalls[j].target_rva) == out->typo2_inner) {
                            out->activity_name_ret_grad = gcalls[j].site_rva + 5u;
                            break;
                        }
                    }
                    if (out->activity_name_ret_grad != 0) break;
                }
            }
        }
    }

    /* 5. Group 3: Reply bar username via "reply-name" */
    {
        uint32_t rn_rvas[8] = {0};
        size_t n_rn = sb_find_str_rdata(mod, "reply-name", rn_rvas, 8);
        if (n_rn == 0) return false;
        SbXref xrefs[32];
        size_t nx = sb_find_lea_xrefs(mod, rn_rvas, n_rn, xrefs, 32);
        for (size_t i = 0; i < nx && out->typo3_wrap == 0; i++) {
            if (xrefs[i].fn_beg == 0 || xrefs[i].fn_end <= xrefs[i].site_rva) continue;
            uint32_t scan_end = xrefs[i].site_rva + 0x120u;
            if (scan_end > xrefs[i].fn_end) scan_end = xrefs[i].fn_end;
            SbCall calls[32];
            size_t nc = sb_list_calls(mod, xrefs[i].site_rva, scan_end, calls, 32, false);
            for (size_t j = 0; j < nc; j++) {
                uint32_t tgt = sf_follow_thunk(mod, calls[j].target_rva);
                uint32_t t3_inner = 0;
                if (sf_is_typo_wrap(mod, tgt, is_compact, get_scale, &t3_inner)) {
                    uint32_t ff3 = 0, fw3 = 0;
                    if (sf_extract_typo_helpers(mod, t3_inner, get_scale, &ff3, NULL, &fw3)) {
                        out->typo3_wrap = tgt;
                        out->reply_bar_name_ret = calls[j].site_rva + 5u;
                        out->node_font_family_3 = ff3;
                        out->node_font_weight_3 = fw3;
                        break;
                    }
                }
            }
        }
        if (out->typo3_wrap == 0 || out->reply_bar_name_ret == 0) return false;
    }

    /* 6. Group 4: Composer wrapper */
    if (!sf_find_single_small_caller(mod, composer_field, 0x100u, &out->composer_wrapper)) return false;

    /* 7. Group 5: Voice channel usernames (Mana + optional Leyline) */
    uint32_t vfb = 0, vfe = 0;
    if (!sb_find_func(mod, voice_name_site, &vfb, &vfe)) return false;
    {
        uint32_t scan_beg = (voice_name_site > vfb + 0x120u) ? (voice_name_site - 0x120u) : vfb;
        SbCall calls[32];
        size_t nc = sb_list_calls(mod, scan_beg, voice_name_site, calls, 32, false);
        for (size_t ri = nc; ri > 0; ri--) {
            SbCall c = calls[ri - 1u];
            uint32_t tgt = sf_follow_thunk(mod, c.target_rva);
            uint32_t tb = 0, te = 0;
            if (!sb_find_func(mod, tgt, &tb, &te)) continue;
            uint32_t tsz = te - tb;
            if (tsz < 0x180u || tsz > 0x400u) continue;
            if (!sf_fn_calls_thunk(mod, tb, te, out->gpui_div_style_mut)) continue;
            if (sf_count_calls_to(mod, tb, te, get_scale) < 2u) continue;

            out->div_typography = tgt;
            out->vu_name_typo_ret = c.site_rva + 5u;
            break;
        }
        if (out->div_typography == 0 || out->vu_name_typo_ret == 0) return false;

        /* Extract Div::font_family: call immediately before first get_scale in div_typography */
        uint32_t dtb = 0, dte = 0;
        if (!sb_find_func(mod, out->div_typography, &dtb, &dte)) return false;
        SbCall dcalls[48];
        size_t dn = sb_list_calls(mod, dtb, dte, dcalls, 48, false);
        for (size_t i = 1; i < dn; i++) {
            if (sf_follow_thunk(mod, dcalls[i].target_rva) == get_scale) {
                uint32_t cand = sf_follow_thunk(mod, dcalls[i - 1u].target_rva);
                uint32_t cb = 0, ce = 0;
                if (sb_find_func(mod, cand, &cb, &ce) &&
                    sf_fn_calls_thunk(mod, cb, ce, out->gpui_div_style_mut)) {
                    out->div_font_family = cand;
                    break;
                }
            }
        }
        if (out->div_font_family == 0) return false;
    }

    /* Optional Leyline voice usernames via "vu-name" */
    {
        uint32_t vu_rvas[8] = {0};
        size_t n_vu = sb_find_str_rdata(mod, "vu-name", vu_rvas, 8);
        if (n_vu > 0) {
            SbXref xrefs[32];
            size_t nx = sb_find_lea_xrefs(mod, vu_rvas, n_vu, xrefs, 32);
            for (size_t i = 0; i < nx; i++) {
                uint32_t lfb = xrefs[i].fn_beg, lfe = xrefs[i].fn_end;
                if (lfb == 0 || lfb == vfb || (lfe - lfb) < 0x1000u) continue;
                uint32_t scan_end = xrefs[i].site_rva + 0x100u;
                if (scan_end > lfe) scan_end = lfe;
                SbCall lcalls[32];
                size_t ln = sb_list_calls(mod, xrefs[i].site_rva, scan_end, lcalls, 32, false);
                for (size_t j = 0; j < ln; j++) {
                    uint32_t tgt = sf_follow_thunk(mod, lcalls[j].target_rva);
                    if (!sf_is_typo_inner(mod, tgt, get_scale)) continue;
                    if (out->typo4_inner == 0) {
                        uint32_t ff4 = 0, fw4 = 0;
                        if (sf_extract_typo_helpers(mod, tgt, get_scale, &ff4, NULL, &fw4)) {
                            out->typo4_inner = tgt;
                            out->node_font_family_4 = ff4;
                            out->node_font_weight_4 = fw4;
                            out->vu_leyline_ret_1 = lcalls[j].site_rva + 5u;
                        }
                    } else if (tgt == out->typo4_inner) {
                        uint32_t ret = lcalls[j].site_rva + 5u;
                        if (ret != out->vu_leyline_ret_1 && out->vu_leyline_ret_2 == 0) {
                            out->vu_leyline_ret_2 = ret;
                        }
                    }
                    break;
                }
            }
        }
    }

    /* 8. Group 6: Friends list usernames (ManaText::new) */
    {
        uint32_t ffb = 0, ffe = 0;
        if (!sb_find_func(mod, friend_row_site, &ffb, &ffe)) return false;
        uint32_t scan_beg = (friend_row_site > ffb + 0x80u) ? (friend_row_site - 0x80u) : ffb;
        SbCall calls[32];
        size_t nc = sb_list_calls(mod, scan_beg, friend_row_site, calls, 32, false);
        uint32_t mt_site = 0;
        for (size_t ri = nc; ri > 0 && out->mana_text_new == 0; ri--) {
            uint32_t helper = sf_follow_thunk(mod, calls[ri - 1u].target_rva);
            uint32_t hfb = 0, hfe = 0;
            if (!sb_find_func(mod, helper, &hfb, &hfe)) continue;
            SbCall hcalls[64];
            size_t hn = sb_list_calls(mod, hfb, hfe, hcalls, 64, false);
            for (size_t j = 0; j < hn; j++) {
                uint32_t tgt = sf_follow_thunk(mod, hcalls[j].target_rva);
                if (sf_is_mana_text_new(mod, tgt, out->style_bytes)) {
                    out->mana_text_new = tgt;
                    out->friend_text_ret_1 = hcalls[j].site_rva + 5u;
                    mt_site = hcalls[j].site_rva;
                    break;
                }
            }
        }
        if (out->mana_text_new == 0 || out->friend_text_ret_1 == 0 || mt_site == 0) return false;

        /* Find second return site via shared panic::Location loaded into r9 (4C 8D 0D disp32) */
        uint32_t loc_beg = (mt_site > 0x20u) ? (mt_site - 0x20u) : mt_site;
        uint32_t loc_span = mt_site - loc_beg;
        const uint8_t* lbuf = sb_rva_ptr(mod, loc_beg, loc_span);
        uint32_t loc_rva = 0;
        if (lbuf) {
            for (uint32_t i = loc_span; i >= 7u; i--) {
                uint32_t idx = i - 7u;
                if (lbuf[idx] == 0x4C && lbuf[idx + 1u] == 0x8D && lbuf[idx + 2u] == 0x0D) {
                    int32_t disp = 0;
                    memcpy(&disp, lbuf + idx + 3u, 4);
                    int64_t tgt64 = (int64_t)(loc_beg + idx) + 7LL + (int64_t)disp;
                    if (tgt64 > 0 && tgt64 < (int64_t)mod->size_of_image && sb_in_rdata(mod, (uint32_t)tgt64)) {
                        loc_rva = (uint32_t)tgt64;
                        break;
                    }
                }
            }
        }
        if (loc_rva != 0) {
            SbXref xrefs[16];
            size_t nx = sb_find_lea_xrefs(mod, &loc_rva, 1, xrefs, 16);
            for (size_t i = 0; i < nx && out->friend_text_ret_2 == 0; i++) {
                uint32_t send = xrefs[i].site_rva + 0x20u;
                if (xrefs[i].fn_end > 0 && send > xrefs[i].fn_end) send = xrefs[i].fn_end;
                SbCall xc[8];
                size_t xn = sb_list_calls(mod, xrefs[i].site_rva, send, xc, 8, false);
                for (size_t j = 0; j < xn; j++) {
                    if (sf_follow_thunk(mod, xc[j].target_rva) == out->mana_text_new) {
                        uint32_t ret = xc[j].site_rva + 5u;
                        if (ret != out->friend_text_ret_1) {
                            out->friend_text_ret_2 = ret;
                            break;
                        }
                    }
                }
            }
        }
    }

    out->ver = SF_SCAN_VER;
    out->tds = mod->timestamp;
    out->img_size = mod->size_of_image;
    return sf_scan_valid(mod, out);
}

static inline int sf_scan_to_json(const SfScan* s, char* buf, size_t cap) {
    if (!s || !buf || cap < 1024u) return 0;
    int n = snprintf(buf, cap,
        "{\"ver\":%u,\"tds\":%u,\"img_size\":%u,"
        "\"mbw\":%u,\"t1w\":%u,\"t2i\":%u,\"t2w\":%u,\"t3w\":%u,\"cmp\":%u,\"dt\":%u,\"mtn\":%u,\"t4i\":%u,"
        "\"ff1\":%u,\"fs1\":%u,\"fw1\":%u,\"ff2\":%u,\"fw2\":%u,\"ff3\":%u,\"fw3\":%u,\"dff\":%u,\"ff4\":%u,\"fw4\":%u,"
        "\"rh\":%u,\"rm\":%u,\"rmg\":%u,\"ra\":%u,\"rag\":%u,\"rr\":%u,\"rv\":%u,\"rv1\":%u,\"rv2\":%u,\"rf1\":%u,\"rf2\":%u,"
        "\"gcl\":%u,\"gdn\":%u,\"gfc\":%u,\"gsm\":%u,\"gia\":%u,\"gpa\":%u,"
        "\"dsz\":%u,\"och\":%u,\"stb\":%u,\"off\":%u,\"ofs\":%u,\"ofw\":%u,\"ofg\":%u,\"os0\":%u,\"om0\":%u}",
        s->ver, s->tds, s->img_size,
        s->msg_body_wrapper, s->typo1_wrap, s->typo2_inner, s->typo2_wrap, s->typo3_wrap,
        s->composer_wrapper, s->div_typography, s->mana_text_new, s->typo4_inner,
        s->node_font_family_1, s->node_font_size_1, s->node_font_weight_1,
        s->node_font_family_2, s->node_font_weight_2,
        s->node_font_family_3, s->node_font_weight_3,
        s->div_font_family, s->node_font_family_4, s->node_font_weight_4,
        s->header_name_ret, s->member_name_ret, s->member_name_ret_grad,
        s->activity_name_ret, s->activity_name_ret_grad, s->reply_bar_name_ret,
        s->vu_name_typo_ret, s->vu_leyline_ret_1, s->vu_leyline_ret_2,
        s->friend_text_ret_1, s->friend_text_ret_2,
        s->gpui_caller_loc, s->gpui_div_new, s->gpui_div_flex_col,
        s->gpui_div_style_mut, s->gpui_div_into_any, s->gpui_div_push_any,
        s->div_size, s->off_div_children, s->style_bytes,
        s->off_font_family, s->off_font_size, s->off_font_weight,
        s->off_flex_grow, s->off_size0, s->off_min_size0);
    return (n > 0 && (size_t)n < cap) ? n : 0;
}

static inline bool sf_scan_from_json(const char* s, size_t len, const SbModule* mod, SfScan* out) {
    memset(out, 0, sizeof(*out));
    if (!s || len == 0 || !mod) return false;
    uint64_t v = 0;
    #define SF_J(k, field) do { if (!sb_json_get_u64(s, 0, len, (k), &v)) return false; out->field = (uint32_t)v; } while (0)
    SF_J("ver", ver); SF_J("tds", tds); SF_J("img_size", img_size);
    SF_J("mbw", msg_body_wrapper); SF_J("t1w", typo1_wrap); SF_J("t2i", typo2_inner);
    SF_J("t2w", typo2_wrap); SF_J("t3w", typo3_wrap); SF_J("cmp", composer_wrapper);
    SF_J("dt", div_typography); SF_J("mtn", mana_text_new); SF_J("t4i", typo4_inner);
    SF_J("ff1", node_font_family_1); SF_J("fs1", node_font_size_1); SF_J("fw1", node_font_weight_1);
    SF_J("ff2", node_font_family_2); SF_J("fw2", node_font_weight_2);
    SF_J("ff3", node_font_family_3); SF_J("fw3", node_font_weight_3);
    SF_J("dff", div_font_family); SF_J("ff4", node_font_family_4); SF_J("fw4", node_font_weight_4);
    SF_J("rh", header_name_ret); SF_J("rm", member_name_ret); SF_J("rmg", member_name_ret_grad);
    SF_J("ra", activity_name_ret); SF_J("rag", activity_name_ret_grad); SF_J("rr", reply_bar_name_ret);
    SF_J("rv", vu_name_typo_ret); SF_J("rv1", vu_leyline_ret_1); SF_J("rv2", vu_leyline_ret_2);
    SF_J("rf1", friend_text_ret_1); SF_J("rf2", friend_text_ret_2);
    SF_J("gcl", gpui_caller_loc); SF_J("gdn", gpui_div_new); SF_J("gfc", gpui_div_flex_col);
    SF_J("gsm", gpui_div_style_mut); SF_J("gia", gpui_div_into_any); SF_J("gpa", gpui_div_push_any);
    SF_J("dsz", div_size); SF_J("och", off_div_children); SF_J("stb", style_bytes);
    SF_J("off", off_font_family); SF_J("ofs", off_font_size); SF_J("ofw", off_font_weight);
    SF_J("ofg", off_flex_grow); SF_J("os0", off_size0); SF_J("om0", off_min_size0);
    #undef SF_J
    return sf_scan_valid(mod, out);
}

#endif /* SF_SCAN_H */
