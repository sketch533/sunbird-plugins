#ifndef SB_D3D_SCAN_H
#define SB_D3D_SCAN_H

#include "sb_scan.h"

typedef struct SbD3dOffsets {
    uint32_t ctx_off;
    uint32_t rtv_off;
    uint32_t damage_off;
} SbD3dOffsets;

static inline bool sb_d3d_scan_resolve(const SbModule* mod, const SbLocators* loc, SbD3dOffsets* out) {
    if (!mod || !loc || !out) return false;
    memset(out, 0, sizeof(*out));

    uint32_t draw_rva = 0, entry_rva = 0;
    if (!sb_loc_get_rva(loc, mod, "mana_theme::scene_draw", "draw", &draw_rva)) {
        return false;
    }

    uint32_t db = 0, de = 0;
    if (!sb_find_func(mod, draw_rva, &db, &de) || de <= db) {
        return false;
    }

    /* OMSetRenderTargets(ctx, 1, &rtv, NULL):
       [48 8B 8E ctx_off:u32] 48 8B 01 48 8B 80 08 01 00 00 BA 01 00 00 00 [4C 8D 86 rtv_off:u32] */
    static const uint8_t pat_om[15] = {
        0x48, 0x8B, 0x01, 0x48, 0x8B, 0x80, 0x08, 0x01, 0x00, 0x00,
        0xBA, 0x01, 0x00, 0x00, 0x00
    };
    uint32_t hit = 0;
    if (!sb_find_pattern(mod, db, de, pat_om, NULL, sizeof(pat_om), &hit)) {
        return false;
    }
    if (hit < db + 7u || hit + 22u > de) {
        return false;
    }

    const uint8_t* pre = sb_rva_ptr(mod, hit - 7u, 7u);
    const uint8_t* post = sb_rva_ptr(mod, hit + 15u, 7u);
    if (!pre || !post) return false;

    /* mov rcx, [reg + disp32] => 48 8B (0x88..0x8F) disp32 */
    if (pre[0] != 0x48 || pre[1] != 0x8B || (pre[2] & 0xF8u) != 0x88u) {
        return false;
    }
    /* lea r8, [reg + disp32] => 4C 8D (0x80..0x87) disp32 */
    if (post[0] != 0x4C || post[1] != 0x8D || (post[2] & 0xF8u) != 0x80u) {
        return false;
    }

    uint32_t ctx_off = 0, rtv_off = 0;
    memcpy(&ctx_off, pre + 3, 4);
    memcpy(&rtv_off, post + 3, 4);
    if (ctx_off < 0x100u || ctx_off >= 0x8000u || rtv_off >= 0x8000u) {
        return false;
    }
    out->ctx_off = ctx_off;
    out->rtv_off = rtv_off;

    /* Optional damage_off from scene_draw.entry:
       41 80 BD ?? ?? ?? ?? 02  (cmp byte [r13+disp32], 2)
       0F 85 ?? ?? ?? ??        (jnz ...)
       41 83 BD [dmg:u32] 02    (cmp dword [r13+damage_off], 2) */
    if (sb_loc_get_rva(loc, mod, "mana_theme::scene_draw", "entry", &entry_rva)) {
        uint32_t eb = 0, ee = 0;
        if (sb_find_func(mod, entry_rva, &eb, &ee) && ee > eb) {
            static const uint8_t pat_dmg[22] = {
                0x41, 0x80, 0xBD, 0,0,0,0, 0x02,
                0x0F, 0x85, 0,0,0,0,
                0x41, 0x83, 0xBD, 0,0,0,0, 0x02
            };
            static const uint8_t mask_dmg[22] = {
                1, 1, 1, 0,0,0,0, 1,
                1, 1, 0,0,0,0,
                1, 1, 1, 0,0,0,0, 1
            };
            uint32_t dhit = 0;
            if (sb_find_pattern(mod, eb, ee, pat_dmg, mask_dmg, sizeof(pat_dmg), &dhit)) {
                uint32_t dmg_off = 0;
                if (sb_read_u32(mod, dhit + 17u, &dmg_off) && dmg_off < 0x8000u) {
                    out->damage_off = dmg_off;
                }
            }
        }
    }

    return out->ctx_off != 0 && out->rtv_off != 0;
}

#endif /* SB_D3D_SCAN_H */
