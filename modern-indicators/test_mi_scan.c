#include "sb_scan.h"
#include "mi_scan.h"

#define EXPECT_EQ(label, got, exp) do { \
    uint32_t _g = (uint32_t)(got); \
    uint32_t _e = (uint32_t)(exp); \
    if (_g != _e) { \
        fprintf(stderr, "MISMATCH %-22s got=0x%x expected=0x%x\n", (label), _g, _e); \
        fails++; \
    } else { \
        printf("  OK  %-22s = 0x%x\n", (label), _g); \
    } \
} while (0)

int main(int argc, char** argv) {
    if (argc < 3) {
        fprintf(stderr, "usage: test_mi_scan <Discord.exe> <locators.json>\n");
        return 2;
    }

    ULONGLONG t0 = GetTickCount64();
    SbModule mod;
    if (!sb_mod_from_file(argv[1], &mod)) {
        fprintf(stderr, "ERROR: sb_mod_from_file failed for %s\n", argv[1]);
        return 1;
    }
    ULONGLONG t1 = GetTickCount64();

    SbLocators loc;
    if (!sb_loc_load_file(argv[2], &loc)) {
        fprintf(stderr, "ERROR: sb_loc_load_file failed for %s\n", argv[2]);
        sb_mod_free(&mod);
        return 1;
    }

    size_t ds = 0, de = 0, ss = 0, se = 0, ok_s = 0, ok_e = 0;
    uint64_t bg_off = 336;
    if (sb_loc_get_ok(&loc, "gpui_layout::gpui_layouts", &ok_s, &ok_e) &&
        sb_json_find_field(loc.buf, ok_s, ok_e, "div", &ds, &de) &&
        sb_json_find_field(loc.buf, ok_s, ok_e, "style", &ss, &se)) {
        sb_json_get_u64(loc.buf, ss, se, "background", &bg_off);
    }

    ULONGLONG t2 = GetTickCount64();
    MiScanResult res;
    bool ok = mi_scan_resolve(&mod, &loc, (uint32_t)bg_off, &res);
    ULONGLONG t3 = GetTickCount64();

    printf("PE load: %llu ms | Scan: %llu ms | pdata=%u | tds=0x%x | size=0x%x | bg_off=0x%llx\n",
           (unsigned long long)(t1 - t0),
           (unsigned long long)(t3 - t2),
           mod.pdata_count, mod.timestamp, mod.size_of_image,
           (unsigned long long)bg_off);

    if (!ok) {
        fprintf(stderr, "ERROR: mi_scan_resolve returned false!\n");
        sb_loc_free(&loc);
        sb_mod_free(&mod);
        return 1;
    }

    int fails = 0;
    printf("--- Functions ---\n");
    EXPECT_EQ("ch_func",         res.ch_func,         0x03D17BA8u);
    EXPECT_EQ("ch_fn_beg",       res.ch_fn_beg,       0x03D17BA8u);
    EXPECT_EQ("ch_fn_end",       res.ch_fn_end,       0x03D1DFE9u);
    EXPECT_EQ("dm_func",         res.dm_func,         0x015ADB31u);
    EXPECT_EQ("vu_func",         res.vu_func,         0x04B5CB00u);
    EXPECT_EQ("svg_into_any",    res.svg_into_any,    0x0B526590u);
    EXPECT_EQ("svg_core",        res.svg_core,        0x0B10E380u);
    EXPECT_EQ("div_req_layout",  res.div_req_layout,  0x0CF93B40u);
    EXPECT_EQ("li_render",       res.li_render,       0x0AA25E30u);
    EXPECT_EQ("el_bg",           res.el_bg,           0x0AD3BF00u);
    EXPECT_EQ("li_is_hovered",   res.li_is_hovered,   0x0B393180u);
    EXPECT_EQ("unread_pill",     res.unread_pill,     0x0B3E0440u);
    EXPECT_EQ("up_helper_beg",   res.up_helper_beg,   0x03C41476u);
    EXPECT_EQ("up_helper_end",   res.up_helper_end,   0x03C415C5u);
    EXPECT_EQ("ley_ch_func",     res.ley_ch_func,     0x03C207E7u);
    EXPECT_EQ("ley_ch_beg",      res.ley_ch_beg,      0x03C207E7u);
    EXPECT_EQ("ley_ch_end",      res.ley_ch_end,      0x03C22D5Au);
    EXPECT_EQ("ley_row_style",   res.ley_row_style,   0x03C4FF84u);
    EXPECT_EQ("ley_unread_pill", res.ley_unread_pill, 0x06D73D98u);
    EXPECT_EQ("ley_up_alt_beg",  res.ley_up_alt_beg,  0x03C3C7E2u);
    EXPECT_EQ("ley_up_alt_end",  res.ley_up_alt_end,  0x03C3C8F8u);
    EXPECT_EQ("ley_el_new",      res.ley_el_new,      0x0AF97D60u);
    EXPECT_EQ("ley_el_style_mut",res.ley_el_style_mut,0x06D7E9C0u);
    EXPECT_EQ("ley_el_child",    res.ley_el_child,    0x06C83D3Cu);
    EXPECT_EQ("ley_el_make_mut", res.ley_el_make_mut, 0x0AFBAA30u);
    EXPECT_EQ("ley_el_set_hover",res.ley_el_set_hover,0x0AE2E9B0u);
    EXPECT_EQ("ley_vu_row",      res.ley_vu_row,      0x03D2B903u);
    EXPECT_EQ("ley_vu_collapsed",res.ley_vu_collapsed,0x03D2C2DCu);
    EXPECT_EQ("ley_vu_hangout",  res.ley_vu_hangout,  0x03D2A5ECu);
    EXPECT_EQ("ley_vu_audience", res.ley_vu_audience, 0x12311792u);
    EXPECT_EQ("ley_vis_row",     res.ley_vis_row,     0x095BA967u);

    printf("--- Offsets ---\n");
    EXPECT_EQ("svg_path_off",    res.svg_path_off,    0x550u);
    EXPECT_EQ("drawable_div_off",res.drawable_div_off,0x88u);
    EXPECT_EQ("listitem_id_off", res.listitem_id_off, 0xE8u);
    EXPECT_EQ("vu_ch_id_off",    res.vu_ch_id_off,    0x90u);
    EXPECT_EQ("dm_ch_id_off",    res.dm_ch_id_off,    0x58u);
    EXPECT_EQ("dm_selected_off", res.dm_selected_off, 0x218u);
    EXPECT_EQ("ch_id_off",       res.ch_id_off,       0xD8u);
    EXPECT_EQ("ch_mention_off",  res.ch_mention_off,  0xE8u);
    EXPECT_EQ("ch_type_off",     res.ch_type_off,     0xFCu);
    EXPECT_EQ("ch_unread_off",   res.ch_unread_off,   0xFFu);
    EXPECT_EQ("ch_muted_off",    res.ch_muted_off,    0x103u);
    EXPECT_EQ("ch_ctx_off",      res.ch_ctx_off,      0x1C8u);
    EXPECT_EQ("ch_selected_off", res.ch_selected_off, 0x1D0u);
    EXPECT_EQ("ley_ch_id_off",   res.ley_ch_id_off,   0xD8u);
    EXPECT_EQ("ley_ch_mention",  res.ley_ch_mention_off,  0xF8u);
    EXPECT_EQ("ley_ch_type",     res.ley_ch_type_off,     0xFCu);
    EXPECT_EQ("ley_ch_unread",   res.ley_ch_unread_off,   0x102u);
    EXPECT_EQ("ley_ch_muted",    res.ley_ch_muted_off,    0x104u);
    EXPECT_EQ("ley_ch_selected", res.ley_ch_selected_off, 0x106u);
    EXPECT_EQ("ley_ch_connected",res.ley_ch_connected_off,0x10Fu);

    /* Round-trip JSON cache check */
    char json[2048];
    int jlen = mi_scan_to_json(&res, json, sizeof(json));
    if (jlen <= 0) {
        fprintf(stderr, "FAIL: mi_scan_to_json returned %d\n", jlen);
        fails++;
    } else {
        MiScanResult rt;
        if (!mi_scan_from_json(json, (size_t)jlen, &mod, &rt)) {
            fprintf(stderr, "FAIL: mi_scan_from_json failed on: %s\n", json);
            fails++;
        } else if (memcmp(&res, &rt, sizeof(res)) != 0) {
            fprintf(stderr, "FAIL: JSON round-trip mismatch!\n");
            fails++;
        } else {
            printf("  OK  JSON round-trip (%d bytes)\n", jlen);
        }
    }

    sb_loc_free(&loc);
    sb_mod_free(&mod);

    if (fails > 0) {
        fprintf(stderr, "test_mi_scan: %d FAILURES\n", fails);
        return 1;
    }
    printf("test_mi_scan: ALL PASSED (%llu ms)\n", (unsigned long long)(t3 - t2));
    return 0;
}
