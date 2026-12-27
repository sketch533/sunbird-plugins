#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ww_scan.h"

static int g_pass = 0;
static int g_fail = 0;

static void check_bool(const char* name, bool cond) {
    if (cond) {
        g_pass++;
        printf("  OK   %s\n", name);
    } else {
        g_fail++;
        printf("  FAIL %s\n", name);
    }
}

static void check_u32(const char* name, uint32_t got, uint32_t want) {
    if (got == want) {
        g_pass++;
        printf("  OK   %-20s = 0x%08X\n", name, got);
    } else {
        g_fail++;
        printf("  FAIL %-20s = 0x%08X (want 0x%08X)\n", name, got, want);
    }
}

int main(void) {
    char exe_path[MAX_PATH] = {0};
    char loc_path[MAX_PATH] = {0};
    if (ExpandEnvironmentStringsA("%LOCALAPPDATA%\\DiscordPhoenix\\app\\Discord.exe", exe_path, MAX_PATH) == 0 ||
        ExpandEnvironmentStringsA("%LOCALAPPDATA%\\DiscordPhoenix\\sunbird\\locators.json", loc_path, MAX_PATH) == 0) {
        printf("Failed to expand paths\n");
        return 1;
    }

    printf("Loading %s ...\n", exe_path);
    SbModule mod;
    if (!sb_mod_from_file(exe_path, &mod)) {
        printf("FAIL: sb_mod_from_file(Discord.exe)\n");
        return 1;
    }

    SbLocators loc;
    if (!sb_loc_load_file(loc_path, &loc)) {
        printf("FAIL: sb_loc_load_file(%s)\n", loc_path);
        sb_mod_free(&mod);
        return 1;
    }

    WwScan s;
    DWORD t0 = GetTickCount();
    bool ok = ww_scan_exe(&mod, &loc, &s);
    DWORD dt = GetTickCount() - t0;
    printf("ww_scan_exe: ok=%d elapsed=%lu ms tds=0x%08X img=0x%08X\n",
           ok ? 1 : 0, (unsigned long)dt, mod.timestamp, mod.size_of_image);
    check_bool("ww_scan_exe returned true", ok);
    check_u32("wrap_panel_slot", s.wrap_panel_slot, 0x08BF49C8u);
    check_u32("voice_panel_cx", s.voice_panel_cx, 0x0A20243Eu);

    char jbuf[256];
    int jlen = ww_scan_to_json(&s, jbuf, sizeof(jbuf));
    check_bool("ww_scan_to_json > 0", jlen > 0);
    printf("  JSON (%d B): %s\n", jlen, jbuf);

    WwScan rt;
    check_bool("ww_scan_from_json ok", ww_scan_from_json(jbuf, (size_t)jlen, &mod, &rt));
    check_bool("ww_scan round-trip match", memcmp(&s, &rt, sizeof(s)) == 0);

    WwScan bad = rt;
    bad.tds ^= 1u;
    check_bool("ww_scan_valid rejects bad tds", !ww_scan_valid(&mod, &bad));

    bad = rt;
    bad.ver ^= 1u;
    check_bool("ww_scan_valid rejects bad ver", !ww_scan_valid(&mod, &bad));

    sb_loc_free(&loc);
    sb_mod_free(&mod);
    printf("\nSUMMARY: %d passed, %d failed (scan=%lu ms)\n", g_pass, g_fail, (unsigned long)dt);
    return g_fail == 0 ? 0 : 2;
}
