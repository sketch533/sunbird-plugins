#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ma_scan.h"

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

    MaScan s;
    DWORD t0 = GetTickCount();
    bool ok = ma_scan_resolve(&mod, &loc, &s);
    DWORD dt = GetTickCount() - t0;
    printf("ma_scan_resolve: ok=%d elapsed=%lu ms tds=0x%08X img=0x%08X\n",
           ok ? 1 : 0, (unsigned long)dt, mod.timestamp, mod.size_of_image);

    check_bool("ma_scan_resolve ok", ok);
    check_u32("attach_count",         s.attach_count,         10u);
    check_u32("attach_fns[0]",        s.attach_fns[0],        0x02CCD74Eu);
    bool all_in_text = (s.attach_count > 0);
    for (uint32_t i = 0; i < s.attach_count; i++) {
        bool in_t = sb_in_text(&mod, s.attach_fns[i]);
        printf("    attach_fns[%u] = 0x%08X (in_text=%d)\n", i, s.attach_fns[i], in_t ? 1 : 0);
        if (!in_t) all_in_text = false;
    }
    check_bool("all attach_fns in .text", all_in_text);
    check_u32("insert_inline_icon",   s.insert_inline_icon,   0x02D07466u);
    check_u32("build_img_icon",       s.build_img_icon,       0x0FB5EC03u);
    check_u32("clone_string",         s.clone_string,         0x0BAA0AF0u);
    check_u32("str_to_shared",        s.str_to_shared,        0x0DCE5663u);
    check_u32("is_compact",           s.is_compact,           0x0D3B1FBFu);
    check_u32("get_scale",            s.get_scale,            0x0D3ABB80u);
    check_u32("scale_a",              s.scale_a,              0x148FB3A8u);
    check_u32("scale_b",              s.scale_b,              0x14927628u);
    check_u32("inline_icon_size",     s.inline_icon_size,     0xB0u);
    check_u32("links_off",            s.links_off,            0x38u);
    check_u32("span_stride",          s.span_stride,          0x50u);
    check_u32("span_kind_off",        s.span_kind_off,        0x10u);
    check_u32("user_tag",             s.user_tag,             6u);

    char jbuf[1024];
    int jlen = ma_scan_to_json(&s, jbuf, sizeof(jbuf));
    check_bool("ma_scan_to_json > 0", jlen > 0);
    MaScan rt;
    check_bool("ma_scan_from_json ok", ma_scan_from_json(jbuf, (size_t)jlen, &mod, &rt));
    check_bool("round-trip match", memcmp(&s, &rt, sizeof(s)) == 0);

    sb_loc_free(&loc);
    sb_mod_free(&mod);
    printf("\nMA SUMMARY: %d passed, %d failed (scan=%lu ms)\n", g_pass, g_fail, (unsigned long)dt);
    return g_fail == 0 ? 0 : 2;
}
