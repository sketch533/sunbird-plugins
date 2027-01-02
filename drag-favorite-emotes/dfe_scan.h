#ifndef DFE_SCAN_H
#define DFE_SCAN_H

#include "sb_scan.h"
#include "sb_d3d_scan.h"

#define DFE_SCAN_VER  1u
#define DFE_CACHE_KEY "dfe_scan_v1"

typedef struct DfeScan {
    uint32_t ver;
    uint32_t tds;
    uint32_t img_size;
    uint32_t div_paint_final;
    uint32_t div_paint_slot6;
    uint32_t div_req_layout;
    uint32_t drawable_div_off;
    uint32_t div_interactivity;
    uint32_t element_id;
    uint32_t eid_name_off_2;
    uint32_t eid_name_off_5;
    uint32_t renderer_ctx_off;
    uint32_t renderer_rtv_off;
    uint32_t renderer_damage_off;
} DfeScan;

static inline bool dfe_scan_valid(const SbModule* mod, const DfeScan* s) {
    if (!mod || !s) return false;
    if (s->ver != DFE_SCAN_VER) return false;
    if (s->tds != mod->timestamp || s->img_size != mod->size_of_image) return false;
    if (!sb_in_text(mod, s->div_paint_final)) return false;
    if (s->div_paint_slot6 && s->div_paint_final == s->div_paint_slot6) return false;
    if (s->div_req_layout && s->div_paint_final == s->div_req_layout) return false;
    if (s->drawable_div_off < 0x10u || s->drawable_div_off > 0x400u) return false;
    if (s->div_interactivity > 0x100u) return false;
    if (s->element_id < 0x40u || s->element_id > 0x2000u) return false;
    if (s->renderer_ctx_off < 0x100u || s->renderer_ctx_off >= 0x8000u) return false;
    if (s->renderer_rtv_off >= 0x8000u || s->renderer_damage_off >= 0x8000u) return false;
    return true;
}

static inline bool dfe_scan_resolve(const SbModule* mod, const SbLocators* loc, DfeScan* out) {
    memset(out, 0, sizeof(*out));
    if (!mod || !loc || !sb_sec_has(&mod->text) || !sb_sec_has(&mod->rdata) || mod->pdata_count == 0) {
        return false;
    }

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

    uint32_t slot3 = 0, slot4 = 0, slot6 = 0, slot7 = 0;
    if (!sb_read_vtable_rva(mod, vt_rva, 7, &slot7)) return false;
    uint32_t div_paint_final = sb_follow_jmp(mod, slot7);
    if (!sb_in_text(mod, div_paint_final)) return false;

    uint32_t div_req_layout = 0;
    if (sb_read_vtable_rva(mod, vt_rva, 4, &slot4)) {
        div_req_layout = sb_follow_jmp(mod, slot4);
    }

    uint32_t div_paint_slot6 = 0;
    if (sb_read_vtable_rva(mod, vt_rva, 6, &slot6)) {
        uint32_t s6 = sb_follow_jmp(mod, slot6);
        SbCall calls[4];
        if (sb_list_calls(mod, s6, s6 + 0x40u, calls, 4, false) >= 1) {
            div_paint_slot6 = sb_follow_jmp(mod, calls[0].target_rva);
        }
    }

    uint32_t drawable_div_off = 0x88u;
    if (sb_read_vtable_rva(mod, vt_rva, 3, &slot3)) {
        static const uint8_t pat_d[3] = { 0x48, 0x8D, 0x81 };
        uint32_t off_hit = 0;
        if (sb_find_pattern(mod, slot3, slot3 + 0x20u, pat_d, NULL, sizeof(pat_d), &off_hit)) {
            uint32_t disp_d = 0;
            if (sb_read_u32(mod, off_hit + 3u, &disp_d) && disp_d >= 0x10u && disp_d <= 0x400u) {
                drawable_div_off = disp_d;
            }
        }
    }

    uint32_t div_interactivity = 0;
    size_t ok_s = 0, ok_e = 0, ds = 0, de = 0;
    if (sb_loc_get_ok(loc, "gpui_layout::gpui_layouts", &ok_s, &ok_e) &&
        sb_json_find_field(loc->buf, ok_s, ok_e, "div", &ds, &de)) {
        uint64_t v = 0;
        if (sb_json_get_u64(loc->buf, ds, de, "interactivity", &v)) {
            div_interactivity = (uint32_t)v;
        }
    }

    uint32_t element_id = 0;
    uint32_t eid_name_off_2 = 8u;
    uint32_t eid_name_off_5 = 16u;
    if (sb_loc_get_ok(loc, "elements::element_layout", &ok_s, &ok_e)) {
        uint64_t v = 0;
        if (sb_json_get_u64(loc->buf, ok_s, ok_e, "element_id", &v)) {
            element_id = (uint32_t)v;
        }
        /* Parse optional names array [[2,8],[5,16]] if present */
        size_t ns = 0, ne = 0;
        if (sb_json_find_field(loc->buf, ok_s, ok_e, "names", &ns, &ne) && ne > ns) {
            const char* p = loc->buf + ns;
            const char* end = loc->buf + ne;
            while (p < end) {
                if (*p == '[') {
                    unsigned long tag = 0, off = 0;
                    if (sscanf(p, "[%lu,%lu]", &tag, &off) == 2 && off >= 4 && off <= 64) {
                        if (tag == 2) eid_name_off_2 = (uint32_t)off;
                        else if (tag == 5) eid_name_off_5 = (uint32_t)off;
                    }
                }
                p++;
            }
        }
    }

    SbD3dOffsets d3d;
    if (!sb_d3d_scan_resolve(mod, loc, &d3d)) return false;

    out->ver = DFE_SCAN_VER;
    out->tds = mod->timestamp;
    out->img_size = mod->size_of_image;
    out->div_paint_final = div_paint_final;
    out->div_paint_slot6 = div_paint_slot6;
    out->div_req_layout = div_req_layout;
    out->drawable_div_off = drawable_div_off;
    out->div_interactivity = div_interactivity;
    out->element_id = element_id;
    out->eid_name_off_2 = eid_name_off_2;
    out->eid_name_off_5 = eid_name_off_5;
    out->renderer_ctx_off = d3d.ctx_off;
    out->renderer_rtv_off = d3d.rtv_off;
    out->renderer_damage_off = d3d.damage_off;
    return dfe_scan_valid(mod, out);
}

static inline int dfe_scan_to_json(const DfeScan* s, char* buf, size_t cap) {
    if (!s || !buf || cap < 128u) return 0;
    int n = snprintf(buf, cap,
        "{\"ver\":%u,\"tds\":%u,\"img_size\":%u,\"dpf\":%u,\"dp6\":%u,\"drl\":%u,"
        "\"dd\":%u,\"di\":%u,\"eid\":%u,\"en2\":%u,\"en5\":%u,"
        "\"ctx\":%u,\"rtv\":%u,\"dmg\":%u}",
        s->ver, s->tds, s->img_size, s->div_paint_final, s->div_paint_slot6, s->div_req_layout,
        s->drawable_div_off, s->div_interactivity, s->element_id, s->eid_name_off_2, s->eid_name_off_5,
        s->renderer_ctx_off, s->renderer_rtv_off, s->renderer_damage_off);
    return (n > 0 && (size_t)n < cap) ? n : 0;
}

static inline bool dfe_scan_from_json(const char* s, size_t len, const SbModule* mod, DfeScan* out) {
    memset(out, 0, sizeof(*out));
    if (!s || len == 0 || !mod) return false;
    uint64_t v = 0;
    if (!sb_json_get_u64(s, 0, len, "ver", &v)) return false; out->ver = (uint32_t)v;
    if (!sb_json_get_u64(s, 0, len, "tds", &v)) return false; out->tds = (uint32_t)v;
    if (!sb_json_get_u64(s, 0, len, "img_size", &v)) return false; out->img_size = (uint32_t)v;
    if (!sb_json_get_u64(s, 0, len, "dpf", &v)) return false; out->div_paint_final = (uint32_t)v;
    if (sb_json_get_u64(s, 0, len, "dp6", &v)) out->div_paint_slot6 = (uint32_t)v;
    if (sb_json_get_u64(s, 0, len, "drl", &v)) out->div_req_layout = (uint32_t)v;
    if (!sb_json_get_u64(s, 0, len, "dd", &v)) return false; out->drawable_div_off = (uint32_t)v;
    if (!sb_json_get_u64(s, 0, len, "di", &v)) return false; out->div_interactivity = (uint32_t)v;
    if (!sb_json_get_u64(s, 0, len, "eid", &v)) return false; out->element_id = (uint32_t)v;
    if (!sb_json_get_u64(s, 0, len, "en2", &v)) out->eid_name_off_2 = 8u; else out->eid_name_off_2 = (uint32_t)v;
    if (!sb_json_get_u64(s, 0, len, "en5", &v)) out->eid_name_off_5 = 16u; else out->eid_name_off_5 = (uint32_t)v;
    if (!sb_json_get_u64(s, 0, len, "ctx", &v)) return false; out->renderer_ctx_off = (uint32_t)v;
    if (!sb_json_get_u64(s, 0, len, "rtv", &v)) return false; out->renderer_rtv_off = (uint32_t)v;
    if (!sb_json_get_u64(s, 0, len, "dmg", &v)) return false; out->renderer_damage_off = (uint32_t)v;
    return dfe_scan_valid(mod, out);
}

#endif /* DFE_SCAN_H */
