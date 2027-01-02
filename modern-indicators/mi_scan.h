#ifndef MI_SCAN_H
#define MI_SCAN_H

#include "sb_scan.h"

#define MI_SCAN_VER 3u

typedef struct MiScanResult {
    uint32_t ver;
    uint32_t tds;
    uint32_t img_size;

    uint32_t ch_func;
    uint32_t ch_fn_beg;
    uint32_t ch_fn_end;
    uint32_t dm_func;
    uint32_t vu_func;
    uint32_t svg_into_any;
    uint32_t svg_core;
    uint32_t div_req_layout;
    uint32_t li_render;
    uint32_t el_bg;
    uint32_t li_is_hovered;
    uint32_t unread_pill;
    uint32_t up_helper_beg;
    uint32_t up_helper_end;
    uint32_t ley_ch_func;
    uint32_t ley_ch_beg;
    uint32_t ley_ch_end;
    uint32_t ley_row_style;
    uint32_t ley_unread_pill;
    uint32_t ley_ch_icon;
    uint32_t ley_up_alt_beg;
    uint32_t ley_up_alt_end;
    uint32_t ley_el_new;
    uint32_t ley_el_style_mut;
    uint32_t ley_el_child;
    uint32_t ley_el_make_mut;
    uint32_t ley_el_set_hover;
    uint32_t ley_vu_row;
    uint32_t ley_vu_collapsed;
    uint32_t ley_vu_hangout;
    uint32_t ley_vu_audience;
    uint32_t ley_vis_row;

    uint32_t svg_path_off;
    uint32_t drawable_div_off;
    uint32_t listitem_id_off;
    uint32_t vu_ch_id_off;
    uint32_t dm_ch_id_off;
    uint32_t dm_selected_off;
    uint32_t ch_id_off;
    uint32_t ch_mention_off;
    uint32_t ch_type_off;
    uint32_t ch_unread_off;
    uint32_t ch_muted_off;
    uint32_t ch_ctx_off;
    uint32_t ch_selected_off;
    uint32_t ley_ch_id_off;
    uint32_t ley_ch_mention_off;
    uint32_t ley_ch_type_off;
    uint32_t ley_ch_unread_off;
    uint32_t ley_ch_muted_off;
    uint32_t ley_ch_selected_off;
    uint32_t ley_ch_connected_off;
} MiScanResult;

static inline bool mi_scan_resolve_svg_path_off(const SbModule* mod, uint32_t svg_path_fn, uint32_t* out_off) {
    if (!svg_path_fn || !out_off) return false;
    uint32_t end = svg_path_fn + 0x90u;
    const uint8_t* b = sb_rva_ptr(mod, svg_path_fn, end - svg_path_fn);
    if (!b) return false;
    uint32_t span = end - svg_path_fn;
    for (uint32_t i = 0; i + 7u <= span; i++) {
        if (b[i] == 0x48 && b[i + 1] == 0x8D && b[i + 2] == 0x88) {
            uint32_t disp = 0;
            memcpy(&disp, b + i + 3, 4);
            if (disp >= 0x100u && disp <= 0x2000u) {
                for (uint32_t j = i + 7u; j + 7u <= span && j <= i + 23u; j++) {
                    if (b[j] == 0x0F && b[j + 1] == 0xB6 && b[j + 2] == 0x80) {
                        uint32_t disp2 = 0;
                        memcpy(&disp2, b + j + 3, 4);
                        if (disp2 == disp) {
                            *out_off = disp;
                            return true;
                        }
                    }
                }
            }
        }
    }
    return false;
}

static inline bool mi_scan_resolve(const SbModule* mod, const SbLocators* loc,
                                   uint32_t style_bg_off, MiScanResult* out) {
    if (!mod || !loc || !out) return false;
    memset(out, 0, sizeof(*out));
    out->ver = MI_SCAN_VER;
    out->tds = mod->timestamp;
    out->img_size = mod->size_of_image;

    /* Verified defaults for non-critical struct offsets */
    out->svg_path_off = 0x550u;
    out->drawable_div_off = 0x88u;
    out->listitem_id_off = 0xE8u;
    out->vu_ch_id_off = 0x90u;
    out->dm_ch_id_off = 0x58u;
    out->dm_selected_off = 0x218u;
    out->ch_id_off = 0xD8u;
    out->ch_mention_off = 0xE8u;
    out->ch_type_off = 0xFCu;
    out->ch_unread_off = 0xFFu;
    out->ch_muted_off = 0x103u;
    out->ch_ctx_off = 0x1C8u;
    out->ch_selected_off = 0x1D0u;
    out->ley_ch_id_off = 0xD8u;
    out->ley_ch_mention_off = 0xF8u;
    out->ley_ch_type_off = 0xFCu;
    out->ley_ch_unread_off = 0x102u;
    out->ley_ch_muted_off = 0x104u;
    out->ley_ch_selected_off = 0x106u;
    out->ley_ch_connected_off = 0x10Fu;

    /* --- A. From locators.json --- */
    uint32_t div_new_rva = 0, div_style_mut_rva = 0, div_into_any_rva = 0, svg_path_fn = 0;
    sb_loc_get_rva(loc, mod, "locate::gpui::gpui", "div_new", &div_new_rva);
    sb_loc_get_rva(loc, mod, "locate::gpui::gpui", "div_style_mut", &div_style_mut_rva);
    sb_loc_get_rva(loc, mod, "locate::gpui::gpui", "div_into_any", &div_into_any_rva);

    if (sb_loc_get_rva(loc, mod, "channel::channel_row", "func", &out->ch_func)) {
        sb_find_func(mod, out->ch_func, &out->ch_fn_beg, &out->ch_fn_end);
        if (!out->ch_fn_beg) {
            out->ch_fn_beg = out->ch_func;
            out->ch_fn_end = out->ch_func + 0x6500u;
        }
    }

    uint32_t dm_beg = 0, dm_end = 0;
    if (sb_loc_get_rva(loc, mod, "rows::dm_row", "func", &out->dm_func)) {
        sb_find_func(mod, out->dm_func, &dm_beg, &dm_end);
        if (!dm_beg) {
            dm_beg = out->dm_func;
            dm_end = out->dm_func + 0x5000u;
        }
    }

    if (sb_loc_get_rva(loc, mod, "svg::svg_builders", "into_any", &out->svg_into_any)) {
        uint32_t s_beg = 0, s_end = 0;
        if (!sb_find_func(mod, out->svg_into_any, &s_beg, &s_end)) {
            s_beg = out->svg_into_any;
            s_end = out->svg_into_any + 0x60u;
        }
        SbCall scalls[8];
        size_t nsc = sb_list_calls(mod, s_beg, s_end, scalls, 8, false);
        if (nsc >= 2) {
            out->svg_core = sb_follow_jmp(mod, scalls[1].target_rva);
        }
    }

    if (sb_loc_get_rva(loc, mod, "svg::svg_builders", "path", &svg_path_fn)) {
        uint32_t off = 0;
        if (mi_scan_resolve_svg_path_off(mod, svg_path_fn, &off)) {
            out->svg_path_off = off;
        }
    }

    if (div_into_any_rva) {
        uint32_t d_entry = sb_follow_jmp(mod, div_into_any_rva);
        uint32_t d_beg = 0, d_end = 0;
        if (!sb_find_func(mod, d_entry, &d_beg, &d_end)) {
            d_beg = d_entry;
            d_end = d_entry + 0x100u;
        }
        static const uint8_t pat_vt[]  = { 0x48, 0x8D, 0x05, 0, 0, 0, 0, 0x48, 0x89, 0x46, 0x10 };
        static const uint8_t mask_vt[] = { 1,    1,    1,    0, 0, 0, 0, 1,    1,    1,    1    };
        uint32_t hit = 0;
        if (sb_find_pattern(mod, d_beg, d_end, pat_vt, mask_vt, sizeof(pat_vt), &hit)) {
            int32_t disp = 0;
            if (sb_read_i32(mod, hit + 3u, &disp)) {
                uint32_t vt_rva = (uint32_t)((int64_t)hit + 7LL + (int64_t)disp);
                if (sb_in_rdata(mod, vt_rva)) {
                    uint32_t vt3 = 0, vt4 = 0;
                    if (sb_read_vtable_rva(mod, vt_rva, 3, &vt3)) {
                        uint32_t off_hit = 0;
                        static const uint8_t pat_d[]  = { 0x48, 0x8D, 0x81 };
                        if (sb_find_pattern(mod, vt3, vt3 + 0x20u, pat_d, NULL, sizeof(pat_d), &off_hit)) {
                            uint32_t disp_d = 0;
                            if (sb_read_u32(mod, off_hit + 3u, &disp_d) && disp_d >= 0x10u && disp_d <= 0x400u) {
                                out->drawable_div_off = disp_d;
                            }
                        }
                    }
                    if (sb_read_vtable_rva(mod, vt_rva, 4, &vt4)) {
                        out->div_req_layout = sb_follow_jmp(mod, vt4);
                    }
                }
            }
        }
    }

    /* --- B. Single .rdata search + Pass 1 LEA xrefs over .text --- */
    uint32_t sc_rvas[8] = {0};
    uint32_t vu_rvas_raw[8] = {0}, vu_rvas[8] = {0};
    uint32_t li_rvas[4] = {0};
    uint32_t vis_rvas[4] = {0};
    uint32_t aud_rvas[4] = {0};
    uint32_t col_rvas[4] = {0};
    size_t n_sc = sb_find_str_rdata(mod, "sidebar-channel", sc_rvas, 8);
    size_t n_vu_raw = sb_find_str_rdata(mod, "voice-user-name", vu_rvas_raw, 8);
    size_t n_vu = 0;
    for (size_t i = 0; i < n_vu_raw; i++) {
        uint8_t next_b = 0;
        if (sb_read_u8(mod, vu_rvas_raw[i] + 15u, &next_b) && next_b == '-') continue;
        vu_rvas[n_vu++] = vu_rvas_raw[i];
    }
    size_t n_li  = sb_find_str_rdata(mod, "leyline::hosted::list_item::ListItem", li_rvas, 4);
    size_t n_vis = sb_find_str_rdata(mod, "INVITE_TO_VOICE_SUGGESTIONS", vis_rvas, 4);
    size_t n_aud = sb_find_str_rdata(mod, "voice-audience", aud_rvas, 4);
    size_t n_col = sb_find_str_rdata(mod, "vu-collapsed-avatar", col_rvas, 4);

    uint32_t lea_tgts[32];
    size_t n_lea_tgts = 0;
    for (size_t i = 0; i < n_sc  && n_lea_tgts < 32; i++) lea_tgts[n_lea_tgts++] = sc_rvas[i];
    for (size_t i = 0; i < n_vu  && n_lea_tgts < 32; i++) lea_tgts[n_lea_tgts++] = vu_rvas[i];
    for (size_t i = 0; i < n_li  && n_lea_tgts < 32; i++) lea_tgts[n_lea_tgts++] = li_rvas[i];
    for (size_t i = 0; i < n_vis && n_lea_tgts < 32; i++) lea_tgts[n_lea_tgts++] = vis_rvas[i];
    for (size_t i = 0; i < n_aud && n_lea_tgts < 32; i++) lea_tgts[n_lea_tgts++] = aud_rvas[i];
    for (size_t i = 0; i < n_col && n_lea_tgts < 32; i++) lea_tgts[n_lea_tgts++] = col_rvas[i];

    SbXref xrefs[160];
    size_t n_xrefs = sb_find_lea_xrefs(mod, lea_tgts, n_lea_tgts, xrefs, 160);

    uint32_t vu_inner = 0;
    uint32_t aud_inner = 0;
    uint32_t col_inner = 0;
    for (size_t i = 0; i < n_xrefs; i++) {
        const SbXref* x = &xrefs[i];
        bool is_sc = false, is_vu = false, is_li = false, is_vis = false, is_aud = false, is_col = false;
        for (size_t k = 0; k < n_sc; k++) if (sc_rvas[k] == x->target_rva) { is_sc = true; break; }
        if (!is_sc) for (size_t k = 0; k < n_vu; k++) if (vu_rvas[k] == x->target_rva) { is_vu = true; break; }
        if (!is_sc && !is_vu) for (size_t k = 0; k < n_li; k++) if (li_rvas[k] == x->target_rva) { is_li = true; break; }
        if (!is_sc && !is_vu && !is_li) for (size_t k = 0; k < n_vis; k++) if (vis_rvas[k] == x->target_rva) { is_vis = true; break; }
        if (!is_sc && !is_vu && !is_li && !is_vis) for (size_t k = 0; k < n_aud; k++) if (aud_rvas[k] == x->target_rva) { is_aud = true; break; }
        if (!is_sc && !is_vu && !is_li && !is_vis && !is_aud) for (size_t k = 0; k < n_col; k++) if (col_rvas[k] == x->target_rva) { is_col = true; break; }

        if (is_sc && x->fn_beg != 0) {
            if (out->ch_fn_beg && x->site_rva >= out->ch_fn_beg && x->site_rva < out->ch_fn_end) {
                SbCall c[2];
                if (sb_list_calls(mod, x->site_rva, x->site_rva + 32u, c, 2, false) >= 1) {
                    uint32_t id_beg = 0, id_end = 0;
                    uint32_t id_fn = sb_follow_jmp(mod, c[0].target_rva);
                    if (!sb_find_func(mod, id_fn, &id_beg, &id_end)) {
                        id_beg = id_fn;
                        id_end = id_fn + 0x80u;
                    }
                    uint32_t off_hit = 0;
                    static const uint8_t pat_id[] = { 0x48, 0x8D, 0x88 };
                    if (sb_find_pattern(mod, id_beg, id_end, pat_id, NULL, sizeof(pat_id), &off_hit)) {
                        uint32_t disp_id = 0;
                        if (sb_read_u32(mod, off_hit + 3u, &disp_id) && disp_id >= 0x40u && disp_id <= 0x2A0u) {
                            out->listitem_id_off = disp_id;
                        }
                    }
                }
            } else if (!out->ley_ch_func && x->fn_beg != out->ch_fn_beg && (x->fn_end - x->fn_beg) >= 0x800u) {
                out->ley_ch_func = x->fn_beg;
                out->ley_ch_beg = x->fn_beg;
                out->ley_ch_end = x->fn_end;
            }
        } else if (is_vu && !vu_inner && x->fn_beg != 0 && (x->fn_end - x->fn_beg) >= 0x1000u) {
            vu_inner = x->fn_beg;
        } else if (is_vis && !out->ley_vis_row && x->fn_beg != 0 && (x->fn_end - x->fn_beg) >= 0x1000u) {
            out->ley_vis_row = x->fn_beg;
        } else if (is_aud && !aud_inner && x->fn_beg != 0) {
            aud_inner = x->fn_beg;
        } else if (is_col && !col_inner && x->fn_beg != 0) {
            col_inner = x->fn_beg;
        } else if (is_li && !out->li_render && x->site_rva > 0x30u) {
            static const uint8_t pat_len[] = { 0x41, 0xB8, 0x24, 0x00, 0x00, 0x00 };
            if (!sb_find_pattern(mod, x->site_rva + 7u, x->site_rva + 20u, pat_len, NULL, sizeof(pat_len), NULL)) {
                continue;
            }
            static const uint8_t pat_lea[] = { 0x48, 0x8D, 0x05 };
            uint32_t vt_load = 0;
            if (!sb_find_pattern_last(mod, x->site_rva - 0x30u, x->site_rva, pat_lea, NULL, sizeof(pat_lea), &vt_load)) {
                continue;
            }
            int32_t disp = 0;
            if (!sb_read_i32(mod, vt_load + 3u, &disp)) continue;
            uint32_t vt_rva = (uint32_t)((int64_t)vt_load + 7LL + (int64_t)disp);
            if (!sb_in_rdata(mod, vt_rva)) continue;
            uint32_t call_once = 0;
            if (!sb_read_vtable_rva(mod, vt_rva, 3, &call_once)) continue;
            call_once = sb_follow_jmp(mod, call_once);
            uint32_t co_beg = 0, co_end = 0;
            if (!sb_find_func(mod, call_once, &co_beg, &co_end)) {
                co_beg = call_once;
                co_end = call_once + 0x100u;
            }
            static const uint8_t pat_ro[] = { 0x49, 0x89, 0xD8, 0x49, 0x89, 0xF9, 0xE8 };
            uint32_t ro_hit = 0;
            if (sb_find_pattern(mod, co_beg, co_end, pat_ro, NULL, sizeof(pat_ro), &ro_hit)) {
                int32_t rel = 0;
                if (sb_read_i32(mod, ro_hit + 7u, &rel)) {
                    uint32_t tgt = (uint32_t)((int64_t)ro_hit + 11LL + (int64_t)rel);
                    if (sb_in_text(mod, tgt)) out->li_render = sb_follow_jmp(mod, tgt);
                }
            }
        }
    }

    /* --- C. Intra-function resolution --- */
    if (out->li_render) {
        uint32_t lr_beg = 0, lr_end = 0;
        if (sb_find_func(mod, out->li_render, &lr_beg, &lr_end)) {
            SbCall* calls = (SbCall*)malloc(sizeof(SbCall) * 512u);
            if (calls) {
                size_t nc = sb_list_calls(mod, lr_beg, lr_end, calls, 512u, true);
                uint32_t bg10 = style_bg_off + 0x10u;
                uint32_t bg18 = style_bg_off + 0x18u;
                uint8_t pat_bg1[11] = { 0x48, 0xC7, 0x80, 0,0,0,0, 0,0,0,0 };
                uint8_t pat_bg2[7]  = { 0x0F, 0x11, 0x80, 0,0,0,0 };
                memcpy(pat_bg1 + 3, &bg10, 4);
                memcpy(pat_bg2 + 3, &bg18, 4);
                static const uint8_t pat_h1[] = { 0x80, 0x38, 0x02 };
                static const uint8_t pat_h2[] = { 0x81, 0xE1, 0x00, 0x01, 0x00, 0x00 };
                static const uint8_t pat_h3[] = { 0x24, 0x01 };
                for (size_t i = 0; i < nc; i++) {
                    uint32_t cb = 0, ce = 0;
                    if (!sb_find_func(mod, calls[i].target_rva, &cb, &ce)) continue;
                    uint32_t csz = ce - cb;
                    if (!out->el_bg && csz <= 0x200u) {
                        if (sb_find_pattern(mod, cb, ce, pat_bg1, NULL, sizeof(pat_bg1), NULL) &&
                            sb_find_pattern(mod, cb, ce, pat_bg2, NULL, sizeof(pat_bg2), NULL)) {
                            out->el_bg = cb;
                        }
                    }
                    if (!out->li_is_hovered && csz >= 0x40u && csz <= 0x180u) {
                        if (sb_find_pattern(mod, cb, ce, pat_h1, NULL, sizeof(pat_h1), NULL) &&
                            sb_find_pattern(mod, cb, ce, pat_h2, NULL, sizeof(pat_h2), NULL) &&
                            sb_find_pattern(mod, cb, ce, pat_h3, NULL, sizeof(pat_h3), NULL)) {
                            out->li_is_hovered = cb;
                        }
                    }
                    if (out->el_bg && out->li_is_hovered) break;
                }
                free(calls);
            }
        }
    }

    uint32_t pill_h_rva = 0;
    if (out->ch_fn_beg && out->ch_fn_end > out->ch_fn_beg) {
        SbCall* calls = (SbCall*)malloc(sizeof(SbCall) * 512u);
        if (calls) {
            size_t nc = sb_list_calls(mod, out->ch_fn_beg, out->ch_fn_end, calls, 512u, true);
            static const uint8_t pat_up[] = { 0x89, 0xD3, 0x48, 0x89, 0xCE, 0x4C, 0x89, 0xC1 };
            for (size_t i = 0; i < nc; i++) {
                uint32_t cb = 0, ce = 0;
                if (!sb_find_func(mod, calls[i].target_rva, &cb, &ce)) continue;
                uint32_t csz = ce - cb;
                if (csz < 0x180u || csz > 0x600u) continue;
                if (div_new_rva && !sb_fn_calls(mod, cb, ce, div_new_rva)) continue;
                if (div_style_mut_rva && !sb_fn_calls(mod, cb, ce, div_style_mut_rva)) continue;
                if (sb_find_pattern(mod, cb, ce, pat_up, NULL, sizeof(pat_up), NULL)) {
                    out->unread_pill = cb;
                    SbCall after[4];
                    if (sb_list_calls(mod, calls[i].site_rva + 5u, calls[i].site_rva + 0x55u, after, 4, false) >= 2) {
                        pill_h_rva = sb_follow_jmp(mod, after[1].target_rva);
                    }
                    break;
                }
            }
            free(calls);
        }
        static const uint8_t pat_ctx[] = { 0x49, 0x8B, 0x96 };
        static const uint8_t pat_sel[] = { 0x45, 0x8A, 0xA6 };
        uint32_t hit = 0;
        if (sb_find_pattern(mod, out->ch_fn_beg, out->ch_fn_beg + 0x200u, pat_ctx, NULL, sizeof(pat_ctx), &hit)) {
            uint32_t d = 0;
            if (sb_read_u32(mod, hit + 3u, &d) && d >= 0x80u && d <= 0x400u) out->ch_ctx_off = d;
        }
        if (sb_find_pattern(mod, out->ch_fn_beg, out->ch_fn_beg + 0x400u, pat_sel, NULL, sizeof(pat_sel), &hit)) {
            uint32_t d = 0;
            if (sb_read_u32(mod, hit + 3u, &d) && d >= 0x80u && d <= 0x400u) out->ch_selected_off = d;
        }
    }

    if (dm_beg && dm_end > dm_beg) {
        static const uint8_t pat_dmid[] = { 0x48, 0x8B, 0x41 };
        static const uint8_t pat_dmsl[] = { 0x8A, 0x83 };
        uint32_t hit = 0;
        if (sb_find_pattern(mod, dm_beg, dm_beg + 0x180u, pat_dmid, NULL, sizeof(pat_dmid), &hit)) {
            uint8_t d8 = 0;
            if (sb_read_u8(mod, hit + 3u, &d8) && d8 >= 0x20u && d8 <= 0xC0u) out->dm_ch_id_off = d8;
        }
        if (sb_find_pattern(mod, dm_beg, dm_beg + 0x500u, pat_dmsl, NULL, sizeof(pat_dmsl), &hit)) {
            uint32_t d = 0;
            if (sb_read_u32(mod, hit + 2u, &d) && d >= 0x100u && d <= 0x400u) out->dm_selected_off = d;
        }
    }

    if (out->ley_ch_beg && out->ley_ch_end > out->ley_ch_beg) {
        uint32_t h_end = out->ley_ch_beg + 0x140u;
        if (h_end > out->ley_ch_end) h_end = out->ley_ch_end;
        uint32_t hit = 0;
        static const uint8_t p_lid[]  = { 0x48, 0x8B, 0x81 };
        static const uint8_t p_lsel[] = { 0x44, 0x8A, 0x83 };
        static const uint8_t p_ltyp[] = { 0x0F, 0xB7, 0x8B };
        static const uint8_t p_lmut[] = { 0x8A, 0x93 };
        static const uint8_t p_lunr[] = { 0x8A, 0x83 };
        static const uint8_t p_lcon[] = { 0x0F, 0xB6, 0x8B, 0,0,0,0, 0x45, 0x84, 0xF6 };
        static const uint8_t m_lcon[] = { 1,    1,    1,    0,0,0,0, 1,    1,    1    };
        if (sb_find_pattern(mod, out->ley_ch_beg, h_end, p_lid, NULL, sizeof(p_lid), &hit)) {
            uint32_t d = 0;
            if (sb_read_u32(mod, hit + 3u, &d) && d >= 0x40u && d <= 0x300u) out->ley_ch_id_off = d;
        }
        if (sb_find_pattern(mod, out->ley_ch_beg, h_end, p_lsel, NULL, sizeof(p_lsel), &hit)) {
            uint32_t d = 0;
            if (sb_read_u32(mod, hit + 3u, &d) && d >= 0x40u && d <= 0x300u) out->ley_ch_selected_off = d;
        }
        if (sb_find_pattern(mod, out->ley_ch_beg, h_end, p_ltyp, NULL, sizeof(p_ltyp), &hit)) {
            uint32_t d = 0;
            if (sb_read_u32(mod, hit + 3u, &d) && d >= 0x40u && d <= 0x300u) {
                out->ley_ch_type_off = d;
                out->ley_ch_mention_off = d - 4u;
            }
        }
        if (sb_find_pattern(mod, out->ley_ch_beg, h_end, p_lmut, NULL, sizeof(p_lmut), &hit)) {
            uint32_t d = 0;
            if (sb_read_u32(mod, hit + 2u, &d) && d >= 0x40u && d <= 0x300u) out->ley_ch_muted_off = d;
        }
        static const uint8_t p_and_cmp[] = { 0x20, 0xC8, 0x3C, 0x01 };
        uint32_t un_scan = out->ley_ch_beg;
        while (un_scan + 6u < h_end) {
            if (!sb_find_pattern(mod, un_scan, h_end, p_lunr, NULL, sizeof(p_lunr), &hit)) break;
            uint32_t d = 0;
            if (sb_read_u32(mod, hit + 2u, &d) && d >= 0x40u && d <= 0x300u) {
                if (sb_find_pattern(mod, hit + 6u, hit + 40u, p_and_cmp, NULL, sizeof(p_and_cmp), NULL)) {
                    out->ley_ch_unread_off = d;
                    break;
                }
            }
            un_scan = hit + 2u;
        }
        if (sb_find_pattern(mod, out->ley_ch_beg, out->ley_ch_end, p_lcon, m_lcon, sizeof(p_lcon), &hit)) {
            uint32_t d = 0;
            if (sb_read_u32(mod, hit + 3u, &d) && d >= 0x40u && d <= 0x300u) out->ley_ch_connected_off = d;
        }
        /* Confirm ley_ch_mention_off == ley_ch_type_off - 4 appears as DWORD read */
        uint32_t men_cand = out->ley_ch_type_off - 4u;
        uint8_t p_m1[7] = { 0x44, 0x8B, 0x83, 0,0,0,0 };
        uint8_t p_m2[6] = { 0x8B, 0x93, 0,0,0,0 };
        memcpy(p_m1 + 3, &men_cand, 4);
        memcpy(p_m2 + 2, &men_cand, 4);
        if (sb_find_pattern(mod, out->ley_ch_beg, out->ley_ch_end, p_m1, NULL, sizeof(p_m1), NULL) ||
            sb_find_pattern(mod, out->ley_ch_beg, out->ley_ch_end, p_m2, NULL, sizeof(p_m2), NULL)) {
            out->ley_ch_mention_off = men_cand;
        }

        /* Find ley_row_style */
        SbCall* calls = (SbCall*)malloc(sizeof(SbCall) * 256u);
        if (calls) {
            size_t nc = sb_list_calls(mod, out->ley_ch_beg, out->ley_ch_end, calls, 256u, true);
            static const uint8_t prs1[] = { 0x83, 0x3E, 0x01 };
            static const uint8_t prs2[] = { 0x8B, 0x56, 0x04 };
            static const uint8_t prs3[] = { 0x80, 0xF1, 0x01 };
            for (size_t i = 0; i < nc; i++) {
                uint32_t cb = 0, ce = 0;
                if (!sb_find_func(mod, calls[i].target_rva, &cb, &ce)) continue;
                uint32_t csz = ce - cb;
                if (csz < 0x60u || csz > 0x300u) continue;
                if (sb_find_pattern(mod, cb, ce, prs1, NULL, sizeof(prs1), NULL) &&
                    sb_find_pattern(mod, cb, ce, prs2, NULL, sizeof(prs2), NULL) &&
                    sb_find_pattern(mod, cb, ce, prs3, NULL, sizeof(prs3), NULL)) {
                    out->ley_row_style = cb;
                    SbCall rsc[32];
                    size_t nrsc = sb_list_calls(mod, cb, ce, rsc, 32, false);
                    uint32_t first_real = 0, last_real = 0;
                    for (size_t ri = 0; ri < nrsc; ri++) {
                        uint32_t tgt = sb_follow_jmp(mod, rsc[ri].target_rva);
                        uint32_t tb = 0, te = 0;
                        if (sb_find_func(mod, tgt, &tb, &te) && tb == tgt) {
                            if (!first_real) first_real = tgt;
                            last_real = tgt;
                        }
                    }
                    if (first_real) {
                        uint32_t c1b = 0, c1e = 0;
                        sb_find_func(mod, first_real, &c1b, &c1e);
                        SbCall cc[4];
                        size_t ncc = sb_list_calls(mod, c1b, c1e, cc, 4, false);
                        for (size_t ci = 0; ci < ncc; ci++) {
                            uint32_t sm = sb_follow_jmp(mod, cc[ci].target_rva);
                            uint32_t smb = 0, sme = 0;
                            if (!sb_find_func(mod, sm, &smb, &sme) || smb != sm) continue;
                            out->ley_el_style_mut = sm;
                            SbCall mmc[4];
                            size_t nmmc = sb_list_calls(mod, smb, sme, mmc, 4, false);
                            for (size_t mi = 0; mi < nmmc; mi++) {
                                uint32_t mm = sb_follow_jmp(mod, mmc[mi].target_rva);
                                uint32_t mmb = 0, mme = 0;
                                if (sb_find_func(mod, mm, &mmb, &mme) && mmb == mm) {
                                    out->ley_el_make_mut = mm;
                                    break;
                                }
                            }
                            break;
                        }
                    }
                    if (last_real && last_real != first_real) {
                        uint32_t clb = 0, cle = 0;
                        sb_find_func(mod, last_real, &clb, &cle);
                        SbCall lc[4];
                        size_t nlc = sb_list_calls(mod, clb, cle, lc, 4, false);
                        for (size_t li = 0; li < nlc; li++) {
                            uint32_t sub = sb_follow_jmp(mod, lc[li].target_rva);
                            uint32_t sb_ = 0, se_ = 0;
                            if (!sb_find_func(mod, sub, &sb_, &se_) || sb_ != sub) continue;
                            static const uint8_t p_sh[] = { 0x48, 0x89, 0xF1, 0xE8 };
                            uint32_t pos = sb_;
                            while (pos + 8u <= se_) {
                                uint32_t h = 0;
                                if (!sb_find_pattern(mod, pos, se_, p_sh, NULL, sizeof(p_sh), &h)) break;
                                int32_t rel = 0;
                                if (sb_read_i32(mod, h + 4u, &rel)) {
                                    uint32_t tgt = (uint32_t)((int64_t)h + 8LL + (int64_t)rel);
                                    static const uint8_t p_th[]  = { 0x48, 0x83, 0xC1, 0, 0xE9 };
                                    static const uint8_t m_th[]  = { 1,    1,    1,    0, 1    };
                                    if (sb_in_text(mod, tgt) &&
                                        sb_find_pattern(mod, tgt, tgt + 6u, p_th, m_th, sizeof(p_th), NULL)) {
                                        out->ley_el_set_hover = tgt;
                                        break;
                                    }
                                }
                                pos = h + 4u;
                            }
                            if (out->ley_el_set_hover) break;
                        }
                    }
                    break;
                }
            }
            free(calls);
        }

        /* Find ley_unread_pill & ley_el_new */
        static const uint8_t p_lup[] = { 0x89, 0xF1, 0x0F, 0x28, 0xC8, 0xE8 };
        static const uint8_t p_lup_body[] = { 0x0F, 0x28, 0xF1, 0x89, 0xCE, 0xE8 };
        uint32_t lup_pos = out->ley_ch_beg;
        while (lup_pos + 10u <= out->ley_ch_end) {
            uint32_t h = 0;
            if (!sb_find_pattern(mod, lup_pos, out->ley_ch_end, p_lup, NULL, sizeof(p_lup), &h)) break;
            int32_t rel = 0;
            if (sb_read_i32(mod, h + 6u, &rel)) {
                uint32_t tgt = (uint32_t)((int64_t)h + 10LL + (int64_t)rel);
                if (sb_in_text(mod, tgt)) {
                    uint32_t lb = 0, le = 0;
                    if (sb_find_func(mod, tgt, &lb, &le) && lb == tgt) {
                        uint32_t nh = 0;
                        if (sb_find_pattern(mod, lb, (lb + 0x40u < le ? lb + 0x40u : le),
                                            p_lup_body, NULL, sizeof(p_lup_body), &nh)) {
                            int32_t nrel = 0;
                            if (sb_read_i32(mod, nh + 6u, &nrel)) {
                                uint32_t ntgt = (uint32_t)((int64_t)nh + 10LL + (int64_t)nrel);
                                if (sb_in_text(mod, ntgt)) {
                                    out->ley_unread_pill = lb;
                                    out->ley_el_new = sb_follow_jmp(mod, ntgt);
                                    break;
                                }
                            }
                        }
                    }
                }
            }
            lup_pos = h + 6u;
        }

        /* Find ley_ch_icon: callee in ley_ch_func calling ley_el_new with has_opacity==1 branch */
        if (out->ley_el_new) {
            SbCall* icalls = (SbCall*)malloc(sizeof(SbCall) * 256u);
            if (icalls) {
                size_t nic = sb_list_calls(mod, out->ley_ch_beg, out->ley_ch_end, icalls, 256u, true);
                static const uint8_t pat_lci[] = { 0x83, 0xFF, 0x01, 0x75, 0x13 };
                for (size_t i = 0; i < nic; i++) {
                    uint32_t cb = 0, ce = 0;
                    if (!sb_find_func(mod, icalls[i].target_rva, &cb, &ce) || cb != icalls[i].target_rva) continue;
                    uint32_t csz = ce - cb;
                    if (csz < 0x180u || csz > 0x600u) continue;
                    if (!sb_fn_calls(mod, cb, ce, out->ley_el_new)) continue;
                    if (sb_find_pattern(mod, cb, ce, pat_lci, NULL, sizeof(pat_lci), NULL)) {
                        out->ley_ch_icon = cb;
                        break;
                    }
                }
                free(icalls);
            }
        }
    }

    /* --- D. Pass 2 CALL xrefs for vu_inner, unread_pill, ley_unread_pill, ley_ch_func, aud_inner, col_inner --- */
    uint32_t call_tgts[6];
    size_t n_call_tgts = 0;
    if (vu_inner) call_tgts[n_call_tgts++] = vu_inner;
    if (out->unread_pill) call_tgts[n_call_tgts++] = out->unread_pill;
    if (out->ley_unread_pill) call_tgts[n_call_tgts++] = out->ley_unread_pill;
    if (out->ley_ch_func) call_tgts[n_call_tgts++] = out->ley_ch_func;
    if (aud_inner) call_tgts[n_call_tgts++] = aud_inner;
    if (col_inner) call_tgts[n_call_tgts++] = col_inner;

    uint32_t ley_ch_wrapper = 0;
    if (n_call_tgts > 0) {
        SbXref cxrefs[64];
        size_t n_cx = sb_find_call_xrefs(mod, call_tgts, n_call_tgts, cxrefs, 64);
        static const uint8_t pat_vu[] = { 0x83, 0xC1, 0xF9, 0x83, 0xF9, 0x03, 0x0F, 0x87 };
        for (size_t i = 0; i < n_cx; i++) {
            const SbXref* x = &cxrefs[i];
            if (!x->fn_beg) continue;
            if (vu_inner && x->target_rva == vu_inner && !out->vu_func) {
                if (sb_find_pattern(mod, x->fn_beg, x->fn_beg + 0x100u, pat_vu, NULL, sizeof(pat_vu), NULL)) {
                    out->vu_func = x->fn_beg;
                    static const uint8_t pat_vuid[] = { 0x48, 0x8B, 0x98 };
                    uint32_t hit = 0;
                    if (sb_find_pattern(mod, x->fn_beg, x->fn_beg + 0x160u, pat_vuid, NULL, sizeof(pat_vuid), &hit)) {
                        uint32_t d = 0;
                        if (sb_read_u32(mod, hit + 3u, &d) && d >= 0x40u && d <= 0x200u) {
                            out->vu_ch_id_off = d;
                        }
                    }
                }
            } else if (out->unread_pill && x->target_rva == out->unread_pill && !out->up_helper_beg) {
                if (x->fn_beg != out->ch_fn_beg && (!pill_h_rva || sb_fn_calls(mod, x->fn_beg, x->fn_end, pill_h_rva))) {
                    out->up_helper_beg = x->fn_beg;
                    out->up_helper_end = x->fn_end;
                }
            } else if (out->ley_unread_pill && x->target_rva == out->ley_unread_pill && !out->ley_up_alt_beg) {
                if (x->fn_beg != out->ley_ch_beg) {
                    out->ley_up_alt_beg = x->fn_beg;
                    out->ley_up_alt_end = x->fn_end;
                }
            } else if (out->ley_ch_func && x->target_rva == out->ley_ch_func && !ley_ch_wrapper) {
                ley_ch_wrapper = x->fn_beg;
            } else if (aud_inner && x->target_rva == aud_inner && !out->ley_vu_audience) {
                out->ley_vu_audience = x->fn_beg;
            } else if (col_inner && x->target_rva == col_inner && !out->ley_vu_collapsed) {
                out->ley_vu_collapsed = x->fn_beg;
            }
        }
    }

    /* --- E. Pass 3: Resolve ley_sidebar_disp from ley_ch_wrapper, then voice sub-rows via switch table --- */
    if (ley_ch_wrapper) {
        SbXref dxrefs[8];
        size_t n_dx = sb_find_call_xrefs(mod, &ley_ch_wrapper, 1, dxrefs, 8);
        uint32_t disp_beg = 0, disp_end = 0;
        for (size_t i = 0; i < n_dx; i++) {
            if (dxrefs[i].fn_beg && (dxrefs[i].fn_end - dxrefs[i].fn_beg) >= 0x800u) {
                disp_beg = dxrefs[i].fn_beg;
                disp_end = dxrefs[i].fn_end;
                break;
            }
        }
        if (disp_beg && disp_end > disp_beg) {
            /* Extract vu_ch_id_off from `mov rax, [rax+rcx+disp32]` (48 8B 84 08 <disp32>) */
            static const uint8_t pat_chid[] = { 0x48, 0x8B, 0x84, 0x08 };
            uint32_t chid_hit = 0;
            if (sb_find_pattern(mod, disp_beg, (disp_beg + 0x300u < disp_end ? disp_beg + 0x300u : disp_end),
                                pat_chid, NULL, sizeof(pat_chid), &chid_hit)) {
                uint32_t d = 0;
                if (sb_read_u32(mod, chid_hit + 4u, &d) && d >= 0x40u && d <= 0x200u) {
                    out->vu_ch_id_off = d;
                }
            }
            /* Find jump table: add r14d,-5; cmp r14d,5; ja rel32; lea rax,[rip+jt] */
            static const uint8_t pat_jt[] = {
                0x41, 0x83, 0xC6, 0xFB,
                0x41, 0x83, 0xFE, 0x05,
                0x0F, 0x87, 0, 0, 0, 0,
                0x48, 0x8D, 0x05
            };
            static const uint8_t mask_jt[] = {
                1,1,1,1, 1,1,1,1, 1,1,0,0,0,0, 1,1,1
            };
            uint32_t jt_hit = 0;
            if (sb_find_pattern(mod, disp_beg, disp_end, pat_jt, mask_jt, sizeof(pat_jt), &jt_hit)) {
                int32_t jt_disp = 0;
                if (sb_read_i32(mod, jt_hit + 17u, &jt_disp)) {
                    uint32_t jt_rva = (uint32_t)((int64_t)jt_hit + 21LL + (int64_t)jt_disp);
                    if (sb_in_rdata(mod, jt_rva)) {
                        uint32_t cases[6] = {0};
                        bool jt_ok = true;
                        for (int ci = 0; ci < 6; ci++) {
                            int32_t rel = 0;
                            if (!sb_read_i32(mod, jt_rva + (uint32_t)(ci * 4), &rel)) { jt_ok = false; break; }
                            uint32_t crva = (uint32_t)((int64_t)jt_rva + (int64_t)rel);
                            if (crva < disp_beg || crva >= disp_end) { jt_ok = false; break; }
                            cases[ci] = crva;
                        }
                        if (jt_ok) {
                            SbCall cc[8];
                            /* tag 7 (cases[2]): HangoutWindow -> last call before jmp */
                            if (!out->ley_vu_hangout) {
                                size_t n = sb_list_calls(mod, cases[2], (cases[2] + 0x90u < disp_end ? cases[2] + 0x90u : disp_end), cc, 8, false);
                                if (n >= 1) {
                                    uint32_t tgt = sb_follow_jmp(mod, cc[n - 1].target_rva);
                                    uint32_t tb = 0, te = 0;
                                    if (sb_find_func(mod, tgt, &tb, &te) && tb == tgt) out->ley_vu_hangout = tgt;
                                }
                            }
                            /* tag 8 (cases[3]): voice participant row -> follow jbe rel32, first call */
                            if (!out->ley_vu_row) {
                                static const uint8_t pat_jbe[] = { 0x0F, 0x86 };
                                uint32_t jbe_hit = 0;
                                if (sb_find_pattern(mod, cases[3], (cases[3] + 0x30u < disp_end ? cases[3] + 0x30u : disp_end),
                                                    pat_jbe, NULL, sizeof(pat_jbe), &jbe_hit)) {
                                    int32_t rel = 0;
                                    if (sb_read_i32(mod, jbe_hit + 2u, &rel)) {
                                        uint32_t body = (uint32_t)((int64_t)jbe_hit + 6LL + (int64_t)rel);
                                        if (body >= disp_beg && body < disp_end) {
                                            size_t n = sb_list_calls(mod, body, (body + 0x98u < disp_end ? body + 0x98u : disp_end), cc, 4, false);
                                            if (n >= 1) {
                                                uint32_t tgt = sb_follow_jmp(mod, cc[0].target_rva);
                                                uint32_t tb = 0, te = 0;
                                                if (sb_find_func(mod, tgt, &tb, &te) && tb == tgt) out->ley_vu_row = tgt;
                                            }
                                        }
                                    }
                                }
                            }
                            /* tag 9 (cases[4]): collapsed voice avatars fallback */
                            if (!out->ley_vu_collapsed) {
                                size_t n = sb_list_calls(mod, cases[4], (cases[4] + 0x58u < disp_end ? cases[4] + 0x58u : disp_end), cc, 4, false);
                                if (n >= 1) {
                                    uint32_t tgt = sb_follow_jmp(mod, cc[n - 1].target_rva);
                                    uint32_t tb = 0, te = 0;
                                    if (sb_find_func(mod, tgt, &tb, &te) && tb == tgt) out->ley_vu_collapsed = tgt;
                                }
                            }
                            /* tag 10 (cases[5]): voice audience fallback */
                            if (!out->ley_vu_audience) {
                                size_t n = sb_list_calls(mod, cases[5], (cases[5] + 0x58u < disp_end ? cases[5] + 0x58u : disp_end), cc, 4, false);
                                if (n >= 1) {
                                    uint32_t tgt = sb_follow_jmp(mod, cc[n - 1].target_rva);
                                    uint32_t tb = 0, te = 0;
                                    if (sb_find_func(mod, tgt, &tb, &te) && tb == tgt) out->ley_vu_audience = tgt;
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    /* Resolve ley_el_child */
    static const uint8_t pat_chd[] = { 0x48, 0x89, 0xF1, 0x48, 0x89, 0xC2, 0xE8 };
    uint32_t chd_hit = 0;
    if (out->ley_up_alt_beg && out->ley_up_alt_end > out->ley_up_alt_beg &&
        sb_find_pattern_last(mod, out->ley_up_alt_beg, out->ley_up_alt_end, pat_chd, NULL, sizeof(pat_chd), &chd_hit)) {
        int32_t rel = 0;
        if (sb_read_i32(mod, chd_hit + 7u, &rel)) {
            uint32_t tgt = (uint32_t)((int64_t)chd_hit + 11LL + (int64_t)rel);
            if (sb_in_text(mod, tgt)) out->ley_el_child = sb_follow_jmp(mod, tgt);
        }
    }
    if (!out->ley_el_child && out->ley_ch_beg && out->ley_ch_end > out->ley_ch_beg &&
        sb_find_pattern_last(mod, out->ley_ch_beg, out->ley_ch_end, pat_chd, NULL, sizeof(pat_chd), &chd_hit)) {
        int32_t rel = 0;
        if (sb_read_i32(mod, chd_hit + 7u, &rel)) {
            uint32_t tgt = (uint32_t)((int64_t)chd_hit + 11LL + (int64_t)rel);
            if (sb_in_text(mod, tgt)) out->ley_el_child = sb_follow_jmp(mod, tgt);
        }
    }

    return (out->ch_func != 0 || out->dm_func != 0 || out->ley_ch_func != 0);
}

static inline int mi_scan_to_json(const MiScanResult* s, char* buf, size_t cap) {
    if (!s || !buf || cap < 64u) return -1;
    int n = snprintf(buf, cap,
        "{\"v\":%u,\"tds\":%u,\"sz\":%u,"
        "\"ch\":%u,\"ch_b\":%u,\"ch_e\":%u,"
        "\"dm\":%u,\"vu\":%u,\"svg_ia\":%u,\"svg_c\":%u,\"drl\":%u,"
        "\"li\":%u,\"eb\":%u,\"lih\":%u,"
        "\"up\":%u,\"uph_b\":%u,\"uph_e\":%u,"
        "\"lch\":%u,\"lch_b\":%u,\"lch_e\":%u,"
        "\"lrs\":%u,\"lup\":%u,\"lci\":%u,\"lua_b\":%u,\"lua_e\":%u,"
        "\"lnew\":%u,\"lsm\":%u,\"lchd\":%u,\"lmm\":%u,\"lsh\":%u,"
        "\"lvr\":%u,\"lvc\":%u,\"lvh\":%u,\"lva\":%u,\"lvis\":%u,"
        "\"o_sp\":%u,\"o_dd\":%u,\"o_li\":%u,\"o_vu\":%u,\"o_dmi\":%u,\"o_dms\":%u,"
        "\"oc_i\":%u,\"oc_m\":%u,\"oc_t\":%u,\"oc_u\":%u,\"oc_mu\":%u,\"oc_c\":%u,\"oc_s\":%u,"
        "\"ol_i\":%u,\"ol_m\":%u,\"ol_t\":%u,\"ol_u\":%u,\"ol_mu\":%u,\"ol_s\":%u,\"ol_c\":%u}",
        s->ver, s->tds, s->img_size,
        s->ch_func, s->ch_fn_beg, s->ch_fn_end,
        s->dm_func, s->vu_func, s->svg_into_any, s->svg_core, s->div_req_layout,
        s->li_render, s->el_bg, s->li_is_hovered,
        s->unread_pill, s->up_helper_beg, s->up_helper_end,
        s->ley_ch_func, s->ley_ch_beg, s->ley_ch_end,
        s->ley_row_style, s->ley_unread_pill, s->ley_ch_icon, s->ley_up_alt_beg, s->ley_up_alt_end,
        s->ley_el_new, s->ley_el_style_mut, s->ley_el_child, s->ley_el_make_mut, s->ley_el_set_hover,
        s->ley_vu_row, s->ley_vu_collapsed, s->ley_vu_hangout, s->ley_vu_audience, s->ley_vis_row,
        s->svg_path_off, s->drawable_div_off, s->listitem_id_off, s->vu_ch_id_off, s->dm_ch_id_off, s->dm_selected_off,
        s->ch_id_off, s->ch_mention_off, s->ch_type_off, s->ch_unread_off, s->ch_muted_off, s->ch_ctx_off, s->ch_selected_off,
        s->ley_ch_id_off, s->ley_ch_mention_off, s->ley_ch_type_off, s->ley_ch_unread_off, s->ley_ch_muted_off, s->ley_ch_selected_off, s->ley_ch_connected_off);
    return (n > 0 && (size_t)n < cap) ? n : -1;
}

static inline bool mi_scan_get_rva_opt(const char* js, size_t len, const char* k, uint32_t img_sz, uint32_t* out) {
    uint64_t v = 0;
    if (!sb_json_get_u64(js, 0, len, k, &v)) return false;
    if (v >= (uint64_t)img_sz) return false;
    *out = (uint32_t)v;
    return true;
}

static inline bool mi_scan_from_json(const char* js, size_t len, const SbModule* mod, MiScanResult* out) {
    if (!js || len == 0 || !mod || !out) return false;
    uint64_t v = 0, tds = 0, sz = 0;
    if (!sb_json_get_u64(js, 0, len, "v", &v) || v != MI_SCAN_VER) return false;
    if (!sb_json_get_u64(js, 0, len, "tds", &tds) || (uint32_t)tds != mod->timestamp) return false;
    if (!sb_json_get_u64(js, 0, len, "sz", &sz) || (uint32_t)sz != mod->size_of_image) return false;

    MiScanResult r;
    memset(&r, 0, sizeof(r));
    r.ver = (uint32_t)v;
    r.tds = (uint32_t)tds;
    r.img_size = (uint32_t)sz;
    uint32_t im = mod->size_of_image;

    bool ok = true;
    ok &= mi_scan_get_rva_opt(js, len, "ch", im, &r.ch_func);
    ok &= mi_scan_get_rva_opt(js, len, "ch_b", im, &r.ch_fn_beg);
    ok &= mi_scan_get_rva_opt(js, len, "ch_e", im, &r.ch_fn_end);
    ok &= mi_scan_get_rva_opt(js, len, "dm", im, &r.dm_func);
    ok &= mi_scan_get_rva_opt(js, len, "vu", im, &r.vu_func);
    ok &= mi_scan_get_rva_opt(js, len, "svg_ia", im, &r.svg_into_any);
    ok &= mi_scan_get_rva_opt(js, len, "svg_c", im, &r.svg_core);
    ok &= mi_scan_get_rva_opt(js, len, "drl", im, &r.div_req_layout);
    ok &= mi_scan_get_rva_opt(js, len, "li", im, &r.li_render);
    ok &= mi_scan_get_rva_opt(js, len, "eb", im, &r.el_bg);
    ok &= mi_scan_get_rva_opt(js, len, "lih", im, &r.li_is_hovered);
    ok &= mi_scan_get_rva_opt(js, len, "up", im, &r.unread_pill);
    ok &= mi_scan_get_rva_opt(js, len, "uph_b", im, &r.up_helper_beg);
    ok &= mi_scan_get_rva_opt(js, len, "uph_e", im, &r.up_helper_end);
    ok &= mi_scan_get_rva_opt(js, len, "lch", im, &r.ley_ch_func);
    ok &= mi_scan_get_rva_opt(js, len, "lch_b", im, &r.ley_ch_beg);
    ok &= mi_scan_get_rva_opt(js, len, "lch_e", im, &r.ley_ch_end);
    ok &= mi_scan_get_rva_opt(js, len, "lrs", im, &r.ley_row_style);
    ok &= mi_scan_get_rva_opt(js, len, "lup", im, &r.ley_unread_pill);
    mi_scan_get_rva_opt(js, len, "lci", im, &r.ley_ch_icon);
    ok &= mi_scan_get_rva_opt(js, len, "lua_b", im, &r.ley_up_alt_beg);
    ok &= mi_scan_get_rva_opt(js, len, "lua_e", im, &r.ley_up_alt_end);
    ok &= mi_scan_get_rva_opt(js, len, "lnew", im, &r.ley_el_new);
    ok &= mi_scan_get_rva_opt(js, len, "lsm", im, &r.ley_el_style_mut);
    ok &= mi_scan_get_rva_opt(js, len, "lchd", im, &r.ley_el_child);
    ok &= mi_scan_get_rva_opt(js, len, "lmm", im, &r.ley_el_make_mut);
    ok &= mi_scan_get_rva_opt(js, len, "lsh", im, &r.ley_el_set_hover);
    ok &= mi_scan_get_rva_opt(js, len, "lvr", im, &r.ley_vu_row);
    ok &= mi_scan_get_rva_opt(js, len, "lvc", im, &r.ley_vu_collapsed);
    ok &= mi_scan_get_rva_opt(js, len, "lvh", im, &r.ley_vu_hangout);
    ok &= mi_scan_get_rva_opt(js, len, "lva", im, &r.ley_vu_audience);
    ok &= mi_scan_get_rva_opt(js, len, "lvis", im, &r.ley_vis_row);

    ok &= mi_scan_get_rva_opt(js, len, "o_sp", 0x4000u, &r.svg_path_off);
    ok &= mi_scan_get_rva_opt(js, len, "o_dd", 0x4000u, &r.drawable_div_off);
    ok &= mi_scan_get_rva_opt(js, len, "o_li", 0x4000u, &r.listitem_id_off);
    ok &= mi_scan_get_rva_opt(js, len, "o_vu", 0x4000u, &r.vu_ch_id_off);
    ok &= mi_scan_get_rva_opt(js, len, "o_dmi", 0x4000u, &r.dm_ch_id_off);
    ok &= mi_scan_get_rva_opt(js, len, "o_dms", 0x4000u, &r.dm_selected_off);
    ok &= mi_scan_get_rva_opt(js, len, "oc_i", 0x4000u, &r.ch_id_off);
    ok &= mi_scan_get_rva_opt(js, len, "oc_m", 0x4000u, &r.ch_mention_off);
    ok &= mi_scan_get_rva_opt(js, len, "oc_t", 0x4000u, &r.ch_type_off);
    ok &= mi_scan_get_rva_opt(js, len, "oc_u", 0x4000u, &r.ch_unread_off);
    ok &= mi_scan_get_rva_opt(js, len, "oc_mu", 0x4000u, &r.ch_muted_off);
    ok &= mi_scan_get_rva_opt(js, len, "oc_c", 0x4000u, &r.ch_ctx_off);
    ok &= mi_scan_get_rva_opt(js, len, "oc_s", 0x4000u, &r.ch_selected_off);
    ok &= mi_scan_get_rva_opt(js, len, "ol_i", 0x4000u, &r.ley_ch_id_off);
    ok &= mi_scan_get_rva_opt(js, len, "ol_m", 0x4000u, &r.ley_ch_mention_off);
    ok &= mi_scan_get_rva_opt(js, len, "ol_t", 0x4000u, &r.ley_ch_type_off);
    ok &= mi_scan_get_rva_opt(js, len, "ol_u", 0x4000u, &r.ley_ch_unread_off);
    ok &= mi_scan_get_rva_opt(js, len, "ol_mu", 0x4000u, &r.ley_ch_muted_off);
    ok &= mi_scan_get_rva_opt(js, len, "ol_s", 0x4000u, &r.ley_ch_selected_off);
    ok &= mi_scan_get_rva_opt(js, len, "ol_c", 0x4000u, &r.ley_ch_connected_off);

    if (!ok) return false;
    *out = r;
    return true;
}

#endif
