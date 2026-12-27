#ifndef DFG_SCAN_H
#define DFG_SCAN_H

#include "sb_scan.h"
#include "sb_d3d_scan.h"

#define DFG_SCAN_VER  1u
#define DFG_CACHE_KEY "dfg_scan_v1"

typedef struct DfgScan {
    uint32_t ver;
    uint32_t tds;
    uint32_t img_size;
    uint32_t render_gif_tile;
    uint32_t div_paint;
    uint32_t renderer_ctx_off;
    uint32_t renderer_rtv_off;
    uint32_t renderer_damage_off;
} DfgScan;

static inline bool dfg_scan_valid(const SbModule* mod, const DfgScan* s) {
    if (!mod || !s) return false;
    if (s->ver != DFG_SCAN_VER) return false;
    if (s->tds != mod->timestamp || s->img_size != mod->size_of_image) return false;
    if (!sb_in_text(mod, s->render_gif_tile) || !sb_in_text(mod, s->div_paint)) return false;
    if (s->renderer_ctx_off < 0x100u || s->renderer_ctx_off >= 0x8000u) return false;
    if (s->renderer_rtv_off >= 0x8000u || s->renderer_damage_off >= 0x8000u) return false;
    return true;
}

static inline bool dfg_scan_resolve(const SbModule* mod, const SbLocators* loc, DfgScan* out) {
    memset(out, 0, sizeof(*out));
    if (!mod || !loc || !sb_sec_has(&mod->text) || !sb_sec_has(&mod->rdata) || mod->pdata_count == 0) {
        return false;
    }

    /* 1. render_gif_tile via unique .rdata anchor "gif-star" */
    uint32_t gs_rvas[8] = {0};
    size_t n_gs = sb_find_str_rdata(mod, "gif-star", gs_rvas, 8);
    if (n_gs == 0) return false;

    SbXref xrefs[32];
    size_t nx = sb_find_lea_xrefs(mod, gs_rvas, n_gs, xrefs, 32);
    uint32_t rgt = 0;
    for (size_t i = 0; i < nx; i++) {
        uint32_t fb = xrefs[i].fn_beg;
        uint32_t fe = xrefs[i].fn_end;
        if (fb == 0 || fe <= fb || (fe - fb) < 0x800u) continue;
        if (rgt != 0 && rgt != fb) return false;
        rgt = fb;
    }
    if (rgt == 0) return false;

    /* 2. div_paint via Div vtable slot[6] from locate::gpui::gpui.div_into_any */
    uint32_t div_into_any = 0;
    if (!sb_loc_get_rva(loc, mod, "locate::gpui::gpui", "div_into_any", &div_into_any)) {
        return false;
    }
    uint32_t d_entry = sb_follow_jmp(mod, div_into_any);
    uint32_t d_beg = 0, d_end = 0;
    if (!sb_find_func(mod, d_entry, &d_beg, &d_end)) {
        d_beg = d_entry;
        d_end = d_entry + 0x100u;
    }
    static const uint8_t pat_vt[11]  = { 0x48, 0x8D, 0x05, 0,0,0,0, 0x48, 0x89, 0x46, 0x10 };
    static const uint8_t mask_vt[11] = { 1,    1,    1,    0,0,0,0, 1,    1,    1,    1    };
    uint32_t vt_hit = 0;
    if (!sb_find_pattern(mod, d_beg, d_end, pat_vt, mask_vt, sizeof(pat_vt), &vt_hit)) {
        return false;
    }
    int32_t disp = 0;
    if (!sb_read_i32(mod, vt_hit + 3u, &disp)) return false;
    uint32_t vt_rva = (uint32_t)((int64_t)vt_hit + 7LL + (int64_t)disp);
    if (!sb_in_rdata(mod, vt_rva)) return false;

    uint32_t slot6 = 0;
    if (!sb_read_vtable_rva(mod, vt_rva, 6, &slot6)) return false;
    slot6 = sb_follow_jmp(mod, slot6);
    SbCall calls[4];
    if (sb_list_calls(mod, slot6, slot6 + 0x40u, calls, 4, false) < 1) return false;
    uint32_t div_paint = sb_follow_jmp(mod, calls[0].target_rva);
    if (!sb_in_text(mod, div_paint)) return false;

    /* 3. D3D11 renderer offsets */
    SbD3dOffsets d3d;
    if (!sb_d3d_scan_resolve(mod, loc, &d3d)) return false;

    out->ver = DFG_SCAN_VER;
    out->tds = mod->timestamp;
    out->img_size = mod->size_of_image;
    out->render_gif_tile = rgt;
    out->div_paint = div_paint;
    out->renderer_ctx_off = d3d.ctx_off;
    out->renderer_rtv_off = d3d.rtv_off;
    out->renderer_damage_off = d3d.damage_off;
    return dfg_scan_valid(mod, out);
}

static inline int dfg_scan_to_json(const DfgScan* s, char* buf, size_t cap) {
    if (!s || !buf || cap < 128u) return 0;
    int n = snprintf(buf, cap,
        "{\"ver\":%u,\"tds\":%u,\"img_size\":%u,\"render_gif_tile\":%u,\"div_paint\":%u,"
        "\"ctx\":%u,\"rtv\":%u,\"dmg\":%u}",
        s->ver, s->tds, s->img_size, s->render_gif_tile, s->div_paint,
        s->renderer_ctx_off, s->renderer_rtv_off, s->renderer_damage_off);
    return (n > 0 && (size_t)n < cap) ? n : 0;
}

static inline bool dfg_scan_from_json(const char* s, size_t len, const SbModule* mod, DfgScan* out) {
    memset(out, 0, sizeof(*out));
    if (!s || len == 0 || !mod) return false;
    uint64_t v = 0;
    if (!sb_json_get_u64(s, 0, len, "ver", &v)) return false; out->ver = (uint32_t)v;
    if (!sb_json_get_u64(s, 0, len, "tds", &v)) return false; out->tds = (uint32_t)v;
    if (!sb_json_get_u64(s, 0, len, "img_size", &v)) return false; out->img_size = (uint32_t)v;
    if (!sb_json_get_u64(s, 0, len, "render_gif_tile", &v)) return false; out->render_gif_tile = (uint32_t)v;
    if (!sb_json_get_u64(s, 0, len, "div_paint", &v)) return false; out->div_paint = (uint32_t)v;
    if (!sb_json_get_u64(s, 0, len, "ctx", &v)) return false; out->renderer_ctx_off = (uint32_t)v;
    if (!sb_json_get_u64(s, 0, len, "rtv", &v)) return false; out->renderer_rtv_off = (uint32_t)v;
    if (!sb_json_get_u64(s, 0, len, "dmg", &v)) return false; out->renderer_damage_off = (uint32_t)v;
    return dfg_scan_valid(mod, out);
}

#endif /* DFG_SCAN_H */
