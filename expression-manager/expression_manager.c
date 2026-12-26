#define WIN32_LEAN_AND_MEAN
#define UNICODE
#define _UNICODE
#include <windows.h>
#include <winhttp.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---------------- URL Validation & Base64 (unit-testable) ---------------- */

static int ascii_tolower(int c) {
    return (c >= 'A' && c <= 'Z') ? (c + ('a' - 'A')) : c;
}

static int str_starts_with_ci(const char* s, size_t len, const char* prefix) {
    size_t plen = strlen(prefix);
    if (len < plen) return 0;
    for (size_t i = 0; i < plen; i++) {
        if (ascii_tolower((unsigned char)s[i]) != ascii_tolower((unsigned char)prefix[i])) return 0;
    }
    return 1;
}

static int str_eq_ci_n(const char* a, size_t alen, const char* b) {
    size_t blen = strlen(b);
    if (alen != blen) return 0;
    for (size_t i = 0; i < alen; i++) {
        if (ascii_tolower((unsigned char)a[i]) != ascii_tolower((unsigned char)b[i])) return 0;
    }
    return 1;
}

static int is_allowed_discord_url(const char* url, size_t len) {
    if (!url || len < 10 || len > 2048) return 0;
    if (!str_starts_with_ci(url, len, "https://")) return 0;

    const char* auth = url + 8;
    const char* end = url + len;
    const char* auth_end = auth;
    while (auth_end < end && *auth_end != '/' && *auth_end != '?' && *auth_end != '#') {
        auth_end++;
    }
    if (auth_end == auth) return 0;

    const char* host = auth;
    for (const char* p = auth; p < auth_end; p++) {
        if (*p == '@') host = p + 1;
    }
    const char* host_end = host;
    while (host_end < auth_end && *host_end != ':') host_end++;
    size_t host_len = (size_t)(host_end - host);

    return str_eq_ci_n(host, host_len, "cdn.discordapp.com") ||
           str_eq_ci_n(host, host_len, "media.discordapp.net");
}

static size_t base64_encode(const uint8_t* in, size_t in_len, char* out) {
    static const char alpha[65] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    size_t o = 0;
    for (size_t i = 0; i < in_len; i += 3) {
        uint32_t b0 = in[i];
        uint32_t b1 = (i + 1 < in_len) ? in[i + 1] : 0;
        uint32_t b2 = (i + 2 < in_len) ? in[i + 2] : 0;
        uint32_t trip = (b0 << 16) | (b1 << 8) | b2;
        out[o++] = alpha[(trip >> 18) & 63];
        out[o++] = alpha[(trip >> 12) & 63];
        out[o++] = (i + 1 < in_len) ? alpha[(trip >> 6) & 63] : '=';
        out[o++] = (i + 2 < in_len) ? alpha[trip & 63] : '=';
    }
    out[o] = '\0';
    return o;
}

#ifdef EM_UNIT_TEST
int main(void) {
    int fails = 0;
    const char* ok1 = "https://cdn.discordapp.com/emojis/123456789.png?size=128&quality=lossless";
    const char* ok2 = "https://media.discordapp.net/stickers/987654321.gif?size=320";
    const char* bad1 = "http://cdn.discordapp.com/emojis/123.png";
    const char* bad2 = "https://cdn.discordapp.com.evil.test/emojis/123.png";
    const char* bad3 = "https://evil.test/cdn.discordapp.com/emojis/123.png";

    if (!is_allowed_discord_url(ok1, strlen(ok1))) { printf("FAIL ok1\n"); fails++; }
    if (!is_allowed_discord_url(ok2, strlen(ok2))) { printf("FAIL ok2\n"); fails++; }
    if (is_allowed_discord_url(bad1, strlen(bad1))) { printf("FAIL bad1\n"); fails++; }
    if (is_allowed_discord_url(bad2, strlen(bad2))) { printf("FAIL bad2\n"); fails++; }
    if (is_allowed_discord_url(bad3, strlen(bad3))) { printf("FAIL bad3\n"); fails++; }

    char b64[64];
    base64_encode((const uint8_t*)"Hello!", 6, b64);
    if (strcmp(b64, "SGVsbG8h") != 0) { printf("FAIL b64 Hello! got %s\n", b64); fails++; }
    base64_encode((const uint8_t*)"a", 1, b64);
    if (strcmp(b64, "YQ==") != 0) { printf("FAIL b64 a got %s\n", b64); fails++; }
    base64_encode((const uint8_t*)"ab", 2, b64);
    if (strcmp(b64, "YWI=") != 0) { printf("FAIL b64 ab got %s\n", b64); fails++; }

    if (fails == 0) {
        printf("EM unit tests: ALL PASSED\n");
        return 0;
    }
    printf("EM unit tests: %d FAILED\n", fails);
    return 1;
}
#else

/* ---------------- Sunbird Zero-Hook Native Helper ---------------- */

#define MAX_IMAGE_BYTES (2u * 1024u * 1024u)

#ifndef WINHTTP_OPTION_REDIRECT_POLICY
#define WINHTTP_OPTION_REDIRECT_POLICY 88
#endif
#ifndef WINHTTP_OPTION_REDIRECT_POLICY_ALWAYS
#define WINHTTP_OPTION_REDIRECT_POLICY_ALWAYS 2
#endif

typedef void (*SunbirdReply)(void* slot, const uint8_t* bytes, size_t len);
typedef void (*SunbirdDrawCb)(uintptr_t renderer, int32_t entering);

typedef struct SunbirdApi {
    uint32_t version;
    uintptr_t context;
    void (*log)(uintptr_t context, uint32_t level, const uint8_t* text, size_t len);
    int32_t (*hook)(uintptr_t context, void* target, void* detour, void** original);
    int32_t (*unhook)(uintptr_t context, void* target);
    int32_t (*query)(uintptr_t context, const uint8_t* what, size_t len, SunbirdReply reply, void* slot);
    int32_t (*observe_draw)(uintptr_t context, SunbirdDrawCb cb);
    void (*redraw)(uintptr_t context);
    const void* (*index)(uintptr_t context);
    int32_t (*cached)(uintptr_t context, const uint8_t* name, size_t len, SunbirdReply reply, void* slot);
    int32_t (*cache)(uintptr_t context, const uint8_t* name, size_t len, const uint8_t* value, size_t value_len);
    int32_t (*keep_frames)(uintptr_t context, int32_t on);
    void (*present_again)(uintptr_t context, int32_t pace_with_display);
    int32_t (*backdrop)(uintptr_t context, int32_t drawing, const uint8_t* reason, size_t len);
} SunbirdApi;

static SunbirdApi g_api;
static volatile LONG g_fetches = 0;

static void sb_log(uint32_t level, const char* msg) {
    if (g_api.log && msg) g_api.log(g_api.context, level, (const uint8_t*)msg, strlen(msg));
}

static void reply_str(SunbirdReply reply, void* slot, const char* s) {
    if (reply && s) reply(slot, (const uint8_t*)s, strlen(s));
}

__declspec(dllexport) int32_t sunbird_native_init(const SunbirdApi* api) {
    if (!api || api->version < 1) return -1;
    g_api = *api;
    sb_log(2, "expression-manager v1.0.0: ready (zero-hook WinHTTP binary helper)");
    return 0;
}

__declspec(dllexport) void sunbird_native_unload(void) {
}

__declspec(dllexport) void em_fetch_b64(const uint8_t* arg, size_t len, SunbirdReply reply, void* slot) {
    if (!reply) return;
    if (!arg || len == 0 || !is_allowed_discord_url((const char*)arg, len)) {
        reply_str(reply, slot, "ERR|disallowed host");
        return;
    }

    int wlen = MultiByteToWideChar(CP_UTF8, 0, (const char*)arg, (int)len, NULL, 0);
    wchar_t* wurl = (wlen > 0) ? (wchar_t*)calloc((size_t)wlen + 1, sizeof(wchar_t)) : NULL;
    if (!wurl) {
        reply_str(reply, slot, "ERR|invalid url");
        return;
    }
    MultiByteToWideChar(CP_UTF8, 0, (const char*)arg, (int)len, wurl, wlen);
    wurl[wlen] = L'\0';

    HINTERNET hSess = NULL;
    HINTERNET hConn = NULL;
    HINTERNET hReq = NULL;
    uint8_t* data = NULL;
    size_t data_len = 0;
    size_t data_cap = 0;
    char err_buf[128] = "ERR|fetch failed";
    int ok = 0;

    do {
        URL_COMPONENTS uc;
        memset(&uc, 0, sizeof(uc));
        uc.dwStructSize = sizeof(uc);
        wchar_t host[256];
        wchar_t path[2048];
        uc.lpszHostName = host;
        uc.dwHostNameLength = (DWORD)(sizeof(host) / sizeof(host[0]));
        uc.lpszUrlPath = path;
        uc.dwUrlPathLength = (DWORD)(sizeof(path) / sizeof(path[0]));
        if (!WinHttpCrackUrl(wurl, 0, 0, &uc) || uc.nScheme != INTERNET_SCHEME_HTTPS) {
            snprintf(err_buf, sizeof(err_buf), "ERR|url parse failed");
            break;
        }

        hSess = WinHttpOpen(L"Sunbird-ExpressionManager/1.0",
                            WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                            WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
        if (!hSess) {
            snprintf(err_buf, sizeof(err_buf), "ERR|winhttp open %lu", (unsigned long)GetLastError());
            break;
        }
        WinHttpSetTimeouts(hSess, 8000, 8000, 10000, 20000);

        hConn = WinHttpConnect(hSess, host, uc.nPort ? uc.nPort : INTERNET_DEFAULT_HTTPS_PORT, 0);
        if (!hConn) {
            snprintf(err_buf, sizeof(err_buf), "ERR|connect %lu", (unsigned long)GetLastError());
            break;
        }

        hReq = WinHttpOpenRequest(hConn, L"GET", path[0] ? path : L"/",
                                  NULL, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                                  WINHTTP_FLAG_SECURE);
        if (!hReq) {
            snprintf(err_buf, sizeof(err_buf), "ERR|request %lu", (unsigned long)GetLastError());
            break;
        }

        DWORD redir = WINHTTP_OPTION_REDIRECT_POLICY_ALWAYS;
        WinHttpSetOption(hReq, WINHTTP_OPTION_REDIRECT_POLICY, &redir, sizeof(redir));

        if (!WinHttpSendRequest(hReq, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
            !WinHttpReceiveResponse(hReq, NULL)) {
            snprintf(err_buf, sizeof(err_buf), "ERR|network %lu", (unsigned long)GetLastError());
            break;
        }

        DWORD status = 0;
        DWORD status_sz = sizeof(status);
        if (!WinHttpQueryHeaders(hReq, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                                 WINHTTP_HEADER_NAME_BY_INDEX, &status, &status_sz, WINHTTP_NO_HEADER_INDEX)) {
            snprintf(err_buf, sizeof(err_buf), "ERR|status failed");
            break;
        }
        if (status != 200) {
            snprintf(err_buf, sizeof(err_buf), "ERR|HTTP %lu", (unsigned long)status);
            break;
        }

        data_cap = 32768;
        data = (uint8_t*)malloc(data_cap);
        if (!data) {
            snprintf(err_buf, sizeof(err_buf), "ERR|oom");
            break;
        }

        uint8_t chunk[16384];
        int read_ok = 1;
        for (;;) {
            DWORD got = 0;
            if (!WinHttpReadData(hReq, chunk, sizeof(chunk), &got)) {
                snprintf(err_buf, sizeof(err_buf), "ERR|read %lu", (unsigned long)GetLastError());
                read_ok = 0;
                break;
            }
            if (got == 0) break;
            if (data_len + got > MAX_IMAGE_BYTES) {
                snprintf(err_buf, sizeof(err_buf), "ERR|image exceeds 2 MB");
                read_ok = 0;
                break;
            }
            if (data_len + got > data_cap) {
                size_t new_cap = data_cap * 2;
                if (new_cap < data_len + got) new_cap = data_len + got;
                if (new_cap > MAX_IMAGE_BYTES) new_cap = MAX_IMAGE_BYTES;
                uint8_t* grown = (uint8_t*)realloc(data, new_cap);
                if (!grown) {
                    snprintf(err_buf, sizeof(err_buf), "ERR|oom");
                    read_ok = 0;
                    break;
                }
                data = grown;
                data_cap = new_cap;
            }
            memcpy(data + data_len, chunk, got);
            data_len += got;
        }

        if (!read_ok) break;
        if (data_len == 0) {
            snprintf(err_buf, sizeof(err_buf), "ERR|empty response");
            break;
        }
        ok = 1;
    } while (0);

    if (hReq) WinHttpCloseHandle(hReq);
    if (hConn) WinHttpCloseHandle(hConn);
    if (hSess) WinHttpCloseHandle(hSess);
    free(wurl);

    if (!ok) {
        free(data);
        reply_str(reply, slot, err_buf);
        return;
    }

    size_t b64_len = ((data_len + 2) / 3) * 4;
    char* out = (char*)malloc(3 + b64_len + 1);
    if (!out) {
        free(data);
        reply_str(reply, slot, "ERR|oom");
        return;
    }
    memcpy(out, "OK|", 3);
    size_t encoded = base64_encode(data, data_len, out + 3);
    free(data);

    InterlockedIncrement(&g_fetches);
    reply(slot, (const uint8_t*)out, 3 + encoded);
    free(out);
}

__declspec(dllexport) void em_status(const uint8_t* arg, size_t len, SunbirdReply reply, void* slot) {
    (void)arg; (void)len;
    LONG f = InterlockedCompareExchange(&g_fetches, 0, 0);
    char out[128];
    snprintf(out, sizeof(out), "v1.0.0 ready (zero-hook WinHTTP binary helper, fetches=%ld)", f);
    reply_str(reply, slot, out);
}

#endif /* !EM_UNIT_TEST */
