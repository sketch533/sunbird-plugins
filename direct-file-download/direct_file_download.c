#define WIN32_LEAN_AND_MEAN
#define UNICODE
#define _UNICODE
#include <windows.h>
#include <winhttp.h>
#include <shellapi.h>
#include <shlobj.h>
#include <objbase.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

/* ---------------- URL & Filename Helpers (unit-testable) ---------------- */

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

/*
 * Checks if URL is an https:// URL on cdn.discordapp.com or media.discordapp.net.
 * Writes path start pointer/len if requested.
 */
static int is_discord_cdn_url_utf8(const char* url, size_t len, const char** out_path, size_t* out_path_len) {
    if (!url || len < 10 || len > 4096) return 0;
    if (!str_starts_with_ci(url, len, "https://")) return 0;

    const char* auth = url + 8;
    const char* end = url + len;
    const char* auth_end = auth;
    while (auth_end < end && *auth_end != '/' && *auth_end != '?' && *auth_end != '#') {
        auth_end++;
    }
    if (auth_end == auth) return 0;

    /* Strip optional userinfo@ */
    const char* host = auth;
    for (const char* p = auth; p < auth_end; p++) {
        if (*p == '@') host = p + 1;
    }

    /* Strip optional :port */
    const char* host_end = host;
    while (host_end < auth_end && *host_end != ':') host_end++;
    size_t host_len = (size_t)(host_end - host);

    if (!str_eq_ci_n(host, host_len, "cdn.discordapp.com") &&
        !str_eq_ci_n(host, host_len, "media.discordapp.net")) {
        return 0;
    }

    if (out_path) *out_path = auth_end;
    if (out_path_len) *out_path_len = (size_t)(end - auth_end);
    return 1;
}

static int path_has_prefix(const char* path, size_t path_len, const char* prefix) {
    size_t plen = strlen(prefix);
    if (path_len < plen) return 0;
    for (size_t i = 0; i < plen; i++) {
        if (ascii_tolower((unsigned char)path[i]) != ascii_tolower((unsigned char)prefix[i])) return 0;
    }
    return 1;
}

static int is_discord_download_url(const char* url, size_t len, int all_cdn) {
    const char* path = NULL;
    size_t path_len = 0;
    if (!is_discord_cdn_url_utf8(url, len, &path, &path_len)) return 0;

    if (path_has_prefix(path, path_len, "/attachments/") ||
        path_has_prefix(path, path_len, "/ephemeral-attachments/")) {
        return 1;
    }
    if (all_cdn) {
        static const char* const extra[] = {
            "/emojis/", "/stickers/", "/avatars/", "/icons/",
            "/banners/", "/splashes/", "/app-assets/"
        };
        for (size_t i = 0; i < sizeof(extra) / sizeof(extra[0]); i++) {
            if (path_has_prefix(path, path_len, extra[i])) return 1;
        }
    }
    return 0;
}

static int hex_val(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static size_t percent_decode_utf8(const char* src, size_t src_len, char* out, size_t out_cap) {
    if (!out || out_cap == 0) return 0;
    size_t o = 0;
    for (size_t i = 0; i < src_len && o + 1 < out_cap; ) {
        if (src[i] == '%' && i + 2 < src_len) {
            int hi = hex_val(src[i + 1]);
            int lo = hex_val(src[i + 2]);
            if (hi >= 0 && lo >= 0) {
                char byte = (char)((hi << 4) | lo);
                out[o++] = byte ? byte : '_';
                i += 3;
                continue;
            }
        }
        out[o++] = src[i++];
    }
    out[o] = '\0';
    return o;
}

static void sanitize_filename_w(wchar_t* name, size_t cap) {
    if (!name || cap == 0) return;
    size_t len = wcslen(name);
    for (size_t i = 0; i < len; i++) {
        wchar_t c = name[i];
        if (c < 0x20 || c == L'<' || c == L'>' || c == L':' || c == L'"' ||
            c == L'/' || c == L'\\' || c == L'|' || c == L'?' || c == L'*') {
            name[i] = L'_';
        }
    }
    /* Trim leading/trailing whitespace and trailing dots */
    size_t start = 0;
    while (start < len && (name[start] == L' ' || name[start] == L'\t')) start++;
    if (start > 0) {
        memmove(name, name + start, (len - start + 1) * sizeof(wchar_t));
        len -= start;
    }
    while (len > 0 && (name[len - 1] == L' ' || name[len - 1] == L'\t' || name[len - 1] == L'.')) {
        name[--len] = L'\0';
    }
    /* Guard against traversal */
    if (len == 0 || wcscmp(name, L".") == 0 || wcscmp(name, L"..") == 0) {
        wcsncpy(name, L"attachment", cap - 1);
        name[cap - 1] = L'\0';
    }
}

static void extract_filename_w(const char* url, size_t len, wchar_t* out, size_t out_cap) {
    if (!out || out_cap < 16) return;
    out[0] = L'\0';

    const char* path_end = url + len;
    for (const char* p = url; p < path_end; p++) {
        if (*p == '?' || *p == '#') {
            path_end = p;
            break;
        }
    }
    const char* last_slash = NULL;
    for (const char* p = url; p < path_end; p++) {
        if (*p == '/') last_slash = p;
    }
    if (!last_slash || last_slash + 1 >= path_end) {
        wcsncpy(out, L"attachment", out_cap - 1);
        out[out_cap - 1] = L'\0';
        return;
    }

    const char* seg = last_slash + 1;
    size_t seg_len = (size_t)(path_end - seg);
    if (seg_len > 512) seg_len = 512;

    char decoded[520];
    percent_decode_utf8(seg, seg_len, decoded, sizeof(decoded));

    int wn = MultiByteToWideChar(CP_UTF8, 0, decoded, -1, out, (int)out_cap);
    if (wn <= 0) {
        MultiByteToWideChar(CP_ACP, 0, decoded, -1, out, (int)out_cap);
    }
    out[out_cap - 1] = L'\0';
    sanitize_filename_w(out, out_cap);

    /* Keep filename reasonably short while preserving extension */
    size_t wlen = wcslen(out);
    if (wlen > 180) {
        wchar_t ext[32] = {0};
        wchar_t* dot = wcsrchr(out, L'.');
        if (dot && dot > out && wcslen(dot) <= 16) {
            wcsncpy(ext, dot, 31);
        }
        size_t ext_len = wcslen(ext);
        size_t keep = 180 - ext_len;
        if (keep < 16) keep = 16;
        out[keep] = L'\0';
        if (ext_len > 0) wcsncat(out, ext, out_cap - wcslen(out) - 1);
    }
}

#ifdef DFD_UNIT_TEST
int main(void) {
    int fails = 0;
    const char* u1 = "https://cdn.discordapp.com/attachments/123/456/my%20file%20%D0%BF%D1%80%D0%B8%D0%B2%D0%B5%D1%82.zip?ex=1&hm=2";
    const char* u2 = "https://media.discordapp.net/attachments/1/2/test:bad*.png";
    const char* u3 = "https://cdn.discordapp.com/emojis/12345.png";
    const char* u4 = "https://cdn.discordapp.com.evil.test/attachments/1/2/a.exe";
    const char* u5 = "http://cdn.discordapp.com/attachments/1/2/a.png";
    const char* u6 = "https://evil.test/cdn.discordapp.com/attachments/1/2/a.png";

    if (!is_discord_download_url(u1, strlen(u1), 0)) { printf("FAIL u1\n"); fails++; }
    if (!is_discord_download_url(u2, strlen(u2), 0)) { printf("FAIL u2\n"); fails++; }
    if (is_discord_download_url(u3, strlen(u3), 0))  { printf("FAIL u3 all_cdn=0\n"); fails++; }
    if (!is_discord_download_url(u3, strlen(u3), 1)) { printf("FAIL u3 all_cdn=1\n"); fails++; }
    if (is_discord_download_url(u4, strlen(u4), 1))  { printf("FAIL u4 evil subdomain\n"); fails++; }
    if (is_discord_download_url(u5, strlen(u5), 1))  { printf("FAIL u5 http\n"); fails++; }
    if (is_discord_download_url(u6, strlen(u6), 1))  { printf("FAIL u6 evil host\n"); fails++; }

    wchar_t fn[260];
    extract_filename_w(u2, strlen(u2), fn, 260);
    if (wcscmp(fn, L"test_bad_.png") != 0) {
        wprintf(L"FAIL fn u2 got: %ls\n", fn);
        fails++;
    }
    extract_filename_w("https://cdn.discordapp.com/attachments/1/2/..", 45, fn, 260);
    if (wcscmp(fn, L"attachment") != 0) {
        wprintf(L"FAIL fn dotdot got: %ls\n", fn);
        fails++;
    }
    extract_filename_w(u1, strlen(u1), fn, 260);
    if (wcsncmp(fn, L"my file ", 8) != 0 || wcslen(fn) < 12) {
        wprintf(L"FAIL fn u1 got: %ls\n", fn);
        fails++;
    }

    if (fails == 0) {
        printf("DFD unit tests: ALL PASSED\n");
        return 0;
    }
    printf("DFD unit tests: %d FAILED\n", fails);
    return 1;
}
#else

/* ---------------- Sunbird Native ABI & Plugin Implementation ---------------- */

#include "../common/sb_scan.h"
#include "dfd_scan.h"

#define MAX_DOWNLOAD_BYTES (512ULL * 1024ULL * 1024ULL)
#define EVENT_RING_CAP 32
#define EVENT_STR_CAP 260

#ifndef WINHTTP_OPTION_REDIRECT_POLICY
#define WINHTTP_OPTION_REDIRECT_POLICY 88
#endif
#ifndef WINHTTP_OPTION_REDIRECT_POLICY_ALWAYS
#define WINHTTP_OPTION_REDIRECT_POLICY_ALWAYS 2
#endif

static const GUID kFOLDERID_Downloads = {
    0x374DE290, 0x123F, 0x4565, { 0x91, 0x64, 0x39, 0xC4, 0x92, 0x5E, 0x46, 0x7B }
};

typedef struct RustString {
    size_t cap;
    const char* ptr;
    size_t len;
} RustString;

typedef void* (*OpenUrlInnerFn)(const RustString* url);
typedef void* (*GpuiOpenUrlFn)(void* self, const char* ptr, size_t len);

static SunbirdApi g_api;
static OpenUrlInnerFn g_orig_open_url = NULL;
static GpuiOpenUrlFn g_orig_gpui_open_url = NULL;
static volatile LONG g_live = 0;
static DfdScan g_scan;
static char g_cache_tag[24] = "none";

static SRWLOCK g_cfg_lock = SRWLOCK_INIT;
static int g_cfg_enabled = 1;
static int g_cfg_all_cdn = 0;
static int g_cfg_fallback = 1;
static wchar_t g_cfg_dir[MAX_PATH] = {0};

static SRWLOCK g_ev_lock = SRWLOCK_INIT;
static char g_events[EVENT_RING_CAP][EVENT_STR_CAP];
static size_t g_ev_head = 0;
static size_t g_ev_tail = 0;
static char g_last_diag[160] = "none";

static volatile LONG g_ok_count = 0;
static volatile LONG g_err_count = 0;
static volatile LONG g_pending = 0;

static void sb_log(uint32_t level, const char* msg) {
    if (g_api.log && msg) g_api.log(g_api.context, level, (const uint8_t*)msg, strlen(msg));
}

static void sanitize_event_field(char* s) {
    for (; *s; s++) {
        if (*s == '\n' || *s == '\r' || *s == '|') *s = ' ';
    }
}

static void push_event(const char* kind, const wchar_t* wname, const char* detail) {
    char name_utf8[160];
    name_utf8[0] = '\0';
    if (wname) {
        WideCharToMultiByte(CP_UTF8, 0, wname, -1, name_utf8, (int)sizeof(name_utf8), NULL, NULL);
        name_utf8[sizeof(name_utf8) - 1] = '\0';
    }
    sanitize_event_field(name_utf8);

    char det[96];
    snprintf(det, sizeof(det), "%s", detail ? detail : "");
    sanitize_event_field(det);

    char line[EVENT_STR_CAP];
    snprintf(line, sizeof(line), "%s|%s|%s", kind, name_utf8, det);

    AcquireSRWLockExclusive(&g_ev_lock);
    snprintf(g_events[g_ev_tail], EVENT_STR_CAP, "%s", line);
    g_ev_tail = (g_ev_tail + 1) % EVENT_RING_CAP;
    if (g_ev_tail == g_ev_head) {
        g_ev_head = (g_ev_head + 1) % EVENT_RING_CAP;
    }
    snprintf(g_last_diag, sizeof(g_last_diag), "%s", line);
    ReleaseSRWLockExclusive(&g_ev_lock);
}

static int resolve_download_dir(wchar_t* out, size_t out_cap) {
    if (!out || out_cap == 0) return 0;
    out[0] = L'\0';

    AcquireSRWLockShared(&g_cfg_lock);
    wcsncpy(out, g_cfg_dir, out_cap - 1);
    out[out_cap - 1] = L'\0';
    ReleaseSRWLockShared(&g_cfg_lock);

    if (out[0] != L'\0') {
        int rc = SHCreateDirectoryExW(NULL, out, NULL);
        if (rc == ERROR_SUCCESS || rc == ERROR_FILE_EXISTS || rc == ERROR_ALREADY_EXISTS) {
            return 1;
        }
        return 0;
    }

    PWSTR known = NULL;
    HRESULT hr = SHGetKnownFolderPath(&kFOLDERID_Downloads, 0, NULL, &known);
    if (SUCCEEDED(hr) && known) {
        wcsncpy(out, known, out_cap - 1);
        out[out_cap - 1] = L'\0';
        CoTaskMemFree(known);
        return out[0] != L'\0';
    }
    if (known) CoTaskMemFree(known);
    return 0;
}

static HANDLE create_unique_file(const wchar_t* dir, const wchar_t* filename, wchar_t* out_path, size_t out_cap) {
    wchar_t stem[200];
    wchar_t ext[40];
    stem[0] = L'\0';
    ext[0] = L'\0';

    const wchar_t* dot = wcsrchr(filename, L'.');
    if (dot && dot > filename && wcslen(dot) <= 16) {
        size_t slen = (size_t)(dot - filename);
        if (slen >= 199) slen = 199;
        wcsncpy(stem, filename, slen);
        stem[slen] = L'\0';
        wcsncpy(ext, dot, 39);
        ext[39] = L'\0';
    } else {
        wcsncpy(stem, filename, 199);
        stem[199] = L'\0';
    }

    for (int i = 0; i <= 999; i++) {
        int n;
        if (i == 0) {
            n = swprintf(out_path, out_cap, L"%ls\\%ls%ls", dir, stem, ext);
        } else {
            n = swprintf(out_path, out_cap, L"%ls\\%ls (%d)%ls", dir, stem, i, ext);
        }
        if (n <= 0 || (size_t)n >= out_cap) return INVALID_HANDLE_VALUE;

        HANDLE h = CreateFileW(out_path, GENERIC_WRITE, FILE_SHARE_READ, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
        if (h != INVALID_HANDLE_VALUE) return h;
        DWORD err = GetLastError();
        if (err != ERROR_FILE_EXISTS && err != ERROR_ALREADY_EXISTS) {
            return INVALID_HANDLE_VALUE;
        }
    }
    return INVALID_HANDLE_VALUE;
}

typedef struct DownloadJob {
    char* url_utf8;
    size_t url_len;
    int fallback_to_browser;
} DownloadJob;

static DWORD WINAPI download_thread(LPVOID param) {
    DownloadJob* job = (DownloadJob*)param;
    if (!job || !job->url_utf8) {
        free(job);
        InterlockedDecrement(&g_pending);
        return 0;
    }

    wchar_t wname[220];
    extract_filename_w(job->url_utf8, job->url_len, wname, sizeof(wname) / sizeof(wname[0]));

    int wlen = MultiByteToWideChar(CP_UTF8, 0, job->url_utf8, (int)job->url_len, NULL, 0);
    wchar_t* wurl = (wlen > 0) ? (wchar_t*)calloc((size_t)wlen + 1, sizeof(wchar_t)) : NULL;
    if (wurl) {
        MultiByteToWideChar(CP_UTF8, 0, job->url_utf8, (int)job->url_len, wurl, wlen);
        wurl[wlen] = L'\0';
    }

    int ok = 0;
    uint64_t total_bytes = 0;
    char err_msg[96] = "download failed";
    wchar_t final_path[MAX_PATH * 2];
    final_path[0] = L'\0';
    HANDLE hFile = INVALID_HANDLE_VALUE;

    HINTERNET hSess = NULL;
    HINTERNET hConn = NULL;
    HINTERNET hReq = NULL;
    uint8_t* buf = NULL;

    do {
        if (!wurl) {
            snprintf(err_msg, sizeof(err_msg), "invalid url");
            break;
        }

        wchar_t dir[MAX_PATH];
        if (!resolve_download_dir(dir, sizeof(dir) / sizeof(dir[0]))) {
            snprintf(err_msg, sizeof(err_msg), "downloads folder unavailable");
            break;
        }

        URL_COMPONENTS uc;
        memset(&uc, 0, sizeof(uc));
        uc.dwStructSize = sizeof(uc);
        wchar_t host[256];
        wchar_t path[4096];
        uc.lpszHostName = host;
        uc.dwHostNameLength = (DWORD)(sizeof(host) / sizeof(host[0]));
        uc.lpszUrlPath = path;
        uc.dwUrlPathLength = (DWORD)(sizeof(path) / sizeof(path[0]));
        if (!WinHttpCrackUrl(wurl, 0, 0, &uc) || uc.nScheme != INTERNET_SCHEME_HTTPS) {
            snprintf(err_msg, sizeof(err_msg), "url parse failed");
            break;
        }

        hSess = WinHttpOpen(L"Sunbird-DirectFileDownload/1.0",
                            WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                            WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
        if (!hSess) {
            snprintf(err_msg, sizeof(err_msg), "winhttp open %lu", (unsigned long)GetLastError());
            break;
        }
        WinHttpSetTimeouts(hSess, 10000, 10000, 15000, 60000);

        hConn = WinHttpConnect(hSess, host, uc.nPort ? uc.nPort : INTERNET_DEFAULT_HTTPS_PORT, 0);
        if (!hConn) {
            snprintf(err_msg, sizeof(err_msg), "connect %lu", (unsigned long)GetLastError());
            break;
        }

        hReq = WinHttpOpenRequest(hConn, L"GET", path[0] ? path : L"/",
                                  NULL, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                                  WINHTTP_FLAG_SECURE);
        if (!hReq) {
            snprintf(err_msg, sizeof(err_msg), "request %lu", (unsigned long)GetLastError());
            break;
        }

        DWORD redir_policy = WINHTTP_OPTION_REDIRECT_POLICY_ALWAYS;
        WinHttpSetOption(hReq, WINHTTP_OPTION_REDIRECT_POLICY, &redir_policy, sizeof(redir_policy));

        if (!WinHttpSendRequest(hReq, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
            !WinHttpReceiveResponse(hReq, NULL)) {
            snprintf(err_msg, sizeof(err_msg), "network %lu", (unsigned long)GetLastError());
            break;
        }

        DWORD status = 0;
        DWORD status_sz = sizeof(status);
        if (!WinHttpQueryHeaders(hReq, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                                 WINHTTP_HEADER_NAME_BY_INDEX, &status, &status_sz, WINHTTP_NO_HEADER_INDEX)) {
            snprintf(err_msg, sizeof(err_msg), "status query failed");
            break;
        }
        if (status != 200) {
            snprintf(err_msg, sizeof(err_msg), "HTTP %lu", (unsigned long)status);
            break;
        }

        hFile = create_unique_file(dir, wname, final_path, sizeof(final_path) / sizeof(final_path[0]));
        if (hFile == INVALID_HANDLE_VALUE) {
            snprintf(err_msg, sizeof(err_msg), "create file %lu", (unsigned long)GetLastError());
            break;
        }

        const DWORD CHUNK = 65536;
        buf = (uint8_t*)malloc(CHUNK);
        if (!buf) {
            snprintf(err_msg, sizeof(err_msg), "out of memory");
            break;
        }

        int read_ok = 1;
        for (;;) {
            DWORD got = 0;
            if (!WinHttpReadData(hReq, buf, CHUNK, &got)) {
                snprintf(err_msg, sizeof(err_msg), "read %lu", (unsigned long)GetLastError());
                read_ok = 0;
                break;
            }
            if (got == 0) break;
            if (total_bytes + got > MAX_DOWNLOAD_BYTES) {
                snprintf(err_msg, sizeof(err_msg), "file exceeds 512 MB cap");
                read_ok = 0;
                break;
            }
            DWORD written = 0;
            if (!WriteFile(hFile, buf, got, &written, NULL) || written != got) {
                snprintf(err_msg, sizeof(err_msg), "write %lu", (unsigned long)GetLastError());
                read_ok = 0;
                break;
            }
            total_bytes += got;
        }

        if (read_ok) ok = 1;
    } while (0);

    free(buf);
    if (hReq) WinHttpCloseHandle(hReq);
    if (hConn) WinHttpCloseHandle(hConn);
    if (hSess) WinHttpCloseHandle(hSess);

    if (hFile != INVALID_HANDLE_VALUE) {
        CloseHandle(hFile);
        if (!ok && final_path[0] != L'\0') {
            DeleteFileW(final_path);
        }
    }

    if (ok) {
        InterlockedIncrement(&g_ok_count);
        const wchar_t* saved_base = wcsrchr(final_path, L'\\');
        saved_base = saved_base ? (saved_base + 1) : wname;
        char size_str[32];
        snprintf(size_str, sizeof(size_str), "%llu", (unsigned long long)total_bytes);
        push_event("OK", saved_base, size_str);
    } else {
        InterlockedIncrement(&g_err_count);
        push_event("ERR", wname, err_msg);
        if (job->fallback_to_browser && wurl) {
            ShellExecuteW(NULL, L"open", wurl, NULL, NULL, SW_SHOWNORMAL);
        }
    }

    free(wurl);
    free(job->url_utf8);
    free(job);
    InterlockedDecrement(&g_pending);
    return 0;
}

static int spawn_download(const char* url, size_t len, int fallback) {
    if (!url || len == 0 || len > 4096) return 0;
    DownloadJob* job = (DownloadJob*)calloc(1, sizeof(DownloadJob));
    if (!job) return 0;
    job->url_utf8 = (char*)malloc(len + 1);
    if (!job->url_utf8) {
        free(job);
        return 0;
    }
    memcpy(job->url_utf8, url, len);
    job->url_utf8[len] = '\0';
    job->url_len = len;
    job->fallback_to_browser = fallback;

    InterlockedIncrement(&g_pending);
    HANDLE th = CreateThread(NULL, 0, download_thread, job, 0, NULL);
    if (!th) {
        InterlockedDecrement(&g_pending);
        free(job->url_utf8);
        free(job);
        return 0;
    }
    CloseHandle(th);
    return 1;
}

static void* open_url_inner_detour(const RustString* url) {
    if (InterlockedCompareExchange(&g_live, 0, 0) != 0 && url &&
        ((const uint8_t*)url)[0x18] == 0 && url->ptr && url->len > 0) {
        AcquireSRWLockShared(&g_cfg_lock);
        int enabled = g_cfg_enabled;
        int all_cdn = g_cfg_all_cdn;
        int fallback = g_cfg_fallback;
        ReleaseSRWLockShared(&g_cfg_lock);

        if (enabled && is_discord_download_url(url->ptr, url->len, all_cdn)) {
            if (spawn_download(url->ptr, url->len, fallback)) {
                return NULL; /* Ok(()) */
            }
        }
    }
    return g_orig_open_url ? g_orig_open_url(url) : NULL;
}

static void* gpui_open_url_detour(void* self, const char* ptr, size_t len) {
    if (InterlockedCompareExchange(&g_live, 0, 0) != 0 && ptr && len > 0) {
        AcquireSRWLockShared(&g_cfg_lock);
        int enabled = g_cfg_enabled;
        int all_cdn = g_cfg_all_cdn;
        int fallback = g_cfg_fallback;
        ReleaseSRWLockShared(&g_cfg_lock);

        if (enabled && is_discord_download_url(ptr, len, all_cdn)) {
            if (spawn_download(ptr, len, fallback)) {
                return NULL; /* Ok(()) */
            }
        }
    }
    return g_orig_gpui_open_url ? g_orig_gpui_open_url(self, ptr, len) : NULL;
}

__declspec(dllexport) int32_t sunbird_native_init(const SunbirdApi* api) {
    if (!api || api->version < 1 || !api->hook) return -1;
    g_api = *api;

    HMODULE h_exe = GetModuleHandleW(NULL);
    SbModule mod;
    if (!h_exe || !sb_mod_from_hmodule(h_exe, &mod)) {
        sb_log(0, "direct-file-download v2.0.1: failed to parse Discord.exe PE");
        return -2;
    }

    char cbuf[512];
    size_t clen = 0;
    bool ok = false;
    char tag[24];
    if (sb_cache_get(&g_api, DFD_CACHE_KEY, cbuf, sizeof(cbuf), &clen) &&
        dfd_scan_from_json(cbuf, clen, &mod, &g_scan)) {
        ok = true;
        snprintf(tag, sizeof(tag), "hit");
    } else {
        DWORD t0 = GetTickCount();
        ok = dfd_scan_exe(&mod, &g_scan);
        DWORD dt = GetTickCount() - t0;
        if (ok) {
            snprintf(tag, sizeof(tag), "%lums", (unsigned long)dt);
            if (dfd_scan_to_json(&g_scan, cbuf, sizeof(cbuf)) > 0) {
                sb_cache_put(&g_api, DFD_CACHE_KEY, cbuf);
            }
        } else {
            snprintf(tag, sizeof(tag), "fail");
        }
    }
    AcquireSRWLockExclusive(&g_cfg_lock);
    snprintf(g_cache_tag, sizeof(g_cache_tag), "%s", tag);
    ReleaseSRWLockExclusive(&g_cfg_lock);

    if (!ok) {
        sb_log(0, "direct-file-download v2.0.1: Discord.exe scan failed");
        return -3;
    }

    int hooked = 0;
    if (g_scan.open_url_inner != 0) {
        void* target = (void*)((uint8_t*)mod.base + (uintptr_t)g_scan.open_url_inner);
        void* orig = NULL;
        if (g_api.hook(g_api.context, target, (void*)open_url_inner_detour, &orig) == 0 && orig) {
            g_orig_open_url = (OpenUrlInnerFn)orig;
            hooked++;
        }
    }
    if (g_scan.gpui_open_url != 0) {
        void* target = (void*)((uint8_t*)mod.base + (uintptr_t)g_scan.gpui_open_url);
        void* orig = NULL;
        if (g_api.hook(g_api.context, target, (void*)gpui_open_url_detour, &orig) == 0 && orig) {
            g_orig_gpui_open_url = (GpuiOpenUrlFn)orig;
            hooked++;
        }
    }
    if (hooked == 0) {
        sb_log(0, "direct-file-download v2.0.1: failed to hook open_url targets");
        return -4;
    }
    InterlockedExchange(&g_live, 1);

    char msg[160];
    snprintf(msg, sizeof(msg),
             "direct-file-download v2.0.1: ready (c=%s hooks=%d%d inner=0x%08X gpui=0x%08X)",
             tag, g_orig_open_url != NULL, g_orig_gpui_open_url != NULL,
             g_scan.open_url_inner, g_scan.gpui_open_url);
    sb_log(2, msg);
    return 0;
}

__declspec(dllexport) void sunbird_native_unload(void) {
    InterlockedExchange(&g_live, 0);
}

__declspec(dllexport) void dfd_set_config(const uint8_t* arg, size_t len, SunbirdReply reply, void* slot) {
    char buf[1024];
    size_t n = (len < sizeof(buf) - 1) ? len : (sizeof(buf) - 1);
    if (arg && n > 0) memcpy(buf, arg, n);
    buf[n] = '\0';

    /* Format: "<enabled>,<allCdn>,<fallback>,<customDirUtf8>" */
    char* p = buf;
    char* c1 = strchr(p, ',');
    if (c1) {
        *c1 = '\0';
        int en = atoi(p) ? 1 : 0;
        p = c1 + 1;
        char* c2 = strchr(p, ',');
        if (c2) {
            *c2 = '\0';
            int all = atoi(p) ? 1 : 0;
            p = c2 + 1;
            char* c3 = strchr(p, ',');
            int fb = 1;
            const char* dir_utf8 = "";
            if (c3) {
                *c3 = '\0';
                fb = atoi(p) ? 1 : 0;
                dir_utf8 = c3 + 1;
            } else {
                fb = atoi(p) ? 1 : 0;
            }

            wchar_t wdir[MAX_PATH];
            wdir[0] = L'\0';
            if (dir_utf8[0] != '\0') {
                MultiByteToWideChar(CP_UTF8, 0, dir_utf8, -1, wdir, MAX_PATH);
                wdir[MAX_PATH - 1] = L'\0';
                size_t dl = wcslen(wdir);
                while (dl > 0 && (wdir[dl - 1] == L' ' || wdir[dl - 1] == L'\\' || wdir[dl - 1] == L'/')) {
                    if (dl == 3 && wdir[1] == L':' && (wdir[2] == L'\\' || wdir[2] == L'/')) break;
                    wdir[--dl] = L'\0';
                }
            }

            AcquireSRWLockExclusive(&g_cfg_lock);
            g_cfg_enabled = en;
            g_cfg_all_cdn = all;
            g_cfg_fallback = fb;
            wcsncpy(g_cfg_dir, wdir, MAX_PATH - 1);
            g_cfg_dir[MAX_PATH - 1] = L'\0';
            ReleaseSRWLockExclusive(&g_cfg_lock);
        }
    }
    if (reply) reply(slot, (const uint8_t*)"ok", 2);
}

__declspec(dllexport) void dfd_download(const uint8_t* arg, size_t len, SunbirdReply reply, void* slot) {
    if (!arg || len == 0 || len > 4096) {
        if (reply) reply(slot, (const uint8_t*)"err:empty url", 13);
        return;
    }
    if (!is_discord_cdn_url_utf8((const char*)arg, len, NULL, NULL)) {
        if (reply) reply(slot, (const uint8_t*)"err:disallowed host", 19);
        return;
    }
    AcquireSRWLockShared(&g_cfg_lock);
    int fb = g_cfg_fallback;
    ReleaseSRWLockShared(&g_cfg_lock);

    if (!spawn_download((const char*)arg, len, fb)) {
        if (reply) reply(slot, (const uint8_t*)"err:spawn failed", 16);
        return;
    }
    if (reply) reply(slot, (const uint8_t*)"ok", 2);
}

__declspec(dllexport) void dfd_poll_events(const uint8_t* arg, size_t len, SunbirdReply reply, void* slot) {
    (void)arg; (void)len;
    char out[4096];
    size_t pos = 0;
    out[0] = '\0';

    AcquireSRWLockExclusive(&g_ev_lock);
    while (g_ev_head != g_ev_tail) {
        const char* line = g_events[g_ev_head];
        size_t llen = strlen(line);
        if (pos + llen + 2 >= sizeof(out)) break;
        if (pos > 0) out[pos++] = '\n';
        memcpy(out + pos, line, llen);
        pos += llen;
        out[pos] = '\0';
        g_ev_head = (g_ev_head + 1) % EVENT_RING_CAP;
    }
    ReleaseSRWLockExclusive(&g_ev_lock);

    if (reply) reply(slot, (const uint8_t*)out, pos);
}

__declspec(dllexport) void dfd_status(const uint8_t* arg, size_t len, SunbirdReply reply, void* slot) {
    (void)arg; (void)len;
    AcquireSRWLockShared(&g_cfg_lock);
    int en = g_cfg_enabled;
    int all = g_cfg_all_cdn;
    int fb = g_cfg_fallback;
    char tag[24];
    snprintf(tag, sizeof(tag), "%s", g_cache_tag);
    ReleaseSRWLockShared(&g_cfg_lock);

    AcquireSRWLockShared(&g_ev_lock);
    char diag[160];
    snprintf(diag, sizeof(diag), "%s", g_last_diag);
    ReleaseSRWLockShared(&g_ev_lock);

    LONG okc = InterlockedCompareExchange(&g_ok_count, 0, 0);
    LONG errc = InterlockedCompareExchange(&g_err_count, 0, 0);
    LONG pend = InterlockedCompareExchange(&g_pending, 0, 0);

    char out[320];
    snprintf(out, sizeof(out),
             "v2.0.1 c=%s hooks=%d%d en=%d allCdn=%d fb=%d ok=%ld err=%ld pend=%ld | %s",
             tag, g_orig_open_url != NULL, g_orig_gpui_open_url != NULL, en, all, fb, okc, errc, pend, diag);
    if (reply) reply(slot, (const uint8_t*)out, strlen(out));
}

#endif /* !DFD_UNIT_TEST */
