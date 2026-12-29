#ifndef GS_SCAN_H
#define GS_SCAN_H

#include "sb_scan.h"

#define GS_SCAN_VER  8u
#define GS_CACHE_KEY "gs_scan_v8"

typedef struct GsScan {
    uint32_t ver;
    uint32_t tds;
    uint32_t img_size;

    /* Leyline GIF picker hook & primitives (dynamically resolved) */
    uint32_t ley_el_child;
    uint32_t ley_sb_add_ret;
    uint32_t ley_el_new;
    uint32_t ley_el_id;
    uint32_t ley_el_style_mut;
    uint32_t ley_el_make_mut;
    uint32_t ley_el_push_child;
    uint32_t ley_attach_handlers;

    /* GifTab cache-bypass & live-refresh symbols (dynamically resolved) */
    uint32_t read_cached_fp;
    uint32_t gif_tab_new;
    uint32_t gif_tab_update;
    uint32_t gif_tab_search;
    uint32_t string_clone;
    uint32_t app_update_entity;
    uint32_t get_tokio_h1;
    uint32_t spawn_fp_tokio;
    uint32_t async_app_new;
    uint32_t rust_alloc;
    uint32_t gpui_spawn_task;
    uint32_t drop_task;
    uint32_t fp_future_vtbl;
    uint32_t fp_loc1;
    uint32_t fp_loc2;
    uint32_t tokio_fut_size;
    uint32_t gpui_fut_size;
    uint32_t self_media_format_off;
    uint32_t self_fp_task_off;
    uint32_t self_mode_off;
    uint32_t self_query_off;
    uint32_t app_fg_rc_off;
    uint32_t app_fg_exec_off;

    /* GPUI symbols & layout offsets (from locators.json) */
    uint32_t div_style_mut;
    uint32_t div_size;
    uint32_t div_interactivity;
    uint32_t hitbox_is_hovered;
    uint32_t listener_grow;
    uint32_t mouse_down_listeners;

    /* GPUI/Leyline StyleRefinement offsets from locators.json */
    uint32_t style_bytes;
    uint32_t display;
    uint32_t align_items;
    uint32_t justify_content;
    uint32_t flex_grow;
    uint32_t flex_shrink;
    uint32_t background;
    uint32_t border_color;
    uint32_t text_color;
    uint32_t font_size;
    uint32_t line_height;
    uint32_t font_weight;
    uint32_t mouse_cursor;
    uint32_t overflow_x;
    uint32_t gap[2];
    uint32_t padding[4];
    uint32_t margin[4];
    uint32_t min_size[2];
    uint32_t border_widths[4];
    uint32_t corner_radii[4];
} GsScan;

static inline bool gs_va_to_rva(const SbLocators* loc, const SbModule* mod, uint64_t va, uint32_t* out_rva) {
    if (!loc || !mod || !out_rva || va < loc->saved_base) return false;
    uint64_t rva = (va - loc->saved_base) + (uint64_t)mod->first_sec_va;
    if (rva == 0 || rva >= (uint64_t)mod->size_of_image) return false;
    *out_rva = (uint32_t)rva;
    return true;
}

static inline bool gs_scan_valid(const SbModule* mod, const GsScan* s) {
    if (!mod || !s) return false;
    if (s->ver != GS_SCAN_VER) return false;
    if (s->tds != mod->timestamp || s->img_size != mod->size_of_image) return false;

    if (!sb_in_text(mod, s->ley_el_child) ||
        !sb_in_text(mod, s->ley_sb_add_ret) ||
        !sb_in_text(mod, s->ley_el_new) ||
        !sb_in_text(mod, s->ley_el_id) ||
        !sb_in_text(mod, s->ley_el_style_mut) ||
        !sb_in_text(mod, s->ley_el_make_mut) ||
        !sb_in_text(mod, s->ley_el_push_child) ||
        !sb_in_text(mod, s->ley_attach_handlers)) {
        return false;
    }

    if (!sb_in_text(mod, s->div_style_mut) ||
        !sb_in_text(mod, s->hitbox_is_hovered) ||
        !sb_in_text(mod, s->listener_grow)) {
        return false;
    }

    if (!sb_in_text(mod, s->read_cached_fp) ||
        !sb_in_text(mod, s->gif_tab_new) ||
        !sb_in_text(mod, s->gif_tab_update) ||
        !sb_in_text(mod, s->gif_tab_search) ||
        !sb_in_text(mod, s->string_clone) ||
        !sb_in_text(mod, s->app_update_entity) ||
        !sb_in_text(mod, s->get_tokio_h1) ||
        !sb_in_text(mod, s->spawn_fp_tokio) ||
        !sb_in_text(mod, s->async_app_new) ||
        !sb_in_text(mod, s->rust_alloc) ||
        !sb_in_text(mod, s->gpui_spawn_task) ||
        !sb_in_text(mod, s->drop_task) ||
        !sb_in_rdata(mod, s->fp_future_vtbl) ||
        !sb_in_rdata(mod, s->fp_loc1) ||
        !sb_in_rdata(mod, s->fp_loc2)) {
        return false;
    }

    if (s->tokio_fut_size < 0x40u || s->tokio_fut_size > 0x4000u ||
        s->gpui_fut_size < 0x100u || s->gpui_fut_size > 0x4000u ||
        s->self_media_format_off == 0 || s->self_media_format_off > 0x2000u ||
        s->self_fp_task_off == 0 || s->self_fp_task_off > 0x2000u ||
        s->self_mode_off == 0 || s->self_mode_off > 0x2000u ||
        s->self_query_off == 0 || s->self_query_off > 0x2000u ||
        s->app_fg_rc_off == 0 || s->app_fg_rc_off > 0x2000u ||
        s->app_fg_exec_off == 0 || s->app_fg_exec_off > 0x2000u) {
        return false;
    }

    if (s->div_size == 0 || s->div_size > 256u ||
        s->div_interactivity == 0 || s->div_interactivity >= s->div_size ||
        s->mouse_down_listeners == 0 || s->mouse_down_listeners > 4096u) {
        return false;
    }

    if (s->style_bytes == 0 || s->style_bytes > 4096u ||
        s->display >= s->style_bytes ||
        s->align_items >= s->style_bytes ||
        s->justify_content >= s->style_bytes ||
        s->flex_grow + 8u > s->style_bytes ||
        s->flex_shrink + 8u > s->style_bytes ||
        s->background + 0x48u > s->style_bytes ||
        s->border_color + 20u > s->style_bytes ||
        s->text_color + 20u > s->style_bytes ||
        s->font_size + 8u > s->style_bytes ||
        s->line_height + 8u > s->style_bytes ||
        s->font_weight + 8u > s->style_bytes ||
        s->mouse_cursor >= s->style_bytes ||
        s->overflow_x >= s->style_bytes ||
        s->gap[0] + 8u > s->style_bytes ||
        s->gap[1] + 8u > s->style_bytes ||
        s->min_size[0] + 8u > s->style_bytes ||
        s->min_size[1] + 8u > s->style_bytes ||
        s->padding[3] + 8u > s->style_bytes ||
        s->margin[3] + 8u > s->style_bytes ||
        s->border_widths[3] + 8u > s->style_bytes ||
        s->corner_radii[3] + 8u > s->style_bytes) {
        return false;
    }
    return true;
}

static inline bool gs_scan_resolve(const SbModule* mod, const SbLocators* loc, GsScan* out) {
    memset(out, 0, sizeof(*out));
    if (!mod || !loc || !sb_sec_has(&mod->text) || !sb_sec_has(&mod->rdata)) return false;

    size_t ok_s = 0, ok_e = 0;
    uint64_t v = 0;

    /* 1. GPUI symbols */
    if (!sb_loc_get_ok(loc, "locate::gpui::gpui", &ok_s, &ok_e)) return false;
    if (!sb_json_get_u64(loc->buf, ok_s, ok_e, "div_style_mut", &v) ||
        !gs_va_to_rva(loc, mod, v, &out->div_style_mut)) {
        return false;
    }

    /* 2. GPUI Div & StyleRefinement layout offsets (StyleRefinement shared with Leyline) */
    size_t ds = 0, de = 0, ss = 0, se = 0;
    if (!sb_loc_get_ok(loc, "gpui_layout::gpui_layouts", &ok_s, &ok_e)) return false;
    if (!sb_json_find_field(loc->buf, ok_s, ok_e, "div", &ds, &de)) return false;
    if (!sb_json_find_field(loc->buf, ok_s, ok_e, "style", &ss, &se)) return false;

    if (!sb_json_get_u64(loc->buf, ds, de, "size", &v)) return false;          out->div_size = (uint32_t)v;
    if (!sb_json_get_u64(loc->buf, ds, de, "interactivity", &v)) return false; out->div_interactivity = (uint32_t)v;

    if (!sb_json_get_u64(loc->buf, ss, se, "bytes", &v)) return false;           out->style_bytes = (uint32_t)v;
    if (!sb_json_get_u64(loc->buf, ss, se, "display", &v)) return false;         out->display = (uint32_t)v;
    if (!sb_json_get_u64(loc->buf, ss, se, "align_items", &v)) return false;     out->align_items = (uint32_t)v;
    if (!sb_json_get_u64(loc->buf, ss, se, "justify_content", &v)) return false; out->justify_content = (uint32_t)v;
    if (!sb_json_get_u64(loc->buf, ss, se, "flex_grow", &v)) return false;       out->flex_grow = (uint32_t)v;
    if (!sb_json_get_u64(loc->buf, ss, se, "flex_shrink", &v)) return false;     out->flex_shrink = (uint32_t)v;
    if (!sb_json_get_u64(loc->buf, ss, se, "background", &v)) return false;      out->background = (uint32_t)v;
    if (!sb_json_get_u64(loc->buf, ss, se, "border_color", &v)) return false;    out->border_color = (uint32_t)v;
    if (!sb_json_get_u64(loc->buf, ss, se, "text_color", &v)) return false;      out->text_color = (uint32_t)v;
    if (!sb_json_get_u64(loc->buf, ss, se, "font_size", &v)) return false;       out->font_size = (uint32_t)v;
    if (!sb_json_get_u64(loc->buf, ss, se, "line_height", &v)) return false;     out->line_height = (uint32_t)v;
    if (!sb_json_get_u64(loc->buf, ss, se, "font_weight", &v)) return false;     out->font_weight = (uint32_t)v;
    if (!sb_json_get_u64(loc->buf, ss, se, "mouse_cursor", &v)) return false;    out->mouse_cursor = (uint32_t)v;
    if (!sb_json_get_u64(loc->buf, ss, se, "overflow_x", &v)) return false;      out->overflow_x = (uint32_t)v;

    size_t a2[2] = {0}, a4[4] = {0};
    if (!sb_json_get_u64_arr(loc->buf, ss, se, "gap", a2, 2)) return false;
    out->gap[0] = (uint32_t)a2[0]; out->gap[1] = (uint32_t)a2[1];
    if (!sb_json_get_u64_arr(loc->buf, ss, se, "min_size", a2, 2)) return false;
    out->min_size[0] = (uint32_t)a2[0]; out->min_size[1] = (uint32_t)a2[1];
    if (!sb_json_get_u64_arr(loc->buf, ss, se, "padding", a4, 4)) return false;
    for (int i = 0; i < 4; i++) out->padding[i] = (uint32_t)a4[i];
    if (!sb_json_get_u64_arr(loc->buf, ss, se, "margin", a4, 4)) return false;
    for (int i = 0; i < 4; i++) out->margin[i] = (uint32_t)a4[i];
    if (!sb_json_get_u64_arr(loc->buf, ss, se, "border_widths", a4, 4)) return false;
    for (int i = 0; i < 4; i++) out->border_widths[i] = (uint32_t)a4[i];
    if (!sb_json_get_u64_arr(loc->buf, ss, se, "corner_radii", a4, 4)) return false;
    for (int i = 0; i < 4; i++) out->corner_radii[i] = (uint32_t)a4[i];

    /* 3. GPUI click listener symbols from modal::modal.dismiss */
    if (!sb_loc_get_ok(loc, "modal::modal", &ok_s, &ok_e)) return false;
    size_t dis_s = 0, dis_e = 0, lp_s = 0, lp_e = 0;
    if (!sb_json_find_field(loc->buf, ok_s, ok_e, "dismiss", &dis_s, &dis_e)) return false;
    if (!sb_json_get_u64(loc->buf, dis_s, dis_e, "hitbox_is_hovered", &v) ||
        !gs_va_to_rva(loc, mod, v, &out->hitbox_is_hovered)) {
        return false;
    }
    if (!sb_json_get_u64(loc->buf, dis_s, dis_e, "mouse_down_listeners", &v)) return false;
    out->mouse_down_listeners = (uint32_t)v;
    if (!sb_json_find_field(loc->buf, dis_s, dis_e, "listener_push", &lp_s, &lp_e)) return false;
    if (!sb_json_get_u64(loc->buf, lp_s, lp_e, "Grow", &v) ||
        !gs_va_to_rva(loc, mod, v, &out->listener_grow)) {
        return false;
    }

    /* 4. Anchor on "gif-picker-header-row" inside Leyline GifPicker */
    uint32_t str_rvas[4] = {0};
    size_t nstr = sb_find_str_rdata(mod, "gif-picker-header-row", str_rvas, 4);
    if (nstr == 0) return false;

    SbXref xrefs[8];
    size_t nxref = sb_find_lea_xrefs(mod, str_rvas, nstr, xrefs, 8);
    if (nxref == 0) return false;

    uint32_t site = 0;
    for (size_t i = 0; i < nxref; i++) {
        if (xrefs[i].fn_end > xrefs[i].fn_beg && (xrefs[i].fn_end - xrefs[i].fn_beg) >= 0x200u) {
            site = xrefs[i].site_rva;
            break;
        }
    }
    if (!site || site < 0x30u) return false;

    /* 5. ley_el_new: last call in [site - 0x30 .. site] */
    SbCall pre_calls[16];
    size_t npre = sb_list_calls(mod, site - 0x30u, site, pre_calls, 16, false);
    if (npre == 0) return false;
    out->ley_el_new = sb_follow_jmp(mod, pre_calls[npre - 1u].target_rva);

    /* 6. ley_el_id: 1st call in [site .. site + 0x20] */
    SbCall id_calls[4];
    if (sb_list_calls(mod, site, site + 0x20u, id_calls, 4, false) < 1u) return false;
    out->ley_el_id = sb_follow_jmp(mod, id_calls[0].target_rva);

    /* 7. ley_el_style_mut: find flex() helper in [site .. site + 0x60] writing byte 1 at style.display */
    SbCall post_calls[24];
    size_t npost = sb_list_calls(mod, site, site + 0x60u, post_calls, 24, false);
    uint8_t pat_disp[7] = { 0xC6, 0x80, 0, 0, 0, 0, 0x01 };
    memcpy(pat_disp + 2, &out->display, 4);
    for (size_t i = 0; i < npost; i++) {
        uint32_t fn = sb_follow_jmp(mod, post_calls[i].target_rva);
        uint32_t fb = 0, fe = 0;
        if (!sb_find_func(mod, fn, &fb, &fe) || (fe - fb) > 0x60u) continue;
        SbCall inner[4];
        size_t nin = sb_list_calls(mod, fb, fe, inner, 4, false);
        if (nin == 1u && sb_find_pattern(mod, fb, fe, pat_disp, NULL, sizeof(pat_disp), NULL)) {
            out->ley_el_style_mut = sb_follow_jmp(mod, inner[0].target_rva);
            break;
        }
    }
    if (!out->ley_el_style_mut && npost >= 2u) {
        uint32_t fn = sb_follow_jmp(mod, post_calls[1].target_rva);
        uint32_t fb = 0, fe = 0;
        SbCall inner[4];
        if (sb_find_func(mod, fn, &fb, &fe) && sb_list_calls(mod, fb, fe, inner, 4, false) >= 1u) {
            out->ley_el_style_mut = sb_follow_jmp(mod, inner[0].target_rva);
        }
    }
    if (!out->ley_el_style_mut) return false;

    /* 8. ley_el_make_mut: 1st call inside ley_el_style_mut */
    {
        uint32_t sb_ = 0, se_ = 0;
        SbCall sm_calls[8];
        if (!sb_find_func(mod, out->ley_el_style_mut, &sb_, &se_)) return false;
        if (sb_list_calls(mod, sb_, se_, sm_calls, 8, false) < 1u) return false;
        out->ley_el_make_mut = sb_follow_jmp(mod, sm_calls[0].target_rva);
    }

    /* 9. ley_el_child & ley_sb_add_ret: first adjacent duplicate call pair in [site + 0x40 .. site + 0x100] */
    SbCall add_calls[32];
    size_t nadd = sb_list_calls(mod, site + 0x40u, site + 0x100u, add_calls, 32, false);
    for (size_t i = 0; i + 1u < nadd; i++) {
        if (add_calls[i].target_rva == add_calls[i + 1u].target_rva &&
            (add_calls[i + 1u].site_rva - add_calls[i].site_rva) <= 0x40u) {
            out->ley_el_child = sb_follow_jmp(mod, add_calls[i].target_rva);
            out->ley_sb_add_ret = add_calls[i].site_rva + 5u;
            break;
        }
    }
    if (!out->ley_el_child || !out->ley_sb_add_ret) return false;

    /* 10. ley_el_push_child: 2nd call inside ley_el_child */
    {
        uint32_t cb = 0, ce = 0;
        SbCall ch_calls[8];
        if (!sb_find_func(mod, out->ley_el_child, &cb, &ce)) return false;
        if (sb_list_calls(mod, cb, ce, ch_calls, 8, false) < 2u) return false;
        out->ley_el_push_child = sb_follow_jmp(mod, ch_calls[1].target_rva);
    }

    /* 11. ley_attach_handlers: unique 44-byte sequence inside Leyline's GPUI Div builder */
    uint32_t text_beg = mod->text.va;
    uint32_t text_end = mod->text.va + sb_sec_scan_size(mod, &mod->text);
    static const uint8_t pat_att[44] = {
        0x48, 0x8B, 0x81, 0xA8, 0x00, 0x00, 0x00,
        0x48, 0xC7, 0xC6, 0xFF, 0xFF, 0xFF, 0xFF,
        0x48, 0x85, 0xC0,
        0x0F, 0x84, 0x00, 0x00, 0x00, 0x00,
        0x48, 0x8B, 0x80, 0x98, 0x02, 0x00, 0x00,
        0x48, 0x85, 0xC0,
        0x0F, 0x84, 0x00, 0x00, 0x00, 0x00,
        0x48, 0x83, 0x78, 0x30, 0xFF
    };
    static const uint8_t mask_att[44] = {
        1, 1, 1, 1, 1, 1, 1,
        1, 1, 1, 1, 1, 1, 1,
        1, 1, 1,
        1, 1, 0, 0, 0, 0,
        1, 1, 1, 1, 1, 1, 1,
        1, 1, 1,
        1, 1, 0, 0, 0, 0,
        1, 1, 1, 1, 1
    };
    uint32_t att_hit = 0, abeg = 0, aend = 0;
    if (!sb_find_pattern(mod, text_beg, text_end, pat_att, mask_att, sizeof(pat_att), &att_hit)) return false;
    if (!sb_find_func(mod, att_hit, &abeg, &aend)) return false;
    out->ley_attach_handlers = abeg;

    /* 12. GifTab cache-bypass & live-refresh resolution via "gif front page failed" */
    {
        uint64_t reloc_base = mod->is_file ? mod->image_base : (uint64_t)(uintptr_t)mod->base;
        uint32_t err_rvas[4] = {0};
        if (sb_find_str_rdata(mod, "gif front page failed", err_rvas, 4) != 1u) return false;

        SbXref err_xrefs[4];
        if (sb_find_lea_xrefs(mod, err_rvas, 1u, err_xrefs, 4) != 1u) return false;
        uint32_t fp_done_cb = err_xrefs[0].fn_beg;
        if (!fp_done_cb) return false;

        uint64_t ptr_done = reloc_base + (uint64_t)fp_done_cb;
        uint32_t vt1_hits[4] = {0};
        if (sb_find_bytes_in_sec(mod, &mod->rdata, (const uint8_t*)&ptr_done, 8u, vt1_hits, 4) != 1u) return false;
        if (vt1_hits[0] < 0x20u) return false;
        uint32_t vt1 = vt1_hits[0] - 0x20u;

        SbXref vt1_xrefs[4];
        if (sb_find_lea_xrefs(mod, &vt1, 1u, vt1_xrefs, 4) != 1u) return false;
        uint32_t fp_poll_fn = vt1_xrefs[0].fn_beg;
        if (!fp_poll_fn) return false;

        SbCall upd_calls[4];
        if (sb_list_calls(mod, vt1_xrefs[0].site_rva, vt1_xrefs[0].site_rva + 0x30u, upd_calls, 4, false) < 1u) return false;
        out->app_update_entity = sb_follow_jmp(mod, upd_calls[0].target_rva);

        uint64_t ptr_poll = reloc_base + (uint64_t)fp_poll_fn;
        uint32_t vt2_hits[4] = {0};
        if (sb_find_bytes_in_sec(mod, &mod->rdata, (const uint8_t*)&ptr_poll, 8u, vt2_hits, 4) != 1u) return false;
        if (vt2_hits[0] < 0x18u) return false;
        out->fp_future_vtbl = vt2_hits[0] - 0x18u;

        SbXref vt2_xrefs[4];
        if (sb_find_lea_xrefs(mod, &out->fp_future_vtbl, 1u, vt2_xrefs, 4) != 1u) return false;
        uint32_t lea_vt2 = vt2_xrefs[0].site_rva;
        uint32_t gt_new_beg = vt2_xrefs[0].fn_beg;
        uint32_t gt_new_end = vt2_xrefs[0].fn_end;
        if (!gt_new_beg || gt_new_end <= gt_new_beg || lea_vt2 <= gt_new_beg || lea_vt2 >= gt_new_end) return false;
        out->gif_tab_new = gt_new_beg;

        /* gpui_spawn_task: first call after lea_vt2 */
        SbCall spawn_calls[4];
        if (sb_list_calls(mod, lea_vt2, gt_new_end, spawn_calls, 4, false) < 1u) return false;
        out->gpui_spawn_task = sb_follow_jmp(mod, spawn_calls[0].target_rva);
        uint32_t spawn_ret = spawn_calls[0].site_rva + 5u;

        /* task_stack_off & drop_task right after gpui_spawn_task */
        static const uint8_t pat_lea_rbp[3] = { 0x48, 0x8D, 0x85 };
        uint32_t task_lea = 0, task_stack_off = 0;
        if (!sb_find_pattern(mod, spawn_ret, (spawn_ret + 0x20u < gt_new_end ? spawn_ret + 0x20u : gt_new_end),
                             pat_lea_rbp, NULL, 3u, &task_lea)) return false;
        if (!sb_read_u32(mod, task_lea + 3u, &task_stack_off)) return false;
        SbCall drop_calls[4];
        if (sb_list_calls(mod, task_lea, (task_lea + 0x30u < gt_new_end ? task_lea + 0x30u : gt_new_end),
                          drop_calls, 4, false) < 1u) return false;
        out->drop_task = sb_follow_jmp(mod, drop_calls[0].target_rva);

        /* app_fg_exec_off: add r15, imm32 (49 81 c7 <u32>) */
        static const uint8_t pat_fg_exec[3] = { 0x49, 0x81, 0xC7 };
        uint32_t fg_exec_pos = 0;
        if (!sb_find_pattern_last(mod, gt_new_beg, lea_vt2, pat_fg_exec, NULL, 3u, &fg_exec_pos)) return false;
        if (!sb_read_u32(mod, fg_exec_pos + 3u, &out->app_fg_exec_off)) return false;

        /* gpui_fut_size & rust_alloc: mov ecx, imm32; mov edx, 8; call rust_alloc */
        static const uint8_t pat_alloc[11] = { 0xB9, 0,0,0,0, 0xBA, 0x08,0x00,0x00,0x00, 0xE8 };
        static const uint8_t msk_alloc[11] = { 1,    0,0,0,0, 1,    1,   1,   1,   1,    1 };
        uint32_t alloc_pos = 0;
        int32_t alloc_rel = 0;
        if (!sb_find_pattern_last(mod, gt_new_beg, lea_vt2, pat_alloc, msk_alloc, sizeof(pat_alloc), &alloc_pos)) return false;
        if (!sb_read_u32(mod, alloc_pos + 1u, &out->gpui_fut_size)) return false;
        if (!sb_read_i32(mod, alloc_pos + 11u, &alloc_rel)) return false;
        out->rust_alloc = sb_follow_jmp(mod, (uint32_t)((int64_t)alloc_pos + 15LL + (int64_t)alloc_rel));

        /* app_fg_rc_off: mov rdi, [r15 + imm32] (49 8b bf <u32>) */
        static const uint8_t pat_fg_rc[3] = { 0x49, 0x8B, 0xBF };
        uint32_t fg_rc_pos = 0;
        if (!sb_find_pattern_last(mod, gt_new_beg, alloc_pos, pat_fg_rc, NULL, 3u, &fg_rc_pos)) return false;
        if (!sb_read_u32(mod, fg_rc_pos + 3u, &out->app_fg_rc_off)) return false;

        /* fp_loc2 & async_app_new: lea r12, [rip+rel] (4c 8d 25 <i32>) before app_fg_rc */
        static const uint8_t pat_loc2[3] = { 0x4C, 0x8D, 0x25 };
        uint32_t loc2_search_beg = (fg_rc_pos > gt_new_beg + 0x60u) ? (fg_rc_pos - 0x60u) : gt_new_beg;
        uint32_t loc2_pos = 0;
        int32_t loc2_rel = 0;
        if (!sb_find_pattern_last(mod, loc2_search_beg, fg_rc_pos, pat_loc2, NULL, 3u, &loc2_pos)) return false;
        if (!sb_read_i32(mod, loc2_pos + 3u, &loc2_rel)) return false;
        out->fp_loc2 = (uint32_t)((int64_t)loc2_pos + 7LL + (int64_t)loc2_rel);
        SbCall aa_calls[4];
        if (sb_list_calls(mod, loc2_pos + 7u, loc2_pos + 0x28u, aa_calls, 4, false) < 1u) return false;
        out->async_app_new = sb_follow_jmp(mod, aa_calls[0].target_rva);

        /* fp_loc1 & spawn_fp_tokio: lea rcx, [rip+rel] (48 8d 0d <i32>) before loc2 */
        static const uint8_t pat_loc1[3] = { 0x48, 0x8D, 0x0D };
        uint32_t loc1_search_beg = (loc2_pos > gt_new_beg + 0xA0u) ? (loc2_pos - 0xA0u) : gt_new_beg;
        uint32_t loc1_pos = 0;
        int32_t loc1_rel = 0;
        if (!sb_find_pattern_last(mod, loc1_search_beg, loc2_pos, pat_loc1, NULL, 3u, &loc1_pos)) return false;
        if (!sb_read_i32(mod, loc1_pos + 3u, &loc1_rel)) return false;
        out->fp_loc1 = (uint32_t)((int64_t)loc1_pos + 7LL + (int64_t)loc1_rel);
        SbCall tk_calls[4];
        if (sb_list_calls(mod, loc1_pos + 7u, loc1_pos + 0x28u, tk_calls, 4, false) < 1u) return false;
        out->spawn_fp_tokio = sb_follow_jmp(mod, tk_calls[0].target_rva);

        /* tokio_fut_size inside spawn_fp_tokio: mov r8d, imm32 (41 b8 <u32>) */
        uint32_t sp_beg = 0, sp_end = 0;
        if (!sb_find_func(mod, out->spawn_fp_tokio, &sp_beg, &sp_end)) return false;
        static const uint8_t pat_r8d[2] = { 0x41, 0xB8 };
        uint32_t r8d_pos = 0;
        if (!sb_find_pattern(mod, sp_beg, sp_end, pat_r8d, NULL, 2u, &r8d_pos)) return false;
        if (!sb_read_u32(mod, r8d_pos + 2u, &out->tokio_fut_size)) return false;

        /* self_stack_off, self_media_format_off, get_tokio_h1 */
        static const uint8_t pat_lea_rcx_rbp[3] = { 0x48, 0x8D, 0x8D };
        uint32_t self_search_beg = (loc1_pos > gt_new_beg + 0x60u) ? (loc1_pos - 0x60u) : gt_new_beg;
        uint32_t self_lea = 0, self_stack_off = 0;
        if (!sb_find_pattern_last(mod, self_search_beg, loc1_pos, pat_lea_rcx_rbp, NULL, 3u, &self_lea)) return false;
        if (!sb_read_u32(mod, self_lea + 3u, &self_stack_off)) return false;
        if (task_stack_off <= self_stack_off) return false;
        out->self_fp_task_off = task_stack_off - self_stack_off;

        static const uint8_t pat_mf[3] = { 0x40, 0x8A, 0xB1 };
        uint32_t mf_pos = 0;
        if (!sb_find_pattern(mod, self_lea, loc1_pos, pat_mf, NULL, 3u, &mf_pos)) return false;
        if (!sb_read_u32(mod, mf_pos + 3u, &out->self_media_format_off)) return false;

        SbCall h_calls[4];
        if (sb_list_calls(mod, self_lea, loc1_pos, h_calls, 4, false) < 1u) return false;
        uint32_t get_tokio_handle = sb_follow_jmp(mod, h_calls[0].target_rva);
        SbCall h1_calls[4];
        if (sb_list_calls(mod, get_tokio_handle, get_tokio_handle + 0x20u, h1_calls, 4, false) < 1u) return false;
        out->get_tokio_h1 = sb_follow_jmp(mod, h1_calls[0].target_rva);

        /* read_cached_fp: last call right before `cmp qword [rbp+disp], -1; je` */
        static const uint8_t pat_cmp_none[10] = { 0x48, 0x83, 0xBD, 0,0,0,0, 0xFF, 0x0F, 0x84 };
        static const uint8_t msk_cmp_none[10] = { 1,    1,    1,    0,0,0,0, 1,    1,    1 };
        uint32_t cmp_pos = 0;
        if (!sb_find_pattern_last(mod, gt_new_beg, self_lea, pat_cmp_none, msk_cmp_none, sizeof(pat_cmp_none), &cmp_pos)) return false;
        SbCall rcf_calls[4];
        size_t nrcf = sb_list_calls(mod, cmp_pos - 8u, cmp_pos, rcf_calls, 4, false);
        if (nrcf < 1u) return false;
        out->read_cached_fp = sb_follow_jmp(mod, rcf_calls[nrcf - 1u].target_rva);
        uint32_t rcf_site = rcf_calls[nrcf - 1u].site_rva;

        /* gif_tab_search: `mov r8b, 4; xor r9d, r9d; call gif_tab_search` before read_cached_fp */
        static const uint8_t pat_srch[7] = { 0x41, 0xB0, 0x04, 0x45, 0x31, 0xC9, 0xE8 };
        uint32_t srch_pos = 0;
        int32_t srch_rel = 0;
        if (!sb_find_pattern_last(mod, gt_new_beg, rcf_site, pat_srch, NULL, sizeof(pat_srch), &srch_pos)) return false;
        if (!sb_read_i32(mod, srch_pos + 7u, &srch_rel)) return false;
        out->gif_tab_search = sb_follow_jmp(mod, (uint32_t)((int64_t)srch_pos + 11LL + (int64_t)srch_rel));

        /* string_clone inside gif_tab_search */
        uint32_t gs_beg = 0, gs_end = 0;
        if (!sb_find_func(mod, out->gif_tab_search, &gs_beg, &gs_end)) return false;
        static const uint8_t pat_qref[7] = { 0x48, 0x8D, 0x93, 0x58, 0x01, 0x00, 0x00 };
        uint32_t qref_pos = 0;
        if (!sb_find_pattern(mod, gs_beg, gs_end, pat_qref, NULL, sizeof(pat_qref), &qref_pos)) return false;
        SbCall cl_calls[4];
        if (sb_list_calls(mod, qref_pos, (qref_pos + 0x24u < gs_end ? qref_pos + 0x24u : gs_end),
                          cl_calls, 4, false) < 1u) return false;
        out->string_clone = sb_follow_jmp(mod, cl_calls[0].target_rva);

        /* gif_tab_update: caller of gif_tab_search != gif_tab_new */
        SbXref sc_xrefs[16];
        size_t nsc = sb_find_call_xrefs(mod, &out->gif_tab_search, 1u, sc_xrefs, 16);
        for (size_t i = 0; i < nsc; i++) {
            if (sc_xrefs[i].fn_beg && sc_xrefs[i].fn_beg != gt_new_beg) {
                out->gif_tab_update = sc_xrefs[i].fn_beg;
                break;
            }
        }
        if (!out->gif_tab_update) return false;

        /* self_mode_off & self_query_off in first 0x60 bytes of gif_tab_update */
        static const uint8_t pat_mode[8] = { 0x80, 0xB9, 0,0,0,0, 0x04, 0x75 };
        static const uint8_t msk_mode[8] = { 1,    1,    0,0,0,0, 1,    1 };
        uint32_t mode_pos = 0;
        if (!sb_find_pattern(mod, out->gif_tab_update, out->gif_tab_update + 0x60u,
                             pat_mode, msk_mode, sizeof(pat_mode), &mode_pos)) return false;
        if (!sb_read_u32(mod, mode_pos + 2u, &out->self_mode_off)) return false;

        static const uint8_t pat_qry[3] = { 0x49, 0x8D, 0x96 };
        uint32_t qry_pos = 0;
        if (!sb_find_pattern(mod, out->gif_tab_update, out->gif_tab_update + 0x60u,
                             pat_qry, NULL, 3u, &qry_pos)) return false;
        if (!sb_read_u32(mod, qry_pos + 3u, &out->self_query_off)) return false;
    }

    out->ver = GS_SCAN_VER;
    out->tds = mod->timestamp;
    out->img_size = mod->size_of_image;
    return gs_scan_valid(mod, out);
}

static inline int gs_scan_to_json(const GsScan* s, char* buf, size_t cap) {
    if (!s || !buf || cap < 2048u) return 0;
    int n = snprintf(buf, cap,
        "{\"ver\":%u,\"tds\":%u,\"img_size\":%u,"
        "\"lc\":%u,\"lsr\":%u,\"ln\":%u,\"lid\":%u,\"lsm\":%u,\"lmm\":%u,\"lpc\":%u,\"lah\":%u,"
        "\"rcf\":%u,\"gtn\":%u,\"gtu\":%u,\"gts\":%u,\"scl\":%u,\"aue\":%u,\"gth\":%u,\"sft\":%u,"
        "\"aan\":%u,\"ral\":%u,\"gst\":%u,\"dtk\":%u,\"fvt\":%u,\"fl1\":%u,\"fl2\":%u,"
        "\"tfs\":%u,\"gfs\":%u,\"mfo\":%u,\"fto\":%u,\"mdo\":%u,\"qyo\":%u,\"aro\":%u,\"aeo\":%u,"
        "\"dsm\":%u,\"dsz\":%u,\"din\":%u,\"hh\":%u,\"lg\":%u,\"md\":%u,"
        "\"stb\":%u,\"dsp\":%u,\"ai\":%u,\"jc\":%u,\"fg\":%u,\"fs\":%u,"
        "\"bg\":%u,\"bc\":%u,\"tc\":%u,\"fz\":%u,\"lh\":%u,\"fw\":%u,\"mc\":%u,\"ox\":%u,"
        "\"g0\":%u,\"g1\":%u,\"m0\":%u,\"m1\":%u,"
        "\"p0\":%u,\"p1\":%u,\"p2\":%u,\"p3\":%u,"
        "\"mg0\":%u,\"mg1\":%u,\"mg2\":%u,\"mg3\":%u,"
        "\"b0\":%u,\"b1\":%u,\"b2\":%u,\"b3\":%u,"
        "\"r0\":%u,\"r1\":%u,\"r2\":%u,\"r3\":%u}",
        s->ver, s->tds, s->img_size,
        s->ley_el_child, s->ley_sb_add_ret, s->ley_el_new, s->ley_el_id,
        s->ley_el_style_mut, s->ley_el_make_mut, s->ley_el_push_child, s->ley_attach_handlers,
        s->read_cached_fp, s->gif_tab_new, s->gif_tab_update, s->gif_tab_search,
        s->string_clone, s->app_update_entity, s->get_tokio_h1, s->spawn_fp_tokio,
        s->async_app_new, s->rust_alloc, s->gpui_spawn_task, s->drop_task,
        s->fp_future_vtbl, s->fp_loc1, s->fp_loc2,
        s->tokio_fut_size, s->gpui_fut_size, s->self_media_format_off, s->self_fp_task_off,
        s->self_mode_off, s->self_query_off, s->app_fg_rc_off, s->app_fg_exec_off,
        s->div_style_mut, s->div_size, s->div_interactivity,
        s->hitbox_is_hovered, s->listener_grow, s->mouse_down_listeners,
        s->style_bytes, s->display, s->align_items, s->justify_content, s->flex_grow, s->flex_shrink,
        s->background, s->border_color, s->text_color, s->font_size, s->line_height, s->font_weight,
        s->mouse_cursor, s->overflow_x,
        s->gap[0], s->gap[1], s->min_size[0], s->min_size[1],
        s->padding[0], s->padding[1], s->padding[2], s->padding[3],
        s->margin[0], s->margin[1], s->margin[2], s->margin[3],
        s->border_widths[0], s->border_widths[1], s->border_widths[2], s->border_widths[3],
        s->corner_radii[0], s->corner_radii[1], s->corner_radii[2], s->corner_radii[3]);
    return (n > 0 && (size_t)n < cap) ? n : 0;
}

static inline bool gs_scan_from_json(const char* s, size_t len, const SbModule* mod, GsScan* out) {
    memset(out, 0, sizeof(*out));
    if (!s || len == 0 || !mod) return false;
    uint64_t v = 0;
    #define GS_J(k, field) do { if (!sb_json_get_u64(s, 0, len, (k), &v)) return false; out->field = (uint32_t)v; } while (0)
    GS_J("ver", ver); GS_J("tds", tds); GS_J("img_size", img_size);
    GS_J("lc", ley_el_child); GS_J("lsr", ley_sb_add_ret); GS_J("ln", ley_el_new); GS_J("lid", ley_el_id);
    GS_J("lsm", ley_el_style_mut); GS_J("lmm", ley_el_make_mut); GS_J("lpc", ley_el_push_child);
    GS_J("lah", ley_attach_handlers);
    GS_J("rcf", read_cached_fp); GS_J("gtn", gif_tab_new); GS_J("gtu", gif_tab_update); GS_J("gts", gif_tab_search);
    GS_J("scl", string_clone); GS_J("aue", app_update_entity); GS_J("gth", get_tokio_h1); GS_J("sft", spawn_fp_tokio);
    GS_J("aan", async_app_new); GS_J("ral", rust_alloc); GS_J("gst", gpui_spawn_task); GS_J("dtk", drop_task);
    GS_J("fvt", fp_future_vtbl); GS_J("fl1", fp_loc1); GS_J("fl2", fp_loc2);
    GS_J("tfs", tokio_fut_size); GS_J("gfs", gpui_fut_size); GS_J("mfo", self_media_format_off);
    GS_J("fto", self_fp_task_off); GS_J("mdo", self_mode_off); GS_J("qyo", self_query_off);
    GS_J("aro", app_fg_rc_off); GS_J("aeo", app_fg_exec_off);
    GS_J("dsm", div_style_mut); GS_J("dsz", div_size); GS_J("din", div_interactivity);
    GS_J("hh", hitbox_is_hovered); GS_J("lg", listener_grow); GS_J("md", mouse_down_listeners);
    GS_J("stb", style_bytes); GS_J("dsp", display); GS_J("ai", align_items); GS_J("jc", justify_content);
    GS_J("fg", flex_grow); GS_J("fs", flex_shrink);
    GS_J("bg", background); GS_J("bc", border_color); GS_J("tc", text_color);
    GS_J("fz", font_size); GS_J("lh", line_height); GS_J("fw", font_weight);
    GS_J("mc", mouse_cursor); GS_J("ox", overflow_x);
    GS_J("g0", gap[0]); GS_J("g1", gap[1]); GS_J("m0", min_size[0]); GS_J("m1", min_size[1]);
    GS_J("p0", padding[0]); GS_J("p1", padding[1]); GS_J("p2", padding[2]); GS_J("p3", padding[3]);
    GS_J("mg0", margin[0]); GS_J("mg1", margin[1]); GS_J("mg2", margin[2]); GS_J("mg3", margin[3]);
    GS_J("b0", border_widths[0]); GS_J("b1", border_widths[1]); GS_J("b2", border_widths[2]); GS_J("b3", border_widths[3]);
    GS_J("r0", corner_radii[0]); GS_J("r1", corner_radii[1]); GS_J("r2", corner_radii[2]); GS_J("r3", corner_radii[3]);
    #undef GS_J
    return gs_scan_valid(mod, out);
}

#endif /* GS_SCAN_H */
