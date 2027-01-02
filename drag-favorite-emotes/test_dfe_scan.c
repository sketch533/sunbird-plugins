#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../common/sb_scan.h"
#include "dfe_scan.h"

static uint8_t* read_all(const char* path, size_t* out_len) {
    FILE* f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (sz <= 0) { fclose(f); return NULL; }
    uint8_t* buf = (uint8_t*)malloc((size_t)sz);
    if (!buf) { fclose(f); return NULL; }
    size_t nr = fread(buf, 1, (size_t)sz, f);
    fclose(f);
    if (nr != (size_t)sz) { free(buf); return NULL; }
    *out_len = nr;
    return buf;
}

int main(int argc, char** argv) {
    if (argc < 3) {
        fprintf(stderr, "usage: %s <Discord.exe> <locators.json>\n", argv[0]);
        return 1;
    }
    SbModule mod;
    if (!sb_mod_from_file(argv[1], &mod)) {
        fprintf(stderr, "sb_mod_from_file failed\n");
        return 3;
    }
    SbLocators loc;
    if (!sb_loc_load_file(argv[2], &loc)) {
        fprintf(stderr, "sb_loc_load_file failed\n");
        sb_mod_free(&mod);
        return 4;
    }
    DfeScan s;
    bool ok = dfe_scan_resolve(&mod, &loc, &s);
    printf("dfe_scan_resolve=%d dpf=0x%08X dp6=0x%08X drl=0x%08X dd=0x%X di=0x%X eid=%u en2=%u en5=%u ctx=%u rtv=%u dmg=%u\n",
           ok ? 1 : 0, s.div_paint_final, s.div_paint_slot6, s.div_req_layout,
           s.drawable_div_off, s.div_interactivity, s.element_id,
           s.eid_name_off_2, s.eid_name_off_5,
           s.renderer_ctx_off, s.renderer_rtv_off, s.renderer_damage_off);
    if (!ok) { sb_loc_free(&loc); sb_mod_free(&mod); return 5; }
    if (s.div_paint_final == s.div_paint_slot6 || s.div_paint_final == s.div_req_layout) {
        fprintf(stderr, "COLLISION DETECTED!\n");
        sb_loc_free(&loc); sb_mod_free(&mod);
        return 6;
    }
    char jbuf[512];
    int jn = dfe_scan_to_json(&s, jbuf, sizeof(jbuf));
    DfeScan s2;
    if (jn <= 0 || !dfe_scan_from_json(jbuf, (size_t)jn, &mod, &s2) || s2.div_paint_final != s.div_paint_final) {
        fprintf(stderr, "JSON roundtrip FAILED!\n");
        sb_loc_free(&loc); sb_mod_free(&mod);
        return 7;
    }
    printf("JSON roundtrip PASSED: %s\n", jbuf);
    sb_loc_free(&loc);
    sb_mod_free(&mod);
    return 0;
}
