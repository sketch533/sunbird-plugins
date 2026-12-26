#define VB_UNIT_TEST
#include "volume_booster.c"

#define CHECK(expr) do { \
    if (!(expr)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #expr); \
        exit(1); \
    } \
} while (0)

static int approx_eq(float a, float b, float eps) {
    return fabsf(a - b) <= eps;
}

static void test_gain_curve(void) {
    CHECK(perc_to_source_gain(0.0f, 1) == 1.0f);
    CHECK(perc_to_source_gain(100.0f, 1) == 1.0f);
    CHECK(perc_to_source_gain(199.9f, 1) == 1.0f);
    CHECK(perc_to_source_gain(200.0f, 1) == 1.0f);
    CHECK(perc_to_source_gain(-5.0f, 1) == 1.0f);
    CHECK(perc_to_source_gain((float)NAN, 1) == 1.0f);

    CHECK(approx_eq(perc_to_source_gain(250.0f, 1), 1.4125375f, 0.002f));
    CHECK(approx_eq(perc_to_source_gain(300.0f, 1), 1.9952623f, 0.002f));
    CHECK(approx_eq(perc_to_source_gain(400.0f, 1), 3.9810717f, 0.005f));
    CHECK(approx_eq(perc_to_source_gain(500.0f, 1), 5.6234131f, 0.005f));
    CHECK(approx_eq(perc_to_source_gain(600.0f, 1), 7.9432821f, 0.005f));
    CHECK(approx_eq(perc_to_source_gain(800.0f, 1), 15.848932f, 0.01f));
    CHECK(approx_eq(perc_to_source_gain(1000.0f, 1), 31.622776f, 0.02f));
    CHECK(approx_eq(perc_to_source_gain(1500.0f, 1), 31.622776f, 0.02f));

    float prev = perc_to_source_gain(200.0f, 1);
    for (int p = 205; p <= 1000; p += 5) {
        float cur = perc_to_source_gain((float)p, 1);
        CHECK(cur > prev);
        prev = cur;
    }

    CHECK(approx_eq(perc_to_source_gain(400.0f, 0), 3.9810717f, 0.005f));
    CHECK(perc_to_source_gain(470.0f, 0) == FALLBACK_SOURCE_GAIN);
    CHECK(perc_to_source_gain(1000.0f, 0) == FALLBACK_SOURCE_GAIN);
}

static void test_user_and_stream_independence(void) {
    g_boost_len = 0;
    const uint64_t uid = 206398786069594113ULL;
    CHECK(set_boost_locked(uid, 0, 350.0f));
    CHECK(set_boost_locked(uid, 1, 600.0f));
    CHECK(!set_boost_locked(uid, 0, 350.02f));

    size_t u = 0, s = 0;
    count_boosts_locked(&u, &s);
    CHECK(u == 1 && s == 1);
    CHECK(approx_eq(get_boost_locked(uid, 0), 350.0f, 0.001f));
    CHECK(approx_eq(get_boost_locked(uid, 1), 600.0f, 0.001f));

    CHECK(set_boost_locked(uid, 0, 100.0f));
    count_boosts_locked(&u, &s);
    CHECK(u == 0 && s == 1);
    CHECK(get_boost_locked(uid, 0) == 0.0f);
    CHECK(approx_eq(get_boost_locked(uid, 1), 600.0f, 0.001f));

    CHECK(set_boost_locked(uid, 0, 420.0f));
    CHECK(set_boost_locked(uid, 1, 200.0f));
    count_boosts_locked(&u, &s);
    CHECK(u == 1 && s == 0);
    CHECK(approx_eq(get_boost_locked(uid, 0), 420.0f, 0.001f));
    CHECK(get_boost_locked(uid, 1) == 0.0f);
}

static void test_json_roundtrip(void) {
    const char* sample =
        "{\"206398786069594113\":243.00,"
        "\"s:206398786069594113\":500.00,"
        "\"bad\":400.00,"
        "\"123\":400.00,"
        "\"206398786069594114\":150.00,"
        "\"206398786069594115\":1200.00,"
        "\"s:206398786069594116\":750.50,"
        "\"206398786069594113\":310.25}";
    deserialize_boosts_buf(sample);
    size_t u = 0, s = 0;
    count_boosts_locked(&u, &s);
    CHECK(u == 1 && s == 2);
    CHECK(approx_eq(get_boost_locked(206398786069594113ULL, 0), 310.25f, 0.001f));
    CHECK(approx_eq(get_boost_locked(206398786069594113ULL, 1), 500.0f, 0.001f));
    CHECK(approx_eq(get_boost_locked(206398786069594116ULL, 1), 750.5f, 0.001f));

    char buf[512];
    size_t n = serialize_boosts_buf(buf, sizeof(buf));
    CHECK(n > 0);
    CHECK(strcmp(buf,
        "{\"206398786069594113\":310.25,\"s:206398786069594113\":500.00,\"s:206398786069594116\":750.50}") == 0);

    deserialize_boosts_buf(buf);
    count_boosts_locked(&u, &s);
    CHECK(u == 1 && s == 2);
    CHECK(approx_eq(get_boost_locked(206398786069594113ULL, 0), 310.25f, 0.001f));
    CHECK(approx_eq(get_boost_locked(206398786069594113ULL, 1), 500.0f, 0.001f));
    CHECK(approx_eq(get_boost_locked(206398786069594116ULL, 1), 750.5f, 0.001f));
}

static void test_parse_user_str(void) {
    CHECK(parse_user_str((const uint8_t*)"206398786069594113", 18) == 206398786069594113ULL);
    CHECK(parse_user_str((const uint8_t*)"18446744073709551615", 20) == UINT64_MAX);
    CHECK(parse_user_str((const uint8_t*)"18446744073709551616", 20) == 0);
    CHECK(parse_user_str((const uint8_t*)"99999999999999999999", 20) == 0);
    CHECK(parse_user_str((const uint8_t*)"", 0) == 0);
    CHECK(parse_user_str((const uint8_t*)"12345a", 6) == 0);
    CHECK(parse_user_str(NULL, 5) == 0);
    CHECK(parse_user_str((const uint8_t*)"123456789012345678901", 21) == 0);
}

int main(void) {
    test_gain_curve();
    test_user_and_stream_independence();
    test_json_roundtrip();
    test_parse_user_str();
    printf("ALL VOLUME-BOOSTER UNIT TESTS PASSED\n");
    return 0;
}
