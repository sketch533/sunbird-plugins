#ifndef GS_SCAN_H
#define GS_SCAN_H

#include "sb_scan.h"

#define GS_SCAN_VER  7u
#define GS_CACHE_KEY "gs_scan_v7"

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

    out->ver = GS_SCAN_VER;
    out->tds = mod->timestamp;
    out->img_size = mod->size_of_image;
    return gs_scan_valid(mod, out);
}

static inline int gs_scan_to_json(const GsScan* s, char* buf, size_t cap) {
    if (!s || !buf || cap < 1024u) return 0;
    int n = snprintf(buf, cap,
        "{\"ver\":%u,\"tds\":%u,\"img_size\":%u,"
        "\"lc\":%u,\"lsr\":%u,\"ln\":%u,\"lid\":%u,\"lsm\":%u,\"lmm\":%u,\"lpc\":%u,\"lah\":%u,"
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
