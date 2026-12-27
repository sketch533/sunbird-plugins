#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "wr_scan.h"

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
        printf("  OK   %-18s = 0x%08X\n", name, got);
    } else {
        g_fail++;
        printf("  FAIL %-18s = 0x%08X (want 0x%08X)\n", name, got, want);
    }
}

int main(void) {
    char exe_path[MAX_PATH] = {0};
    if (ExpandEnvironmentStringsA("%LOCALAPPDATA%\\DiscordPhoenix\\app\\Discord.exe", exe_path, MAX_PATH) == 0) {
        printf("Failed to expand Discord.exe path\n");
        return 1;
    }

    printf("Loading %s ...\n", exe_path);
    SbModule mod;
    if (!sb_mod_from_file(exe_path, &mod)) {
        printf("FAIL: sb_mod_from_file(Discord.exe)\n");
        return 1;
    }

    WrScan s;
    DWORD t0 = GetTickCount();
    bool ok = wr_scan_exe(&mod, &s);
    DWORD dt = GetTickCount() - t0;
    printf("wr_scan_exe: ok=%d elapsed=%lu ms tds=0x%08X img=0x%08X\n",
           ok ? 1 : 0, (unsigned long)dt, mod.timestamp, mod.size_of_image);
    check_bool("wr_scan_exe returned true", ok);
    check_u32("normal_pill",    s.normal_pill,    0x03036080u);
    check_u32("burst_pill",     s.burst_pill,     0x03032AD0u);
    check_u32("normal_count",   s.normal_count,   0x03027990u);
    check_u32("pill_eid_off",   s.pill_eid_off,   0x278u);
    check_u32("pill_str_off",   s.pill_str_off,   0x2A0u);
    check_u32("count_hash_off", s.count_hash_off, 0x30u);

    char jbuf[384];
    int jlen = wr_scan_to_json(&s, jbuf, sizeof(jbuf));
    check_bool("wr_scan_to_json > 0", jlen > 0);
    printf("  JSON (%d B): %s\n", jlen, jbuf);

    WrScan rt;
    check_bool("wr_scan_from_json ok", wr_scan_from_json(jbuf, (size_t)jlen, &mod, &rt));
    check_bool("wr_scan round-trip match", memcmp(&s, &rt, sizeof(s)) == 0);

    WrScan bad = rt;
    bad.tds ^= 1u;
    check_bool("wr_scan_valid rejects bad tds", !wr_scan_valid(&mod, &bad));

    bad = rt;
    bad.ver ^= 1u;
    check_bool("wr_scan_valid rejects bad ver", !wr_scan_valid(&mod, &bad));

    sb_mod_free(&mod);
    printf("\nSUMMARY: %d passed, %d failed (scan=%lu ms)\n", g_pass, g_fail, (unsigned long)dt);
    return g_fail == 0 ? 0 : 2;
}
