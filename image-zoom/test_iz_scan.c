#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "iz_scan.h"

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

    IzScan s;
    DWORD t0 = GetTickCount();
    bool ok = iz_scan_resolve(&mod, &loc, &s);
    DWORD dt = GetTickCount() - t0;
    printf("iz_scan_resolve: ok=%d elapsed=%lu ms tds=0x%08X img=0x%08X\n",
           ok ? 1 : 0, (unsigned long)dt, mod.timestamp, mod.size_of_image);

    check_bool("iz_scan_resolve ok", ok);
    check_u32("media_view",          s.media_view,          0x0548A740u);
    check_u32("media_mouse_down",    s.media_mouse_down,    0x054649A0u);
    check_u32("media_mouse_up",      s.media_mouse_up,      0x05464430u);
    check_u32("hitbox_hovered",      s.hitbox_hovered,      0x0B92D7D0u);
    check_u32("viewer_zoom_off",     s.viewer_zoom_off,     0x55Cu);
    check_u32("app_propagate_off",   s.app_propagate_off,   0x5F8u);
    check_u32("renderer_ctx_off",    s.renderer_ctx_off,    0x1568u);
    check_u32("renderer_rtv_off",    s.renderer_rtv_off,    0x11F0u);
    check_u32("renderer_damage_off", s.renderer_damage_off, 0x11D0u);

    char jbuf[384];
    int jlen = iz_scan_to_json(&s, jbuf, sizeof(jbuf));
    check_bool("iz_scan_to_json > 0", jlen > 0);
    IzScan rt;
    check_bool("iz_scan_from_json ok", iz_scan_from_json(jbuf, (size_t)jlen, &mod, &rt));
    check_bool("round-trip match", memcmp(&s, &rt, sizeof(s)) == 0);

    sb_loc_free(&loc);
    sb_mod_free(&mod);
    printf("\nIZ SUMMARY: %d passed, %d failed (scan=%lu ms)\n", g_pass, g_fail, (unsigned long)dt);
    return g_fail == 0 ? 0 : 2;
}
