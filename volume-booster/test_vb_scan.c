#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "vb_scan.h"

static int g_pass = 0;
static int g_fail = 0;

static void check_u32(const char* name, uint32_t got, uint32_t want) {
    if (got == want) {
        g_pass++;
        printf("  OK   %-18s = 0x%08X\n", name, got);
    } else {
        g_fail++;
        printf("  FAIL %-18s = 0x%08X (want 0x%08X)\n", name, got, want);
    }
}

static void check_bool(const char* name, bool cond) {
    if (cond) {
        g_pass++;
        printf("  OK   %s\n", name);
    } else {
        g_fail++;
        printf("  FAIL %s\n", name);
    }
}

int main(void) {
    char exe_path[MAX_PATH] = {0};
    char mc_path[MAX_PATH] = {0};
    DWORD n1 = ExpandEnvironmentStringsA("%LOCALAPPDATA%\\DiscordPhoenix\\app\\Discord.exe", exe_path, MAX_PATH);
    DWORD n2 = ExpandEnvironmentStringsA("%LOCALAPPDATA%\\DiscordPhoenix\\app\\discord_media_core.dll", mc_path, MAX_PATH);
    if (n1 == 0 || n2 == 0) {
        printf("Failed to expand paths\n");
        return 1;
    }

    printf("Loading %s ...\n", exe_path);
    SbModule exe_mod;
    if (!sb_mod_from_file(exe_path, &exe_mod)) {
        printf("FAIL: sb_mod_from_file(Discord.exe)\n");
        return 1;
    }
    VbExeScan exe_scan;
    DWORD t0 = GetTickCount();
    bool exe_ok = vb_scan_exe(&exe_mod, &exe_scan);
    DWORD t_exe = GetTickCount() - t0;
    printf("vb_scan_exe: ok=%d elapsed=%lu ms tds=0x%08X img=0x%08X\n",
           exe_ok ? 1 : 0, (unsigned long)t_exe, exe_mod.timestamp, exe_mod.size_of_image);
    check_bool("vb_scan_exe returned true", exe_ok);
    check_u32("menu_func",      exe_scan.menu_func,      0x0477B060u);
    check_u32("builder_beg",    exe_scan.builder_beg,    0x0456FEF7u);
    check_u32("builder_end",    exe_scan.builder_end,    0x045700E7u);
    check_u32("slider_new",     exe_scan.slider_new,     0x0AA0C520u);
    check_u32("get_vol",        exe_scan.get_vol,        0x0C5F3CF0u);
    check_u32("get_stream_vol", exe_scan.get_stream_vol, 0x0C5F4FE0u);
    check_u32("set_vol",        exe_scan.set_vol,        0x0C5F6080u);
    check_u32("set_stream_vol", exe_scan.set_stream_vol, 0x0C5F7AC0u);
    check_u32("perc_to_amp",    exe_scan.perc_to_amp,    0x0A2D9315u);

    char jbuf[1024];
    int jlen = vb_exe_to_json(&exe_scan, jbuf, sizeof(jbuf));
    check_bool("vb_exe_to_json > 0", jlen > 0);
    printf("  exe JSON (%d B): %s\n", jlen, jbuf);
    VbExeScan exe_rt;
    check_bool("vb_exe_from_json ok", vb_exe_from_json(jbuf, (size_t)jlen, &exe_mod, &exe_rt));
    check_bool("vb_exe round-trip match", memcmp(&exe_scan, &exe_rt, sizeof(exe_scan)) == 0);
    VbExeScan exe_bad = exe_rt;
    exe_bad.tds ^= 1u;
    check_bool("vb_exe_valid rejects bad tds", !vb_exe_valid(&exe_mod, &exe_bad));
    sb_mod_free(&exe_mod);

    printf("\nLoading %s ...\n", mc_path);
    SbModule mc_mod;
    if (!sb_mod_from_file(mc_path, &mc_mod)) {
        printf("FAIL: sb_mod_from_file(discord_media_core.dll)\n");
        return 1;
    }
    VbMediaScan mc_scan;
    t0 = GetTickCount();
    bool mc_ok = vb_scan_media(&mc_mod, &mc_scan);
    DWORD t_mc = GetTickCount() - t0;
    printf("vb_scan_media: ok=%d elapsed=%lu ms tds=0x%08X img=0x%08X\n",
           mc_ok ? 1 : 0, (unsigned long)t_mc, mc_mod.timestamp, mc_mod.size_of_image);
    check_bool("vb_scan_media returned true", mc_ok);
    check_u32("conn_user",      mc_scan.conn_user,      0x00680480u);
    check_u32("conn_vol",       mc_scan.conn_vol,       0x00680EE0u);
    check_u32("conn_gain",      mc_scan.conn_gain,      0x006830D0u);
    check_u32("src_clamp",      mc_scan.src_clamp,      0x01607B1Cu);
    check_u32("mix_clamp1",     mc_scan.mix_clamp1,     0x016128E1u);
    check_u32("mix_clamp2",     mc_scan.mix_clamp2,     0x0161AA2Cu);
    check_u32("conn_inner_off", mc_scan.conn_inner_off, 0x000000A0u);

    jlen = vb_media_to_json(&mc_scan, jbuf, sizeof(jbuf));
    check_bool("vb_media_to_json > 0", jlen > 0);
    printf("  media JSON (%d B): %s\n", jlen, jbuf);
    VbMediaScan mc_rt;
    check_bool("vb_media_from_json ok", vb_media_from_json(jbuf, (size_t)jlen, &mc_mod, &mc_rt));
    check_bool("vb_media round-trip match", memcmp(&mc_scan, &mc_rt, sizeof(mc_scan)) == 0);
    VbMediaScan mc_bad = mc_rt;
    mc_bad.ver ^= 1u;
    check_bool("vb_media_valid rejects bad ver", !vb_media_valid(&mc_mod, &mc_bad));
    sb_mod_free(&mc_mod);

    printf("\nSUMMARY: %d passed, %d failed (scan exe=%lu ms, media=%lu ms)\n",
           g_pass, g_fail, (unsigned long)t_exe, (unsigned long)t_mc);
    return g_fail == 0 ? 0 : 2;
}
