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

    GsScan s;
    DWORD t0 = GetTickCount();
    bool ok = gs_scan_resolve(&mod, &loc, &s);
    DWORD dt = GetTickCount() - t0;
    printf("gs_scan_resolve: ok=%d elapsed=%lu ms tds=0x%08X img=0x%08X\n",
           ok ? 1 : 0, (unsigned long)dt, mod.timestamp, mod.size_of_image);

    check_bool("gs_scan_resolve ok", ok);
    check_u32("ley_el_child",           s.ley_el_child,           0x0E890682u);
    check_u32("ley_sb_add_ret",         s.ley_sb_add_ret,         0x1200D24Cu);
    check_u32("ley_el_new",             s.ley_el_new,             0x0AF97D60u);
    check_u32("ley_el_id",              s.ley_el_id,              0x00044C14u);
    check_u32("ley_el_style_mut",       s.ley_el_style_mut,       0x0E95FEFFu);
    check_u32("ley_el_make_mut",        s.ley_el_make_mut,        0x0AFBAA30u);
    check_u32("ley_el_push_child",      s.ley_el_push_child,      0x0AE2E1A0u);
    check_u32("ley_attach_handlers",    s.ley_attach_handlers,    0x0ADCA080u);
    check_u32("read_cached_fp",         s.read_cached_fp,         0x0C6EFE00u);
    check_u32("gif_tab_new",            s.gif_tab_new,            0x11FE47F1u);
    check_u32("gif_tab_update",         s.gif_tab_update,         0x12016654u);
    check_u32("gif_tab_search",         s.gif_tab_search,         0x11FE64B6u);
    check_u32("string_clone",           s.string_clone,           0x0BAA0AF0u);
    check_u32("app_update_entity",      s.app_update_entity,      0x0B927DA0u);
    check_u32("get_tokio_h1",           s.get_tokio_h1,           0x0C943660u);
    check_u32("spawn_fp_tokio",         s.spawn_fp_tokio,         0x11F86D46u);
    check_u32("async_app_new",          s.async_app_new,          0x0B9259E0u);
    check_u32("rust_alloc",             s.rust_alloc,             0x069901C0u);
    check_u32("gpui_spawn_task",        s.gpui_spawn_task,        0x0CE82650u);
    check_u32("drop_task",              s.drop_task,              0x11F94362u);
    check_u32("fp_future_vtbl",         s.fp_future_vtbl,         0x1A4E7840u);
    check_u32("fp_loc1",                s.fp_loc1,                0x1A4EB618u);
    check_u32("fp_loc2",                s.fp_loc2,                0x1A4EB630u);
    check_u32("tokio_fut_size",         s.tokio_fut_size,         0x388u);
    check_u32("gpui_fut_size",          s.gpui_fut_size,          0x320u);
    check_u32("self_media_format_off",  s.self_media_format_off,  0x47Fu);
    check_u32("self_fp_task_off",       s.self_fp_task_off,       0x378u);
    check_u32("self_mode_off",          s.self_mode_off,          0x480u);
    check_u32("self_query_off",         s.self_query_off,         0x2A8u);
    check_u32("app_fg_rc_off",          s.app_fg_rc_off,          0x300u);
    check_u32("app_fg_exec_off",        s.app_fg_exec_off,        0x348u);
    check_u32("hitbox_is_hovered",      s.hitbox_is_hovered,      0x0B92D7D0u);
    check_u32("listener_grow",          s.listener_grow,          0x0025F640u);
    check_u32("div_size",               s.div_size,               0x88u);
    check_u32("div_interactivity",      s.div_interactivity,      8u);
    check_u32("mouse_down_listeners",   s.mouse_down_listeners,   408u);
    check_u32("style_bytes",            s.style_bytes,            640u);
    check_u32("display",                s.display,                631u);
    check_u32("margin[3]",              s.margin[3],              560u);

    char jbuf[4096];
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
