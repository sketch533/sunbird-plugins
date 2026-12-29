#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "gs_scan.h"

static int g_pass = 0;
static int g_fail = 0;

static void check_bool(const char* name, bool cond) {
    if (cond) { g_pass++; printf("  OK   %s\n", name); }
    else { g_fail++; printf("  FAIL %s\n", name); }
}

static void check_u32(const char* name, uint32_t got, uint32_t want) {
    if (got == want) { g_pass++; printf("  OK   %-22s = 0x%08X\n", name, got); }
    else { g_fail++; printf("  FAIL %-22s = 0x%08X (want 0x%08X)\n", name, got, want); }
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

    GsScan s;
    DWORD t0 = GetTickCount();
    bool ok = gs_scan_resolve(&mod, &loc, &s);
    DWORD dt = GetTickCount() - t0;
    printf("gs_scan_resolve: ok=%d elapsed=%lu ms tds=0x%08X img=0x%08X\n",
           ok ? 1 : 0, (unsigned long)dt, mod.timestamp, mod.size_of_image);

    check_bool("gs_scan_resolve ok", ok);
    check_u32("div_child_div",        s.div_child_div,        0x0CF3E800u);
    check_u32("sb_ret_cnt",           s.sb_ret_cnt,           4u);
    bool has_cat = false, has_main = false, has_tabbed = false, has_ep = false;
    for (uint32_t i = 0; i < s.sb_ret_cnt && i < GS_MAX_RETS; i++) {
        if (s.sb_rets[i] == 0x02F3F115u) has_cat = true;
        if (s.sb_rets[i] == 0x02EB41ADu) has_main = true;
        if (s.sb_rets[i] == 0x02F4BB9Au) has_tabbed = true;
        if (s.sb_rets[i] == 0x030C0566u) has_ep = true;
    }
    check_bool("has ret 0x02F3F115 (category)", has_cat);
    check_bool("has ret 0x02EB41AD (main)",     has_main);
    check_bool("has ret 0x02F4BB9A (tabbed)",   has_tabbed);
    check_bool("has ret 0x030C0566 (expr_pkr)", has_ep);
    check_u32("size[0]",              s.size[0],              488u);
    check_u32("size[1]",              s.size[1],              496u);
    check_u32("div_size",             s.div_size,             0x88u);
    check_u32("div_children",         s.div_children,         64u);
    check_u32("div_interactivity",    s.div_interactivity,    8u);
    check_u32("style_bytes",          s.style_bytes,          640u);
    check_u32("hitbox_is_hovered",    s.hitbox_is_hovered,    0x0B92D7D0u);
    check_u32("listener_grow",        s.listener_grow,        0x0025F640u);
    check_u32("mouse_down_listeners", s.mouse_down_listeners, 408u);

    char jbuf[2048];
    int jlen = gs_scan_to_json(&s, jbuf, sizeof(jbuf));
    check_bool("gs_scan_to_json > 0", jlen > 0);
    GsScan rt;
    check_bool("gs_scan_from_json ok", gs_scan_from_json(jbuf, (size_t)jlen, &mod, &rt));
    check_bool("round-trip match", memcmp(&s, &rt, sizeof(s)) == 0);

    sb_loc_free(&loc);
    sb_mod_free(&mod);
    printf("\nGS SUMMARY: %d passed, %d failed (scan=%lu ms)\n", g_pass, g_fail, (unsigned long)dt);
    return g_fail == 0 ? 0 : 2;
}
