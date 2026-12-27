#include "sb_scan.h"

#define CHECK(cond, msg) do { \
    if (!(cond)) { \
        fprintf(stderr, "FAIL: %s (line %d)\n", msg, __LINE__); \
        return 1; \
    } \
} while (0)

int main(void) {
    /* 1. JSON parser tests */
    const char* js =
        "{\"base\":140694542749696,\"results\":{"
        "\"a\":{\"Ok\":{\"val\":42,\"arr\":[10,20,30,40],\"nested\":{\"k\":\"v\"}}},"
        "\"b\":{\"Err\":\"nope\"}}}";
    size_t len = strlen(js);
    uint64_t base = 0;
    CHECK(sb_json_get_u64(js, 0, len, "base", &base), "base u64");
    CHECK(base == 140694542749696ULL, "base value");

    size_t rs = 0, re = 0, as = 0, ae = 0, ok_s = 0, ok_e = 0;
    CHECK(sb_json_find_field(js, 0, len, "results", &rs, &re), "results");
    CHECK(sb_json_find_field(js, rs, re, "a", &as, &ae), "a");
    CHECK(sb_json_find_field(js, as, ae, "Ok", &ok_s, &ok_e), "a.Ok");
    uint64_t val = 0;
    CHECK(sb_json_get_u64(js, ok_s, ok_e, "val", &val) && val == 42, "a.Ok.val");
    size_t arr[4] = {0};
    CHECK(sb_json_get_u64_arr(js, ok_s, ok_e, "arr", arr, 4), "a.Ok.arr");
    CHECK(arr[0] == 10 && arr[1] == 20 && arr[2] == 30 && arr[3] == 40, "arr values");
    CHECK(!sb_json_get_u64(js, ok_s, ok_e, "missing", &val), "missing field");

    /* 2. Live PE module parsing (self executable) */
    SbModule mod;
    CHECK(sb_mod_from_hmodule(GetModuleHandleW(NULL), &mod), "sb_mod_from_hmodule(self)");
    CHECK(!mod.is_file, "is_file false");
    CHECK(mod.size_of_image > 0x1000, "size_of_image");
    CHECK(sb_sec_has(&mod.text) && sb_sec_has(&mod.rdata), "has .text/.rdata");

    /* 3. Pattern search & .pdata lookup */
    uint32_t main_rva = (uint32_t)((uintptr_t)(void*)main - (uintptr_t)mod.base);
    CHECK(sb_in_text(&mod, main_rva), "main in .text");
    if (mod.pdata_count > 0) {
        uint32_t beg = 0, end = 0;
        CHECK(sb_find_func(&mod, main_rva, &beg, &end), "sb_find_func(main)");
        CHECK(beg <= main_rva && main_rva < end, "main inside pdata range");
    }

    static const char marker[] = "SB_SCAN_SELF_TEST_MARKER_9381";
    uint32_t str_rvas[4] = {0};
    size_t ns = sb_find_str_rdata(&mod, marker, str_rvas, 4);
    CHECK(ns >= 1, "sb_find_str_rdata found marker");
    CHECK(sb_in_rdata(&mod, str_rvas[0]), "marker in .rdata");

    uint8_t pat[8] = { 'S', 'B', '_', 0xAA, 'C', 'A', 'N', '_' };
    uint8_t mask[8] = { 1, 1, 1, 0, 1, 1, 1, 1 };
    uint32_t hit = 0;
    CHECK(sb_find_pattern(&mod, str_rvas[0] - 8u, str_rvas[0] + (uint32_t)sizeof(marker), pat, mask, sizeof(pat), &hit),
          "sb_find_pattern wildcard");
    CHECK(hit == str_rvas[0], "wildcard match equals exact match");

    printf("test_sb_scan: ALL PASSED (pdata_count=%u, text_sz=0x%x, rdata_sz=0x%x)\n",
           mod.pdata_count, mod.text.vsize, mod.rdata.vsize);
    return 0;
}
