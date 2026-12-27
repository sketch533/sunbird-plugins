#ifndef IZ_SCAN_H
#define IZ_SCAN_H

#include "sb_scan.h"
#include "sb_d3d_scan.h"

#define IZ_SCAN_VER  1u
#define IZ_CACHE_KEY "iz_scan_v1"

typedef struct IzScan {
    uint32_t ver;
    uint32_t tds;
    uint32_t img_size;
    uint32_t media_view;
    uint32_t media_mouse_down;
    uint32_t media_mouse_up;
    uint32_t hitbox_hovered;
    uint32_t viewer_zoom_off;
    uint32_t app_propagate_off;
    uint32_t renderer_ctx_off;
    uint32_t renderer_rtv_off;
    uint32_t renderer_damage_off;
} IzScan;

static inline bool iz_scan_valid(const SbModule* mod, const IzScan* s) {
    if (!mod || !s) return false;
    if (s->ver != IZ_SCAN_VER) return false;
    if (s->tds != mod->timestamp || s->img_size != mod->size_of_image) return false;
    if (!sb_in_text(mod, s->media_view) || !sb_in_text(mod, s->media_mouse_down) ||
        !sb_in_text(mod, s->media_mouse_up) || !sb_in_text(mod, s->hitbox_hovered)) {
        return false;
    }
    if (s->viewer_zoom_off < 0x100u || s->viewer_zoom_off >= 0x1000u) return false;
    if (s->app_propagate_off < 0x200u || s->app_propagate_off >= 0x1000u) return false;
    if (s->renderer_ctx_off < 0x100u || s->renderer_ctx_off >= 0x8000u) return false;
    if (s->renderer_rtv_off >= 0x8000u || s->renderer_damage_off >= 0x8000u) return false;
    return true;
}

static inline bool iz_find_stop_prop_off(const SbModule* mod, uint32_t cb, uint32_t ce, uint32_t* out_off) {
    if (!mod || ce <= cb) return false;
    uint32_t span = ce - cb;
    const uint8_t* b = sb_rva_ptr(mod, cb, span);
    if (!b) return false;
    for (uint32_t i = 0; i + 7u <= span; i++) {
        /* mov byte ptr [reg + disp32], 0 => C6 (0x80..0x87) disp32 00 */
        if (b[i] == 0xC6 && (b[i + 1] & 0xF8u) == 0x80u && b[i + 6] == 0x00) {
            uint32_t disp = 0;
            memcpy(&disp, b + i + 2, 4);
            if (disp >= 0x400u && disp <= 0x900u) {
                *out_off = disp;
                return true;
            }
        }
    }
    return false;
}

static inline bool iz_inspect_registrar(const SbModule* mod, uint32_t fn_rva,
                                        uint32_t* out_vec_off, uint32_t* out_closure,
                                        uint32_t* out_prop_off) {
    uint32_t fb = 0, fe = 0;
    if (!sb_find_func(mod, fn_rva, &fb, &fe) || fe <= fb || (fe - fb) > 0x140u) {
        return false;
    }
    uint32_t span = fe - fb;
    const uint8_t* b = sb_rva_ptr(mod, fb, span);
    if (!b) return false;

    /* Find Vec cap/len check: 48 8B [80..BF] cap:u32, 48 3B [80..BF] len:u32 where cap == len + 0x10 */
    uint32_t vec_off = 0;
    for (uint32_t i = 0; i + 14u <= span; i++) {
        if (b[i] == 0x48 && b[i + 1] == 0x8B && (b[i + 2] & 0xC0u) == 0x80u &&
            b[i + 7] == 0x48 && b[i + 8] == 0x3B && (b[i + 9] & 0xC0u) == 0x80u) {
            uint32_t cap_off = 0, len_off = 0;
            memcpy(&cap_off, b + i + 3, 4);
            memcpy(&len_off, b + i + 10, 4);
            if (cap_off == len_off + 0x10u && len_off >= 0x100u && len_off <= 0x400u) {
                vec_off = len_off;
                break;
            }
        }
    }
    if (vec_off == 0) return false;

    static const uint8_t pat_phase[5] = { 0x45, 0x84, 0xC0, 0x0F, 0x85 };
    static const uint8_t pat_btn[3]   = { 0x8A, 0x42, 0x10 };

    for (uint32_t i = 0; i + 7u <= span; i++) {
        if ((b[i] == 0x48 || b[i] == 0x4C) && b[i + 1] == 0x8D && (b[i + 2] & 0xC7u) == 0x05u) {
            int32_t disp = 0;
            memcpy(&disp, b + i + 3, 4);
            uint32_t vt_rva = (uint32_t)((int64_t)(fb + i) + 7LL + (int64_t)disp);
            if (!sb_in_rdata(mod, vt_rva)) continue;
            uint32_t slot4 = 0;
            if (!sb_read_vtable_rva(mod, vt_rva, 4, &slot4)) continue;
            uint32_t cl = sb_follow_jmp(mod, slot4);
            uint32_t cb = 0, ce = 0;
            if (!sb_in_text(mod, cl) || !sb_find_func(mod, cl, &cb, &ce)) continue;
            uint32_t csz = ce - cb;
            if (csz < 0x100u || csz > 0x300u) continue;
            if (!sb_find_pattern(mod, cb, ce, pat_phase, NULL, sizeof(pat_phase), NULL)) continue;
            if (!sb_find_pattern(mod, cb, ce, pat_btn, NULL, sizeof(pat_btn), NULL)) continue;

            *out_vec_off = vec_off;
            *out_closure = cb;
            *out_prop_off = 0;
            iz_find_stop_prop_off(mod, cb, ce, out_prop_off);
            return true;
        }
    }
    return false;
}

typedef struct IzRegHit {
    uint32_t vec_off;
    uint32_t closure;
    uint32_t prop_off;
} IzRegHit;

static inline bool iz_scan_resolve(const SbModule* mod, const SbLocators* loc, IzScan* out) {
    memset(out, 0, sizeof(*out));
    if (!mod || !loc || !sb_sec_has(&mod->text) || !sb_sec_has(&mod->rdata) || mod->pdata_count == 0) {
        return false;
    }

    /* 1. viewer_zoom_off from media_viewer::set_zoom */
    uint32_t set_zoom = 0;
    if (!sb_loc_get_rva(loc, mod, "media_viewer::set_zoom", "func", &set_zoom)) {
        /* fallback: locator value itself is Ok: <u64> */
        size_t ok_s = 0, ok_e = 0;
        if (!sb_loc_get_ok(loc, "media_viewer::set_zoom", &ok_s, &ok_e)) return false;
        char tmp[32];
        size_t n = ok_e - ok_s;
        if (n == 0 || n >= sizeof(tmp)) return false;
        memcpy(tmp, loc->buf + ok_s, n);
        tmp[n] = '\0';
        uint64_t va = strtoull(tmp, NULL, 10);
        if (va < loc->saved_base) return false;
        uint64_t rva = (va - loc->saved_base) + (uint64_t)mod->first_sec_va;
        if (!sb_in_text(mod, (uint32_t)rva)) return false;
        set_zoom = (uint32_t)rva;
    }
    uint32_t sz_b = 0, sz_e = 0;
    if (!sb_find_func(mod, set_zoom, &sz_b, &sz_e) || sz_e <= sz_b) return false;
    {
        uint32_t span = sz_e - sz_b;
        const uint8_t* b = sb_rva_ptr(mod, sz_b, span);
        if (!b) return false;
        uint32_t loads[16] = {0}, stores[16] = {0};
        size_t nl = 0, ns = 0;
        for (uint32_t i = 0; i + 8u <= span; i++) {
            if (b[i] == 0xF3 && b[i + 1] == 0x0F && (b[i + 2] == 0x10 || b[i + 2] == 0x11) &&
                (b[i + 3] & 0xC0u) == 0x80u) {
                uint32_t d = 0;
                memcpy(&d, b + i + 4, 4);
                if (d >= 0x100u && d < 0x1000u) {
                    if (b[i + 2] == 0x10 && nl < 16) loads[nl++] = d;
                    if (b[i + 2] == 0x11 && ns < 16) stores[ns++] = d;
                }
            }
        }
        for (size_t i = 0; i < ns && out->viewer_zoom_off == 0; i++) {
            for (size_t j = 0; j < nl; j++) {
                if (stores[i] == loads[j]) {
                    out->viewer_zoom_off = stores[i];
                    break;
                }
            }
        }
        if (out->viewer_zoom_off == 0) return false;
    }

    /* 2. media_view: unique function referencing both "media-viewer-media" and "media-viewer-image-menu" */
    uint32_t mv_rvas[8] = {0}, im_rvas[8] = {0};
    size_t n_mv = sb_find_str_rdata(mod, "media-viewer-media", mv_rvas, 8);
    size_t n_im = sb_find_str_rdata(mod, "media-viewer-image-menu", im_rvas, 8);
    if (n_mv == 0 || n_im == 0) return false;

    uint32_t tgts[16];
    size_t nt = 0;
    for (size_t i = 0; i < n_mv && nt < 16; i++) tgts[nt++] = mv_rvas[i];
    for (size_t i = 0; i < n_im && nt < 16; i++) tgts[nt++] = im_rvas[i];

    SbXref xrefs[64];
    size_t nx = sb_find_lea_xrefs(mod, tgts, nt, xrefs, 64);

    typedef struct FnSeen { uint32_t fb, fe; uint8_t mask; } FnSeen;
    FnSeen fns[32];
    size_t nfn = 0;
    for (size_t i = 0; i < nx; i++) {
        uint32_t fb = xrefs[i].fn_beg, fe = xrefs[i].fn_end;
        if (fb == 0 || fe <= fb || (fe - fb) < 0x800u) continue;
        uint8_t bit = 0;
        for (size_t k = 0; k < n_mv; k++) if (mv_rvas[k] == xrefs[i].target_rva) { bit = 1; break; }
        if (!bit) for (size_t k = 0; k < n_im; k++) if (im_rvas[k] == xrefs[i].target_rva) { bit = 2; break; }
        if (!bit) continue;
        size_t idx = nfn;
        for (size_t k = 0; k < nfn; k++) {
            if (fns[k].fb == fb) { idx = k; break; }
        }
        if (idx == nfn && nfn < 32) {
            fns[nfn].fb = fb;
            fns[nfn].fe = fe;
            fns[nfn].mask = 0;
            nfn++;
        }
        if (idx < nfn) fns[idx].mask |= bit;
    }

    uint32_t mv_beg = 0, mv_end = 0;
    for (size_t k = 0; k < nfn; k++) {
        if (fns[k].mask == 3) {
            if (mv_beg != 0 && mv_beg != fns[k].fb) return false;
            mv_beg = fns[k].fb;
            mv_end = fns[k].fe;
        }
    }
    if (mv_beg == 0) return false;
    out->media_view = mv_beg;

    /* 3. media_mouse_down, media_mouse_up, app_propagate_off via calls from media_view (depth 2) */
    SbCall c1[192];
    size_t nc1 = sb_list_calls(mod, mv_beg, mv_end, c1, 192, true);
    IzRegHit hits[16];
    size_t nhits = 0;

    for (size_t i = 0; i < nc1 && nhits < 16; i++) {
        uint32_t t1 = sb_follow_jmp(mod, c1[i].target_rva);
        uint32_t vo = 0, cl = 0, po = 0;
        if (iz_inspect_registrar(mod, t1, &vo, &cl, &po)) {
            bool dup = false;
            for (size_t h = 0; h < nhits; h++) if (hits[h].closure == cl) { dup = true; break; }
            if (!dup) {
                hits[nhits].vec_off = vo;
                hits[nhits].closure = cl;
                hits[nhits].prop_off = po;
                nhits++;
            }
            continue;
        }
        uint32_t b1 = 0, e1 = 0;
        if (sb_find_func(mod, t1, &b1, &e1) && e1 > b1 && (e1 - b1) <= 0xA0u) {
            SbCall c2[16];
            size_t nc2 = sb_list_calls(mod, b1, e1, c2, 16, true);
            for (size_t j = 0; j < nc2 && nhits < 16; j++) {
                uint32_t t2 = sb_follow_jmp(mod, c2[j].target_rva);
                if (iz_inspect_registrar(mod, t2, &vo, &cl, &po)) {
                    bool dup = false;
                    for (size_t h = 0; h < nhits; h++) if (hits[h].closure == cl) { dup = true; break; }
                    if (!dup) {
                        hits[nhits].vec_off = vo;
                        hits[nhits].closure = cl;
                        hits[nhits].prop_off = po;
                        nhits++;
                    }
                }
            }
        }
    }

    int down_idx = -1;
    for (size_t i = 0; i < nhits; i++) {
        if (hits[i].prop_off != 0) {
            if (down_idx >= 0) return false;
            down_idx = (int)i;
        }
    }
    if (down_idx < 0) return false;
    out->media_mouse_down = hits[down_idx].closure;
    out->app_propagate_off = hits[down_idx].prop_off;

    uint32_t want_up_vec = hits[down_idx].vec_off + 0x18u;
    int up_idx = -1;
    for (size_t i = 0; i < nhits; i++) {
        if ((int)i == down_idx) continue;
        if (hits[i].vec_off == want_up_vec && hits[i].prop_off == 0) {
            if (up_idx >= 0) return false;
            up_idx = (int)i;
        }
    }
    if (up_idx < 0) return false;
    out->media_mouse_up = hits[up_idx].closure;

    /* 4. hitbox_hovered: first call inside media_mouse_down */
    uint32_t db = 0, de = 0;
    if (!sb_find_func(mod, out->media_mouse_down, &db, &de)) return false;
    SbCall dcalls[4];
    if (sb_list_calls(mod, db, de, dcalls, 4, false) < 1) return false;
    uint32_t hh = sb_follow_jmp(mod, dcalls[0].target_rva);
    uint32_t hb = 0, he = 0;
    if (!sb_in_text(mod, hh) || !sb_find_func(mod, hh, &hb, &he)) return false;
    uint32_t hsz = he - hb;
    if (hsz < 0x40u || hsz > 0x200u) return false;
    out->hitbox_hovered = hh;

    /* 5. D3D11 renderer offsets */
    SbD3dOffsets d3d;
    if (!sb_d3d_scan_resolve(mod, loc, &d3d)) return false;
    out->renderer_ctx_off = d3d.ctx_off;
    out->renderer_rtv_off = d3d.rtv_off;
    out->renderer_damage_off = d3d.damage_off;

    out->ver = IZ_SCAN_VER;
    out->tds = mod->timestamp;
    out->img_size = mod->size_of_image;
    return iz_scan_valid(mod, out);
}

static inline int iz_scan_to_json(const IzScan* s, char* buf, size_t cap) {
    if (!s || !buf || cap < 192u) return 0;
    int n = snprintf(buf, cap,
        "{\"ver\":%u,\"tds\":%u,\"img_size\":%u,\"mv\":%u,\"md\":%u,\"mu\":%u,\"hh\":%u,"
        "\"vz\":%u,\"ap\":%u,\"ctx\":%u,\"rtv\":%u,\"dmg\":%u}",
        s->ver, s->tds, s->img_size, s->media_view, s->media_mouse_down, s->media_mouse_up,
        s->hitbox_hovered, s->viewer_zoom_off, s->app_propagate_off,
        s->renderer_ctx_off, s->renderer_rtv_off, s->renderer_damage_off);
    return (n > 0 && (size_t)n < cap) ? n : 0;
}

static inline bool iz_scan_from_json(const char* s, size_t len, const SbModule* mod, IzScan* out) {
    memset(out, 0, sizeof(*out));
    if (!s || len == 0 || !mod) return false;
    uint64_t v = 0;
    if (!sb_json_get_u64(s, 0, len, "ver", &v)) return false; out->ver = (uint32_t)v;
    if (!sb_json_get_u64(s, 0, len, "tds", &v)) return false; out->tds = (uint32_t)v;
    if (!sb_json_get_u64(s, 0, len, "img_size", &v)) return false; out->img_size = (uint32_t)v;
    if (!sb_json_get_u64(s, 0, len, "mv", &v)) return false; out->media_view = (uint32_t)v;
    if (!sb_json_get_u64(s, 0, len, "md", &v)) return false; out->media_mouse_down = (uint32_t)v;
    if (!sb_json_get_u64(s, 0, len, "mu", &v)) return false; out->media_mouse_up = (uint32_t)v;
    if (!sb_json_get_u64(s, 0, len, "hh", &v)) return false; out->hitbox_hovered = (uint32_t)v;
    if (!sb_json_get_u64(s, 0, len, "vz", &v)) return false; out->viewer_zoom_off = (uint32_t)v;
    if (!sb_json_get_u64(s, 0, len, "ap", &v)) return false; out->app_propagate_off = (uint32_t)v;
    if (!sb_json_get_u64(s, 0, len, "ctx", &v)) return false; out->renderer_ctx_off = (uint32_t)v;
    if (!sb_json_get_u64(s, 0, len, "rtv", &v)) return false; out->renderer_rtv_off = (uint32_t)v;
    if (!sb_json_get_u64(s, 0, len, "dmg", &v)) return false; out->renderer_damage_off = (uint32_t)v;
    return iz_scan_valid(mod, out);
}

#endif /* IZ_SCAN_H */
