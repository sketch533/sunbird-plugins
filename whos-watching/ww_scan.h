#ifndef WW_SCAN_H
#define WW_SCAN_H

#include "sb_scan.h"

#define WW_SCAN_VER  1u
#define WW_CACHE_KEY "ww_scan_v1"

typedef struct WwScan {
    uint32_t ver;
    uint32_t tds;
    uint32_t img_size;
    uint32_t wrap_panel_slot;
    uint32_t voice_panel_cx;
} WwScan;

static inline bool ww_scan_valid(const SbModule* mod, const WwScan* s) {
    if (!mod || !s) return false;
    if (s->ver != WW_SCAN_VER) return false;
    if (s->tds != mod->timestamp || s->img_size != mod->size_of_image) return false;
    if (!sb_in_text(mod, s->wrap_panel_slot)) return false;
    if (!sb_in_text(mod, s->voice_panel_cx)) return false;
    return true;
}

static inline bool ww_find_wrap_after_lea(const SbModule* mod, uint32_t site, uint32_t limit, uint32_t* out_fn) {
    static const uint8_t pat_len11[6] = { 0x41, 0xB8, 0x0B, 0x00, 0x00, 0x00 };
    uint32_t hit = 0;
    if (!sb_find_pattern(mod, site, site + limit, pat_len11, NULL, sizeof(pat_len11), &hit)) {
        return false;
    }
    SbCall calls[4];
    size_t nc = sb_list_calls(mod, hit, site + limit, calls, 4, false);
    if (nc == 0) return false;
    uint32_t tgt = sb_follow_jmp(mod, calls[0].target_rva);
    if (!sb_in_text(mod, tgt)) return false;
    *out_fn = tgt;
    return true;
}

static inline bool ww_scan_exe(const SbModule* mod, const SbLocators* loc, WwScan* out) {
    memset(out, 0, sizeof(*out));
    if (!mod || !sb_sec_has(&mod->text) || !sb_sec_has(&mod->rdata) || mod->pdata_count == 0) {
        return false;
    }

    uint32_t render_rva = 0, render_beg = 0, render_end = 0;
    if (loc && sb_loc_get_rva(loc, mod, "user_panel::user_panels", "render", &render_rva)) {
        sb_find_func(mod, render_rva, &render_beg, &render_end);
        if (render_beg == 0 && sb_in_text(mod, render_rva)) {
            render_beg = render_rva;
            render_end = render_rva + 0x6000u;
        }
    }

    /* 1. Filter exact "voice-panel" string RVAs in .rdata */
    uint32_t vp_raw[32] = {0};
    uint32_t vp_rvas[32] = {0};
    size_t n_raw = sb_find_str_rdata(mod, "voice-panel", vp_raw, 32);
    size_t n_vp = 0;
    for (size_t i = 0; i < n_raw; i++) {
        uint8_t next_b = 0;
        if (sb_read_u8(mod, vp_raw[i] + 11u, &next_b)) {
            if (next_b == '-' || (next_b >= 'a' && next_b <= 'z')) continue;
        }
        vp_rvas[n_vp++] = vp_raw[i];
    }
    if (n_vp == 0) return false;

    uint32_t wrap_fn = 0;
    if (render_beg != 0 && render_end > render_beg + 7u) {
        uint32_t span = render_end - render_beg;
        const uint8_t* base = sb_rva_ptr(mod, render_beg, span);
        if (base) {
            for (uint32_t i = 1; i + 6u <= span; i++) {
                if (base[i] != 0x8D) continue;
                uint8_t rex = base[i - 1u];
                if ((rex == 0x48 || rex == 0x4C) && (base[i + 1u] & 0xC7) == 0x05) {
                    int32_t disp = 0;
                    memcpy(&disp, base + i + 2u, 4);
                    uint32_t site = render_beg + i - 1u;
                    int64_t tgt64 = (int64_t)site + 7LL + (int64_t)disp;
                    bool match = false;
                    for (size_t k = 0; k < n_vp; k++) {
                        if (tgt64 == (int64_t)vp_rvas[k]) { match = true; break; }
                    }
                    if (!match) continue;
                    uint32_t cand = 0;
                    if (ww_find_wrap_after_lea(mod, site, 48u, &cand)) {
                        if (wrap_fn != 0 && wrap_fn != cand) return false;
                        wrap_fn = cand;
                    }
                }
            }
        }
    }

    if (wrap_fn == 0) {
        SbXref xrefs[32];
        size_t nx = sb_find_lea_xrefs(mod, vp_rvas, n_vp, xrefs, 32);
        for (size_t i = 0; i < nx; i++) {
            uint32_t cand = 0;
            if (ww_find_wrap_after_lea(mod, xrefs[i].site_rva, 40u, &cand)) {
                if (wrap_fn != 0 && wrap_fn != cand) return false;
                wrap_fn = cand;
            }
        }
    }
    if (wrap_fn == 0) return false;

    /* 2. Find voice_panel_cx helper inside user_panels::render */
    uint32_t cx_fn = 0;
    if (render_beg != 0 && render_end > render_beg) {
        static const uint8_t pat_cx[24] = {
            0x56, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x89, 0xCE,
            0x48, 0x89, 0xD1, 0xE8, 0x00, 0x00, 0x00, 0x00,
            0x48, 0x89, 0xF1, 0x48, 0x85, 0xC0, 0x74, 0x0A
        };
        static const uint8_t mask_cx[24] = {
            1, 1, 1, 1, 1, 1, 1, 1,
            1, 1, 1, 1, 0, 0, 0, 0,
            1, 1, 1, 1, 1, 1, 1, 1
        };
        SbCall calls[512];
        size_t nc = sb_list_calls(mod, render_beg, render_end, calls, 512, true);
        for (size_t i = 0; i < nc; i++) {
            uint32_t tgt = sb_follow_jmp(mod, calls[i].target_rva);
            uint32_t hit = 0;
            if (sb_find_pattern(mod, tgt, tgt + 24u, pat_cx, mask_cx, sizeof(pat_cx), &hit) && hit == tgt) {
                cx_fn = tgt;
                break;
            }
        }
    }
    if (cx_fn == 0) return false;

    out->ver = WW_SCAN_VER;
    out->tds = mod->timestamp;
    out->img_size = mod->size_of_image;
    out->wrap_panel_slot = wrap_fn;
    out->voice_panel_cx = cx_fn;
    return ww_scan_valid(mod, out);
}

static inline int ww_scan_to_json(const WwScan* s, char* buf, size_t cap) {
    if (!s || !buf || cap < 96u) return 0;
    int n = snprintf(buf, cap,
        "{\"ver\":%u,\"tds\":%u,\"img_size\":%u,\"wrap_panel_slot\":%u,\"voice_panel_cx\":%u}",
        s->ver, s->tds, s->img_size, s->wrap_panel_slot, s->voice_panel_cx);
    return (n > 0 && (size_t)n < cap) ? n : 0;
}

static inline bool ww_scan_from_json(const char* s, size_t len, const SbModule* mod, WwScan* out) {
    memset(out, 0, sizeof(*out));
    if (!s || len == 0 || !mod) return false;
    uint64_t v = 0;
    if (!sb_json_get_u64(s, 0, len, "ver", &v)) return false; out->ver = (uint32_t)v;
    if (!sb_json_get_u64(s, 0, len, "tds", &v)) return false; out->tds = (uint32_t)v;
    if (!sb_json_get_u64(s, 0, len, "img_size", &v)) return false; out->img_size = (uint32_t)v;
    if (!sb_json_get_u64(s, 0, len, "wrap_panel_slot", &v)) return false; out->wrap_panel_slot = (uint32_t)v;
    if (!sb_json_get_u64(s, 0, len, "voice_panel_cx", &v)) return false; out->voice_panel_cx = (uint32_t)v;
    return ww_scan_valid(mod, out);
}

#endif /* WW_SCAN_H */
