#ifndef GS_SCAN_H
#define GS_SCAN_H

#include "sb_scan.h"

#define GS_SCAN_VER  5u
#define GS_CACHE_KEY "gs_scan_v5"
#define GS_MAX_RETS  8u

typedef struct GsScan {
    uint32_t ver;
    uint32_t tds;
    uint32_t img_size;

    /* Hook target: locate::gpui::gpui.div_child_div + return sites after call search_bar */
    uint32_t div_child_div;
    uint32_t sb_ret_cnt;
    uint32_t sb_rets[GS_MAX_RETS];

    /* GPUI symbols */
    uint32_t caller_loc;
    uint32_t div_new;
    uint32_t div_flex;
    uint32_t div_style_mut;
    uint32_t div_into_any;
    uint32_t div_push_any;
    uint32_t str_into_any;

    /* GPUI layout offsets */
    uint32_t div_size;
    uint32_t div_children;
    uint32_t div_interactivity;
    uint32_t style_bytes;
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
    uint32_t size[2];
    uint32_t min_size[2];
    uint32_t border_widths[4];
    uint32_t corner_radii[4];

    /* Click listener symbols */
    uint32_t hitbox_is_hovered;
    uint32_t listener_grow;
    uint32_t mouse_down_listeners;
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

    if (!sb_in_text(mod, s->div_child_div)) return false;
    if (s->sb_ret_cnt < 1u || s->sb_ret_cnt > GS_MAX_RETS) return false;
    for (uint32_t i = 0; i < s->sb_ret_cnt; i++) {
        if (!sb_in_text(mod, s->sb_rets[i])) return false;
    }
    if (!sb_in_rdata(mod, s->caller_loc) ||
        !sb_in_text(mod, s->div_new) ||
        !sb_in_text(mod, s->div_flex) ||
        !sb_in_text(mod, s->div_style_mut) ||
        !sb_in_text(mod, s->div_into_any) ||
        !sb_in_text(mod, s->div_push_any) ||
        !sb_in_text(mod, s->str_into_any)) {
        return false;
    }
    if (!sb_in_text(mod, s->hitbox_is_hovered) || !sb_in_text(mod, s->listener_grow)) return false;
    if (s->div_size == 0 || s->div_size > 256u || s->div_children >= s->div_size ||
        s->div_interactivity == 0 || s->div_interactivity >= s->div_size) {
        return false;
    }
    if (s->style_bytes == 0 || s->style_bytes > 4096u ||
        s->align_items >= s->style_bytes || s->justify_content >= s->style_bytes ||
        s->flex_grow + 8u > s->style_bytes || s->flex_shrink + 8u > s->style_bytes ||
        s->background + 0x48u > s->style_bytes || s->border_color + 20u > s->style_bytes ||
        s->text_color + 20u > s->style_bytes || s->font_size + 8u > s->style_bytes ||
        s->line_height + 8u > s->style_bytes || s->font_weight + 8u > s->style_bytes ||
        s->mouse_cursor >= s->style_bytes || s->overflow_x >= s->style_bytes ||
        s->gap[0] + 8u > s->style_bytes || s->size[0] + 8u > s->style_bytes ||
        s->size[1] + 8u > s->style_bytes || s->min_size[0] + 8u > s->style_bytes ||
        s->padding[3] + 8u > s->style_bytes || s->border_widths[3] + 8u > s->style_bytes ||
        s->corner_radii[3] + 8u > s->style_bytes) {
        return false;
    }
    if (s->mouse_down_listeners == 0 || s->mouse_down_listeners > 4096u) return false;
    return true;
}

static inline void gs_add_sb_ret(GsScan* out, uint32_t ret) {
    for (uint32_t k = 0; k < out->sb_ret_cnt; k++) {
        if (out->sb_rets[k] == ret) return;
    }
    if (out->sb_ret_cnt < GS_MAX_RETS) {
        out->sb_rets[out->sb_ret_cnt++] = ret;
    }
}

static inline void gs_collect_sb_rets(const SbModule* mod, uint32_t fn_beg, uint32_t fn_end,
                                      uint32_t sb_rva, uint32_t dcd_rva, GsScan* out) {
    SbCall calls[768];
    size_t ncalls = sb_list_calls(mod, fn_beg, fn_end, calls, 768, false);
    for (size_t i = 0; i < ncalls; i++) {
        if (calls[i].target_rva != sb_rva) continue;
        for (size_t j = i + 1; j < ncalls && calls[j].site_rva - calls[i].site_rva <= 0x80u; j++) {
            if (calls[j].target_rva != dcd_rva) continue;
            gs_add_sb_ret(out, calls[j].site_rva + 5u);
            break;
        }
    }
}

/* Find return sites for both the standalone tabbed GIF picker ("gif-category-heading-tab-slot")
 * and the unified ExpressionPicker ("emoji-picker-dialog") in a single .text scan. */
static inline void gs_collect_picker_rets(const SbModule* mod, uint32_t sb_rva, GsScan* out) {
    /* Extract Div::child<SearchBar> (0x0F54A841) dynamically as the last call in search_bar. */
    uint32_t div_child_sb = 0;
    uint32_t sb_beg = 0, sb_end = 0;
    if (sb_find_func(mod, sb_rva, &sb_beg, &sb_end)) {
        SbCall sb_calls[64];
        size_t nsb = sb_list_calls(mod, sb_beg, sb_end, sb_calls, 64, false);
        if (nsb > 0) div_child_sb = sb_calls[nsb - 1u].target_rva;
    }

    uint32_t tab_rvas[4] = {0}, ep_rvas[4] = {0}, targets[8] = {0};
    size_t ntab = sb_find_str_rdata(mod, "gif-category-heading-tab-slot", tab_rvas, 4);
    size_t nep  = sb_find_str_rdata(mod, "emoji-picker-dialog", ep_rvas, 4);
    size_t ntargets = 0;
    for (size_t i = 0; i < ntab && ntargets < 8u; i++) targets[ntargets++] = tab_rvas[i];
    for (size_t i = 0; i < nep  && ntargets < 8u; i++) targets[ntargets++] = ep_rvas[i];
    if (ntargets == 0) return;

    SbXref xrefs[16];
    size_t nxref = sb_find_lea_xrefs(mod, targets, ntargets, xrefs, 16);
    SbCall calls[768];
    for (size_t x = 0; x < nxref && out->sb_ret_cnt < GS_MAX_RETS; x++) {
        if (xrefs[x].fn_end <= xrefs[x].fn_beg) continue;
        bool is_tab = false, is_ep = false;
        for (size_t i = 0; i < ntab; i++) {
            if (tab_rvas[i] == xrefs[x].target_rva) { is_tab = true; break; }
        }
        for (size_t i = 0; i < nep; i++) {
            if (ep_rvas[i] == xrefs[x].target_rva) { is_ep = true; break; }
        }
        size_t ncalls = sb_list_calls(mod, xrefs[x].fn_beg, xrefs[x].fn_end, calls, 768, false);
        if (is_tab) {
            for (size_t i = 0; i + 1u < ncalls && out->sb_ret_cnt < GS_MAX_RETS; i++) {
                if (calls[i].target_rva != out->div_child_div ||
                    calls[i + 1u].target_rva != out->div_child_div ||
                    (calls[i + 1u].site_rva - calls[i].site_rva) > 0x40u) {
                    continue;
                }
                bool has_flex = false, has_new = false;
                for (size_t b = i; b > 0; b--) {
                    uint32_t dist = calls[i].site_rva - calls[b - 1u].site_rva;
                    if (dist > 0x160u) break;
                    if (calls[b - 1u].target_rva == out->div_flex) has_flex = true;
                    if (calls[b - 1u].target_rva == out->div_new) has_new = true;
                }
                if (has_flex && has_new) {
                    gs_add_sb_ret(out, calls[i + 1u].site_rva + 5u);
                }
            }
        }
        if (is_ep && div_child_sb != 0) {
            for (size_t i = 0; i < ncalls && out->sb_ret_cnt < GS_MAX_RETS; i++) {
                if (calls[i].target_rva != div_child_sb) continue;
                for (size_t j = i + 1u; j < ncalls && (calls[j].site_rva - calls[i].site_rva) <= 0x60u; j++) {
                    if (calls[j].target_rva == out->div_child_div) {
                        gs_add_sb_ret(out, calls[j].site_rva + 5u);
                        break;
                    }
                }
            }
        }
    }
}

static inline bool gs_scan_resolve(const SbModule* mod, const SbLocators* loc, GsScan* out) {
    memset(out, 0, sizeof(*out));
    if (!mod || !loc || !sb_sec_has(&mod->text) || !sb_sec_has(&mod->rdata)) return false;

    size_t ok_s = 0, ok_e = 0;
    uint64_t v = 0;

    /* 1. gif_picker::gif_picker.render & search_bar */
    uint32_t render_rva = 0, sb_rva = 0;
    if (!sb_loc_get_rva(loc, mod, "gif_picker::gif_picker", "render", &render_rva)) return false;
    if (!sb_loc_get_rva(loc, mod, "gif_picker::gif_picker", "search_bar", &sb_rva)) return false;

    /* 2. GPUI functions */
    if (!sb_loc_get_ok(loc, "locate::gpui::gpui", &ok_s, &ok_e)) return false;
    if (!sb_json_get_u64(loc->buf, ok_s, ok_e, "caller_loc", &v) || !gs_va_to_rva(loc, mod, v, &out->caller_loc)) return false;
    if (!sb_json_get_u64(loc->buf, ok_s, ok_e, "div_new", &v) || !gs_va_to_rva(loc, mod, v, &out->div_new)) return false;
    if (!sb_json_get_u64(loc->buf, ok_s, ok_e, "div_flex", &v) || !gs_va_to_rva(loc, mod, v, &out->div_flex)) return false;
    if (!sb_json_get_u64(loc->buf, ok_s, ok_e, "div_style_mut", &v) || !gs_va_to_rva(loc, mod, v, &out->div_style_mut)) return false;
    if (!sb_json_get_u64(loc->buf, ok_s, ok_e, "div_into_any", &v) || !gs_va_to_rva(loc, mod, v, &out->div_into_any)) return false;
    if (!sb_json_get_u64(loc->buf, ok_s, ok_e, "div_push_any", &v) || !gs_va_to_rva(loc, mod, v, &out->div_push_any)) return false;
    if (!sb_json_get_u64(loc->buf, ok_s, ok_e, "div_child_div", &v) || !gs_va_to_rva(loc, mod, v, &out->div_child_div)) return false;
    if (!sb_json_get_u64(loc->buf, ok_s, ok_e, "str_into_any", &v) || !gs_va_to_rva(loc, mod, v, &out->str_into_any)) return false;

    /* Find calls to div_child_div right after call search_bar in gif_picker::render and its direct helpers */
    uint32_t fn_beg = 0, fn_end = 0;
    if (!sb_find_func(mod, render_rva, &fn_beg, &fn_end)) return false;
    gs_collect_sb_rets(mod, fn_beg, fn_end, sb_rva, out->div_child_div, out);
    SbCall ucalls[512];
    size_t nucalls = sb_list_calls(mod, fn_beg, fn_end, ucalls, 512, true);
    for (size_t i = 0; i < nucalls && out->sb_ret_cnt < GS_MAX_RETS; i++) {
        uint32_t cbeg = 0, cend = 0;
        if (!sb_find_func(mod, ucalls[i].target_rva, &cbeg, &cend)) continue;
        if (cend <= cbeg || (cend - cbeg) > 0x1000u) continue;
        if (sb_fn_calls(mod, cbeg, cend, sb_rva)) {
            gs_collect_sb_rets(mod, cbeg, cend, sb_rva, out->div_child_div, out);
        }
    }
    gs_collect_picker_rets(mod, sb_rva, out);
    if (out->sb_ret_cnt < 1u) return false;

    /* 3. GPUI layout offsets */
    if (!sb_loc_get_ok(loc, "gpui_layout::gpui_layouts", &ok_s, &ok_e)) return false;
    size_t ds = 0, de = 0, ss = 0, se = 0;
    if (!sb_json_find_field(loc->buf, ok_s, ok_e, "div", &ds, &de)) return false;
    if (!sb_json_find_field(loc->buf, ok_s, ok_e, "style", &ss, &se)) return false;

    if (!sb_json_get_u64(loc->buf, ds, de, "size", &v)) return false; out->div_size = (uint32_t)v;
    if (!sb_json_get_u64(loc->buf, ds, de, "children", &v)) return false; out->div_children = (uint32_t)v;
    if (!sb_json_get_u64(loc->buf, ds, de, "interactivity", &v)) return false; out->div_interactivity = (uint32_t)v;

    if (!sb_json_get_u64(loc->buf, ss, se, "bytes", &v)) return false; out->style_bytes = (uint32_t)v;
    if (!sb_json_get_u64(loc->buf, ss, se, "align_items", &v)) return false; out->align_items = (uint32_t)v;
    if (!sb_json_get_u64(loc->buf, ss, se, "justify_content", &v)) return false; out->justify_content = (uint32_t)v;
    if (!sb_json_get_u64(loc->buf, ss, se, "flex_grow", &v)) return false; out->flex_grow = (uint32_t)v;
    if (!sb_json_get_u64(loc->buf, ss, se, "flex_shrink", &v)) return false; out->flex_shrink = (uint32_t)v;
    if (!sb_json_get_u64(loc->buf, ss, se, "background", &v)) return false; out->background = (uint32_t)v;
    if (!sb_json_get_u64(loc->buf, ss, se, "border_color", &v)) return false; out->border_color = (uint32_t)v;
    if (!sb_json_get_u64(loc->buf, ss, se, "text_color", &v)) return false; out->text_color = (uint32_t)v;
    if (!sb_json_get_u64(loc->buf, ss, se, "font_size", &v)) return false; out->font_size = (uint32_t)v;
    if (!sb_json_get_u64(loc->buf, ss, se, "line_height", &v)) return false; out->line_height = (uint32_t)v;
    if (!sb_json_get_u64(loc->buf, ss, se, "font_weight", &v)) return false; out->font_weight = (uint32_t)v;
    if (!sb_json_get_u64(loc->buf, ss, se, "mouse_cursor", &v)) return false; out->mouse_cursor = (uint32_t)v;
    if (!sb_json_get_u64(loc->buf, ss, se, "overflow_x", &v)) return false; out->overflow_x = (uint32_t)v;

    size_t a2[2] = {0}, a4[4] = {0};
    if (!sb_json_get_u64_arr(loc->buf, ss, se, "gap", a2, 2)) return false;
    out->gap[0] = (uint32_t)a2[0]; out->gap[1] = (uint32_t)a2[1];
    if (!sb_json_get_u64_arr(loc->buf, ss, se, "size", a2, 2)) return false;
    out->size[0] = (uint32_t)a2[0]; out->size[1] = (uint32_t)a2[1];
    if (!sb_json_get_u64_arr(loc->buf, ss, se, "min_size", a2, 2)) return false;
    out->min_size[0] = (uint32_t)a2[0]; out->min_size[1] = (uint32_t)a2[1];
    if (!sb_json_get_u64_arr(loc->buf, ss, se, "padding", a4, 4)) return false;
    for (int i = 0; i < 4; i++) out->padding[i] = (uint32_t)a4[i];
    if (!sb_json_get_u64_arr(loc->buf, ss, se, "border_widths", a4, 4)) return false;
    for (int i = 0; i < 4; i++) out->border_widths[i] = (uint32_t)a4[i];
    if (!sb_json_get_u64_arr(loc->buf, ss, se, "corner_radii", a4, 4)) return false;
    for (int i = 0; i < 4; i++) out->corner_radii[i] = (uint32_t)a4[i];

    /* 4. Click listener symbols from modal::modal.dismiss */
    if (!sb_loc_get_ok(loc, "modal::modal", &ok_s, &ok_e)) return false;
    size_t dis_s = 0, dis_e = 0, lp_s = 0, lp_e = 0;
    if (!sb_json_find_field(loc->buf, ok_s, ok_e, "dismiss", &dis_s, &dis_e)) return false;
    if (!sb_json_get_u64(loc->buf, dis_s, dis_e, "hitbox_is_hovered", &v) ||
        !gs_va_to_rva(loc, mod, v, &out->hitbox_is_hovered)) return false;
    if (!sb_json_get_u64(loc->buf, dis_s, dis_e, "mouse_down_listeners", &v)) return false;
    out->mouse_down_listeners = (uint32_t)v;
    if (!sb_json_find_field(loc->buf, dis_s, dis_e, "listener_push", &lp_s, &lp_e)) return false;
    if (!sb_json_get_u64(loc->buf, lp_s, lp_e, "Grow", &v) ||
        !gs_va_to_rva(loc, mod, v, &out->listener_grow)) return false;

    out->ver = GS_SCAN_VER;
    out->tds = mod->timestamp;
    out->img_size = mod->size_of_image;
    return gs_scan_valid(mod, out);
}

static inline int gs_scan_to_json(const GsScan* s, char* buf, size_t cap) {
    if (!s || !buf || cap < 1024u) return 0;
    int n = snprintf(buf, cap,
        "{\"ver\":%u,\"tds\":%u,\"img_size\":%u,\"dcd\":%u,"
        "\"src\":%u,\"sr0\":%u,\"sr1\":%u,\"sr2\":%u,\"sr3\":%u,\"sr4\":%u,\"sr5\":%u,\"sr6\":%u,\"sr7\":%u,"
        "\"cl\":%u,\"dn\":%u,\"df\":%u,\"sm\":%u,\"ia\":%u,\"pa\":%u,\"sa\":%u,"
        "\"dsz\":%u,\"dch\":%u,\"din\":%u,\"stb\":%u,"
        "\"ai\":%u,\"jc\":%u,\"fg\":%u,\"fs\":%u,\"bg\":%u,\"bc\":%u,\"tc\":%u,"
        "\"fz\":%u,\"lh\":%u,\"fw\":%u,\"mc\":%u,\"ox\":%u,"
        "\"g0\":%u,\"g1\":%u,\"s0\":%u,\"s1\":%u,\"m0\":%u,\"m1\":%u,"
        "\"p0\":%u,\"p1\":%u,\"p2\":%u,\"p3\":%u,"
        "\"b0\":%u,\"b1\":%u,\"b2\":%u,\"b3\":%u,"
        "\"r0\":%u,\"r1\":%u,\"r2\":%u,\"r3\":%u,"
        "\"hh\":%u,\"lg\":%u,\"md\":%u}",
        s->ver, s->tds, s->img_size, s->div_child_div,
        s->sb_ret_cnt, s->sb_rets[0], s->sb_rets[1], s->sb_rets[2], s->sb_rets[3],
        s->sb_rets[4], s->sb_rets[5], s->sb_rets[6], s->sb_rets[7],
        s->caller_loc, s->div_new, s->div_flex, s->div_style_mut, s->div_into_any, s->div_push_any, s->str_into_any,
        s->div_size, s->div_children, s->div_interactivity, s->style_bytes,
        s->align_items, s->justify_content, s->flex_grow, s->flex_shrink, s->background, s->border_color, s->text_color,
        s->font_size, s->line_height, s->font_weight, s->mouse_cursor, s->overflow_x,
        s->gap[0], s->gap[1], s->size[0], s->size[1], s->min_size[0], s->min_size[1],
        s->padding[0], s->padding[1], s->padding[2], s->padding[3],
        s->border_widths[0], s->border_widths[1], s->border_widths[2], s->border_widths[3],
        s->corner_radii[0], s->corner_radii[1], s->corner_radii[2], s->corner_radii[3],
        s->hitbox_is_hovered, s->listener_grow, s->mouse_down_listeners);
    return (n > 0 && (size_t)n < cap) ? n : 0;
}

static inline bool gs_scan_from_json(const char* s, size_t len, const SbModule* mod, GsScan* out) {
    memset(out, 0, sizeof(*out));
    if (!s || len == 0 || !mod) return false;
    uint64_t v = 0;
    #define GS_J(k, field) do { if (!sb_json_get_u64(s, 0, len, (k), &v)) return false; out->field = (uint32_t)v; } while (0)
    GS_J("ver", ver); GS_J("tds", tds); GS_J("img_size", img_size); GS_J("dcd", div_child_div);
    GS_J("src", sb_ret_cnt); GS_J("sr0", sb_rets[0]); GS_J("sr1", sb_rets[1]); GS_J("sr2", sb_rets[2]); GS_J("sr3", sb_rets[3]);
    GS_J("sr4", sb_rets[4]); GS_J("sr5", sb_rets[5]); GS_J("sr6", sb_rets[6]); GS_J("sr7", sb_rets[7]);
    GS_J("cl", caller_loc); GS_J("dn", div_new); GS_J("df", div_flex); GS_J("sm", div_style_mut);
    GS_J("ia", div_into_any); GS_J("pa", div_push_any); GS_J("sa", str_into_any);
    GS_J("dsz", div_size); GS_J("dch", div_children); GS_J("din", div_interactivity); GS_J("stb", style_bytes);
    GS_J("ai", align_items); GS_J("jc", justify_content); GS_J("fg", flex_grow); GS_J("fs", flex_shrink);
    GS_J("bg", background); GS_J("bc", border_color); GS_J("tc", text_color);
    GS_J("fz", font_size); GS_J("lh", line_height); GS_J("fw", font_weight); GS_J("mc", mouse_cursor); GS_J("ox", overflow_x);
    GS_J("g0", gap[0]); GS_J("g1", gap[1]); GS_J("s0", size[0]); GS_J("s1", size[1]); GS_J("m0", min_size[0]); GS_J("m1", min_size[1]);
    GS_J("p0", padding[0]); GS_J("p1", padding[1]); GS_J("p2", padding[2]); GS_J("p3", padding[3]);
    GS_J("b0", border_widths[0]); GS_J("b1", border_widths[1]); GS_J("b2", border_widths[2]); GS_J("b3", border_widths[3]);
    GS_J("r0", corner_radii[0]); GS_J("r1", corner_radii[1]); GS_J("r2", corner_radii[2]); GS_J("r3", corner_radii[3]);
    GS_J("hh", hitbox_is_hovered); GS_J("lg", listener_grow); GS_J("md", mouse_down_listeners);
    #undef GS_J
    return gs_scan_valid(mod, out);
}

#endif /* GS_SCAN_H */
