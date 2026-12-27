#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "sf_scan.h"

static int g_pass = 0;
static int g_fail = 0;

static void check_bool(const char* name, bool cond) {
    if (cond) { g_pass++; printf("  OK   %s\n", name); }
    else { g_fail++; printf("  FAIL %s\n", name); }
}

static void check_u32(const char* name, uint32_t got, uint32_t want) {
    if (got == want) { g_pass++; printf("  OK   %-24s = 0x%08X\n", name, got); }
    else { g_fail++; printf("  FAIL %-24s = 0x%08X (want 0x%08X)\n", name, got, want); }
}

int main(void) {
    char exe_path[MAX_PATH] = {0};
    char loc_path[MAX_PATH] = {0};
    ExpandEnvironmentStringsA("%LOCALAPPDATA%\\DiscordPhoenix\\app\\Discord.exe", exe_path, MAX_PATH);
    ExpandEnvironmentStringsA("%LOCALAPPDATA%\\DiscordPhoenix\\sunbird\\locators.json", loc_path, MAX_PATH);

    SbModule mod;
    if (!sb_mod_from_file(exe_path, &mod)) { printf("FAIL: sb_mod_from_file\n"); return 1; }
    SbLocators loc;
    if (!sb_loc_load_file(loc_path, &loc)) { printf("FAIL: sb_loc_load_file\n"); sb_mod_free(&mod); return 1; }

    SfScan s;
    DWORD t0 = GetTickCount();
    bool ok = sf_scan_resolve(&mod, &loc, &s);
    DWORD dt = GetTickCount() - t0;
    printf("sf_scan_resolve: ok=%d elapsed=%lu ms tds=0x%08X img=0x%08X\n",
           ok ? 1 : 0, (unsigned long)dt, mod.timestamp, mod.size_of_image);

    check_bool("sf_scan_resolve ok", ok);
    check_u32("msg_body_wrapper",       s.msg_body_wrapper,       0x07DDB84Au);
    check_u32("typo1_wrap",             s.typo1_wrap,             0x0E7869EFu);
    check_u32("typo2_inner",            s.typo2_inner,            0x1254E734u);
    check_u32("typo2_wrap",             s.typo2_wrap,             0x1254E6CAu);
    check_u32("typo3_wrap",             s.typo3_wrap,             0x11F7BAAEu);
    check_u32("composer_wrapper",       s.composer_wrapper,       0x0656BF80u);
    check_u32("div_typography",         s.div_typography,         0x0B522EF0u);
    check_u32("mana_text_new",          s.mana_text_new,          0x0B0EE790u);
    check_u32("typo4_inner",            s.typo4_inner,            0x06DA54A7u);

    check_u32("node_font_family_1",     s.node_font_family_1,     0x0E722F9Du);
    check_u32("node_font_size_1",       s.node_font_size_1,       0x0E7232C4u);
    check_u32("node_font_weight_1",     s.node_font_weight_1,     0x0E78667Cu);
    check_u32("node_font_family_2",     s.node_font_family_2,     0x12530B67u);
    check_u32("node_font_weight_2",     s.node_font_weight_2,     0x1254DC45u);
    check_u32("node_font_family_3",     s.node_font_family_3,     0x11F4850Cu);
    check_u32("node_font_weight_3",     s.node_font_weight_3,     0x11F7B2BAu);
    check_u32("div_font_family",        s.div_font_family,        0x0B1E3720u);
    check_u32("node_font_family_4",     s.node_font_family_4,     0x06CD9815u);
    check_u32("node_font_weight_4",     s.node_font_weight_4,     0x06DA49CBu);

    check_u32("header_name_ret",        s.header_name_ret,        0x05F09FE1u);
    check_u32("member_name_ret",        s.member_name_ret,        0x124B538Fu);
    check_u32("member_name_ret_grad",   s.member_name_ret_grad,   0x124B9B23u);
    check_u32("activity_name_ret",      s.activity_name_ret,      0x12541BE5u);
    check_u32("activity_name_ret_grad", s.activity_name_ret_grad, 0x124B9261u);
    check_u32("reply_bar_name_ret",     s.reply_bar_name_ret,     0x05E80C91u);
    check_u32("vu_name_typo_ret",       s.vu_name_typo_ret,       0x0489277Fu);
    check_u32("vu_leyline_ret_1",       s.vu_leyline_ret_1,       0x122F32D1u);
    check_u32("vu_leyline_ret_2",       s.vu_leyline_ret_2,       0x122F3DE2u);
    check_u32("friend_text_ret_1",      s.friend_text_ret_1,      0x029C7A15u);
    check_u32("friend_text_ret_2",      s.friend_text_ret_2,      0x02A588A7u);

    check_u32("div_size",               s.div_size,               0x88u);
    check_u32("style_bytes",            s.style_bytes,            0x280u);
    check_u32("off_font_family",        s.off_font_family,        0x60u);
    check_u32("off_font_size",          s.off_font_size,          0x38u);
    check_u32("off_font_weight",        s.off_font_weight,        0x30u);

    char jbuf[2048];
    int jlen = sf_scan_to_json(&s, jbuf, sizeof(jbuf));
    check_bool("sf_scan_to_json > 0", jlen > 0);
    SfScan rt;
    check_bool("sf_scan_from_json ok", sf_scan_from_json(jbuf, (size_t)jlen, &mod, &rt));
    check_bool("round-trip match", memcmp(&s, &rt, sizeof(s)) == 0);

    sb_loc_free(&loc);
    sb_mod_free(&mod);
    printf("\nSF SUMMARY: %d passed, %d failed (scan=%lu ms)\n", g_pass, g_fail, (unsigned long)dt);
    return g_fail == 0 ? 0 : 2;
}
