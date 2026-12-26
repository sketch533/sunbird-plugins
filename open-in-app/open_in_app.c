#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include <winhttp.h>
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#define FLAG_SPOTIFY (1u << 0)
#define FLAG_STEAM   (1u << 1)
#define FLAG_EPIC    (1u << 2)
#define FLAG_TIDAL   (1u << 3)
#define FLAG_ITUNES  (1u << 4)
#define FLAG_ALL     0x1Fu

static int is_ascii_alpha(wchar_t c) {
    return (c >= L'a' && c <= L'z') || (c >= L'A' && c <= L'Z');
}

static int is_hex_or_dash(wchar_t c) {
    return (c >= L'0' && c <= L'9') ||
           (c >= L'a' && c <= L'f') ||
           (c >= L'A' && c <= L'F') ||
           c == L'-';
}

static int wstr_eq_len_ci(const wchar_t* s, size_t len, const wchar_t* lit) {
    size_t lit_len = wcslen(lit);
    return len == lit_len && _wcsnicmp(s, lit, lit_len) == 0;
}

static const wchar_t* match_seg_slash(const wchar_t* p, const wchar_t* const* list, size_t count, size_t* out_len) {
    for (size_t i = 0; i < count; i++) {
        size_t slen = wcslen(list[i]);
        if (wcsncmp(p, list[i], slen) == 0 && p[slen] == L'/') {
            *out_len = slen;
            return p + slen + 1;
        }
    }
    return NULL;
}

static int is_scheme_registered(const wchar_t* scheme) {
    if (!scheme || !scheme[0]) return 0;
    HKEY hk = NULL;
    if (RegOpenKeyExW(HKEY_CLASSES_ROOT, scheme, 0, KEY_READ, &hk) != ERROR_SUCCESS) {
        return 0;
    }
    int ok = 0;
    if (RegQueryValueExW(hk, L"URL Protocol", NULL, NULL, NULL, NULL) == ERROR_SUCCESS) {
        ok = 1;
    } else {
        HKEY sub = NULL;
        if (RegOpenKeyExW(hk, L"shell\\open\\command", 0, KEY_READ, &sub) == ERROR_SUCCESS) {
            ok = 1;
            RegCloseKey(sub);
        }
    }
    RegCloseKey(hk);
    return ok;
}

static int format_out2(wchar_t* out, size_t cap, const wchar_t* a, const wchar_t* b, size_t b_len) {
    size_t a_len = wcslen(a);
    if (a_len + b_len + 1 > cap) return 0;
    wmemcpy(out, a, a_len);
    wmemcpy(out + a_len, b, b_len);
    out[a_len + b_len] = L'\0';
    return 1;
}

/*
 * Returns:
 *   1 if `url` was rewritten into `out` (and `*out_scheme` set)
 *   0 if not rewritten (if `*out_is_shortlink` == 1, caller should resolve redirect)
 *  -1 if matched a disabled/uninstalled scheme (sets `*out_skip_scheme` if skipped due to not installed)
 */
static int rewrite_url_w_ex(const wchar_t* url, uint32_t flags, int check_installed,
                            wchar_t* out, size_t out_cap,
                            const wchar_t** out_scheme, int* out_is_shortlink,
                            const wchar_t** out_skip_scheme) {
    if (out_scheme) *out_scheme = NULL;
    if (out_is_shortlink) *out_is_shortlink = 0;
    if (out_skip_scheme) *out_skip_scheme = NULL;
    if (!url || !out || out_cap == 0) return 0;

    size_t total_len = wcsnlen(url, 2048);
    if (total_len < 10 || total_len >= 2048) return 0;
    if (_wcsnicmp(url, L"https://", 8) != 0) return 0;

    const wchar_t* host = url + 8;
    const wchar_t* scan = host;
    while (*scan && *scan != L'/' && *scan != L'?' && *scan != L'#') {
        scan++;
    }
    if (*scan != L'/') return 0;
    size_t host_len = (size_t)(scan - host);
    const wchar_t* path = scan; /* starts with '/' */
    size_t path_len = total_len - (size_t)(path - url);

    /* Rule 0: Spotify */
    if (flags & FLAG_SPOTIFY) {
        if (wstr_eq_len_ci(host, host_len, L"spotify.link") && path_len > 1) {
            if (check_installed && !is_scheme_registered(L"spotify")) {
                if (out_skip_scheme) *out_skip_scheme = L"spotify";
                return -1;
            }
            if (out_scheme) *out_scheme = L"spotify";
            if (out_is_shortlink) *out_is_shortlink = 1;
            return 0;
        }
        if (wstr_eq_len_ci(host, host_len, L"open.spotify.com") && path_len > 1) {
            static const wchar_t* const types[] = {
                L"track", L"album", L"artist", L"playlist", L"user", L"episode", L"prerelease"
            };
            const wchar_t* p = path + 1;
            if (wcsncmp(p, L"intl-", 5) == 0 &&
                p[5] >= L'a' && p[5] <= L'z' &&
                p[6] >= L'a' && p[6] <= L'z' &&
                p[7] == L'/') {
                p += 8;
            }
            size_t tlen = 0;
            const wchar_t* type_start = p;
            const wchar_t* id_start = match_seg_slash(p, types, sizeof(types) / sizeof(types[0]), &tlen);
            if (id_start) {
                const wchar_t* id_end = id_start;
                while (*id_end && *id_end != L'?' && *id_end != L'#') {
                    id_end++;
                }
                size_t id_len = (size_t)(id_end - id_start);
                if (id_len > 0) {
                    if (check_installed && !is_scheme_registered(L"spotify")) {
                        if (out_skip_scheme) *out_skip_scheme = L"spotify";
                        return -1;
                    }
                    int n = swprintf(out, out_cap, L"spotify://%.*ls/%.*ls",
                                     (int)tlen, type_start, (int)id_len, id_start);
                    if (n > 0 && (size_t)n < out_cap) {
                        if (out_scheme) *out_scheme = L"spotify";
                        return 1;
                    }
                }
            }
        }
    }

    /* Rule 1: Steam */
    if (flags & FLAG_STEAM) {
        if (wstr_eq_len_ci(host, host_len, L"s.team") && path_len > 1) {
            if (check_installed && !is_scheme_registered(L"steam")) {
                if (out_skip_scheme) *out_skip_scheme = L"steam";
                return -1;
            }
            if (out_scheme) *out_scheme = L"steam";
            if (out_is_shortlink) *out_is_shortlink = 1;
            return 0;
        }
        if ((wstr_eq_len_ci(host, host_len, L"steamcommunity.com") ||
             wstr_eq_len_ci(host, host_len, L"store.steampowered.com") ||
             wstr_eq_len_ci(host, host_len, L"help.steampowered.com")) &&
            path_len > 1) {
            if (check_installed && !is_scheme_registered(L"steam")) {
                if (out_skip_scheme) *out_skip_scheme = L"steam";
                return -1;
            }
            if (format_out2(out, out_cap, L"steam://openurl/", url, total_len)) {
                if (out_scheme) *out_scheme = L"steam";
                return 1;
            }
        }
    }

    /* Rule 2: Epic Games */
    if (flags & FLAG_EPIC) {
        if (wstr_eq_len_ci(host, host_len, L"store.epicgames.com") && path_len > 1) {
            if (check_installed && !is_scheme_registered(L"com.epicgames.launcher")) {
                if (out_skip_scheme) *out_skip_scheme = L"com.epicgames.launcher";
                return -1;
            }
            if (format_out2(out, out_cap, L"com.epicgames.launcher://store/", path + 1, path_len - 1)) {
                if (out_scheme) *out_scheme = L"com.epicgames.launcher";
                return 1;
            }
        }
    }

    /* Rule 3: Tidal */
    if (flags & FLAG_TIDAL) {
        if ((wstr_eq_len_ci(host, host_len, L"tidal.com") ||
             wstr_eq_len_ci(host, host_len, L"listen.tidal.com")) &&
            path_len > 1) {
            static const wchar_t* const types[] = {
                L"track", L"album", L"artist", L"playlist", L"user", L"video", L"mix"
            };
            const wchar_t* p = path + 1;
            if (wcsncmp(p, L"browse/", 7) == 0) p += 7;
            size_t tlen = 0;
            const wchar_t* type_start = p;
            const wchar_t* id_start = match_seg_slash(p, types, sizeof(types) / sizeof(types[0]), &tlen);
            if (id_start) {
                const wchar_t* id_end = id_start;
                while (is_hex_or_dash(*id_end)) id_end++;
                size_t id_len = (size_t)(id_end - id_start);
                if (id_len > 0) {
                    if (check_installed && !is_scheme_registered(L"tidal")) {
                        if (out_skip_scheme) *out_skip_scheme = L"tidal";
                        return -1;
                    }
                    int n = swprintf(out, out_cap, L"tidal://%.*ls/%.*ls",
                                     (int)tlen, type_start, (int)id_len, id_start);
                    if (n > 0 && (size_t)n < out_cap) {
                        if (out_scheme) *out_scheme = L"tidal";
                        return 1;
                    }
                }
            }
        }
    }

    /* Rule 4: iTunes / Apple Music */
    if (flags & FLAG_ITUNES) {
        if ((wstr_eq_len_ci(host, host_len, L"music.apple.com") ||
             wstr_eq_len_ci(host, host_len, L"geo.music.apple.com")) &&
            path_len > 1) {
            static const wchar_t* const types[] = {
                L"album", L"artist", L"playlist", L"song", L"curator"
            };
            const wchar_t* p = path + 1;
            if (is_ascii_alpha(p[0]) && is_ascii_alpha(p[1]) && p[2] == L'/') {
                p += 3;
            }
            size_t tlen = 0;
            const wchar_t* type_start = p;
            const wchar_t* name_start = match_seg_slash(p, types, sizeof(types) / sizeof(types[0]), &tlen);
            if (name_start) {
                const wchar_t* q = name_start;
                while (*q && *q != L'/' && *q != L'?' && *q != L'#') q++;
                size_t name_len = (size_t)(q - name_start);
                const wchar_t* id_start = NULL;
                size_t id_len = 0;
                if (*q == L'/') {
                    q++;
                    id_start = q;
                    while (*q && *q != L'/' && *q != L'?' && *q != L'#') q++;
                    id_len = (size_t)(q - id_start);
                }
                if (name_len > 0 && (*q == L'\0' || *q == L'?' || *q == L'#')) {
                    if (check_installed && !is_scheme_registered(L"itunes")) {
                        if (out_skip_scheme) *out_skip_scheme = L"itunes";
                        return -1;
                    }
                    int n = (id_len > 0)
                        ? swprintf(out, out_cap, L"itunes://music.apple.com/us/%.*ls/%.*ls/%.*ls",
                                   (int)tlen, type_start, (int)name_len, name_start, (int)id_len, id_start)
                        : swprintf(out, out_cap, L"itunes://music.apple.com/us/%.*ls/%.*ls",
                                   (int)tlen, type_start, (int)name_len, name_start);
                    if (n > 0 && (size_t)n < out_cap) {
                        if (out_scheme) *out_scheme = L"itunes";
                        return 1;
                    }
                }
            }
        }
    }

    return 0;
}

#ifdef OIA_UNIT_TEST
static int rewrite_url_w(const wchar_t* url, uint32_t flags, int check_installed,
                         wchar_t* out, size_t out_cap,
                         const wchar_t** out_scheme, int* out_is_shortlink) {
    int rc = rewrite_url_w_ex(url, flags, check_installed, out, out_cap, out_scheme, out_is_shortlink, NULL);
    return (rc > 0) ? 1 : 0;
}
#else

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

typedef HINSTANCE (WINAPI *ShellExecuteWFn)(HWND hwnd, LPCWSTR lpOperation, LPCWSTR lpFile,
                                             LPCWSTR lpParameters, LPCWSTR lpDirectory, INT nShowCmd);
typedef BOOL (WINAPI *ShellExecuteExWFn)(SHELLEXECUTEINFOW* pExecInfo);

static SunbirdApi g_api;
static volatile LONG g_live = 0;
static SRWLOCK g_lock = SRWLOCK_INIT;

static uint32_t g_cfg_flags = FLAG_ALL;
static int g_cfg_check_installed = 1;
static volatile LONG g_rewrite_count = 0;
static char g_last_diag[160] = "none";

static ShellExecuteWFn g_orig_shell_exec_w = NULL;
static ShellExecuteExWFn g_orig_shell_exec_ex_w = NULL;

static void sb_log(uint32_t level, const char* msg) {
    if (g_api.log && msg) g_api.log(g_api.context, level, (const uint8_t*)msg, strlen(msg));
}

static void set_diag_fmt(const char* prefix, const wchar_t* wdetail) {
    char utf8[120];
    utf8[0] = '\0';
    if (wdetail) {
        WideCharToMultiByte(CP_UTF8, 0, wdetail, -1, utf8, (int)sizeof(utf8), NULL, NULL);
        utf8[sizeof(utf8) - 1] = '\0';
    }
    AcquireSRWLockExclusive(&g_lock);
    snprintf(g_last_diag, sizeof(g_last_diag), "%s%s", prefix, utf8);
    ReleaseSRWLockExclusive(&g_lock);
}

static int resolve_redirect_url(const wchar_t* input_url, wchar_t* resolved, size_t resolved_cap) {
    if (!input_url || !resolved || resolved_cap == 0) return 0;
    resolved[0] = L'\0';

    URL_COMPONENTS uc;
    memset(&uc, 0, sizeof(uc));
    uc.dwStructSize = sizeof(uc);
    wchar_t host[256];
    wchar_t path[1536];
    uc.lpszHostName = host;
    uc.dwHostNameLength = (DWORD)(sizeof(host) / sizeof(host[0]));
    uc.lpszUrlPath = path;
    uc.dwUrlPathLength = (DWORD)(sizeof(path) / sizeof(path[0]));

    if (!WinHttpCrackUrl(input_url, 0, 0, &uc)) return 0;

    HINTERNET hSess = WinHttpOpen(L"Sunbird-OpenInApp/1.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                  WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!hSess) return 0;
    WinHttpSetTimeouts(hSess, 3000, 3000, 3000, 3000);

    HINTERNET hConn = WinHttpConnect(hSess, host, uc.nPort ? uc.nPort : INTERNET_DEFAULT_HTTPS_PORT, 0);
    int ok = 0;
    if (hConn) {
        static const wchar_t* const methods[2] = { L"HEAD", L"GET" };
        DWORD flags = (uc.nScheme == INTERNET_SCHEME_HTTPS) ? WINHTTP_FLAG_SECURE : 0;
        for (int attempt = 0; attempt < 2 && !ok; attempt++) {
            HINTERNET hReq = WinHttpOpenRequest(hConn, methods[attempt], path[0] ? path : L"/",
                                                NULL, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
            if (!hReq) continue;
            if (WinHttpSendRequest(hReq, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
                WinHttpReceiveResponse(hReq, NULL)) {
                DWORD bytes = (DWORD)(resolved_cap * sizeof(wchar_t));
                if (WinHttpQueryOption(hReq, WINHTTP_OPTION_URL, resolved, &bytes)) {
                    resolved[resolved_cap - 1] = L'\0';
                    if (_wcsicmp(resolved, input_url) != 0) ok = 1;
                }
            }
            WinHttpCloseHandle(hReq);
        }
        WinHttpCloseHandle(hConn);
    }
    WinHttpCloseHandle(hSess);
    return ok;
}

typedef struct {
    wchar_t url[2048];
    INT show_cmd;
} ShortlinkJob;

static DWORD WINAPI shortlink_thread(LPVOID param) {
    ShortlinkJob* job = (ShortlinkJob*)param;
    if (!job) return 0;

    wchar_t resolved[2048];
    const wchar_t* candidate = job->url;
    if (resolve_redirect_url(job->url, resolved, sizeof(resolved) / sizeof(resolved[0]))) {
        candidate = resolved;
    }

    AcquireSRWLockShared(&g_lock);
    uint32_t flags = g_cfg_flags;
    int check_inst = g_cfg_check_installed;
    ReleaseSRWLockShared(&g_lock);

    wchar_t rewritten[2048];
    const wchar_t* scheme = NULL;
    const wchar_t* skip_scheme = NULL;
    int dummy_short = 0;
    int rc = rewrite_url_w_ex(candidate, flags, check_inst, rewritten,
                              sizeof(rewritten) / sizeof(rewritten[0]),
                              &scheme, &dummy_short, &skip_scheme);

    if (InterlockedCompareExchange(&g_live, 0, 0) != 0 && g_orig_shell_exec_w) {
        if (rc > 0) {
            InterlockedIncrement(&g_rewrite_count);
            set_diag_fmt("short-> ", rewritten);
            g_orig_shell_exec_w(NULL, L"open", rewritten, NULL, NULL, job->show_cmd);
        } else {
            if (skip_scheme) set_diag_fmt("skip (no app): ", skip_scheme);
            else set_diag_fmt("short fallback: ", candidate);
            g_orig_shell_exec_w(NULL, L"open", candidate, NULL, NULL, job->show_cmd);
        }
    }

    free(job);
    return 0;
}

static int spawn_shortlink_worker(const wchar_t* url, INT show_cmd) {
    ShortlinkJob* job = (ShortlinkJob*)calloc(1, sizeof(ShortlinkJob));
    if (!job) return 0;
    wcsncpy(job->url, url, (sizeof(job->url) / sizeof(job->url[0])) - 1);
    job->show_cmd = show_cmd;
    HANDLE th = CreateThread(NULL, 0, shortlink_thread, job, 0, NULL);
    if (!th) {
        free(job);
        return 0;
    }
    CloseHandle(th);
    return 1;
}

/*
 * Returns:
 *   1 if handled (either `rewritten` filled, or async worker spawned if `*out_async` == 1)
 *   0 if passthrough original
 */
static int try_handle_launch(const wchar_t* url, INT show_cmd, int allow_async,
                             wchar_t* rewritten, size_t rewritten_cap, int* out_async) {
    if (out_async) *out_async = 0;
    if (InterlockedCompareExchange(&g_live, 0, 0) == 0 || !url) return 0;

    AcquireSRWLockShared(&g_lock);
    uint32_t flags = g_cfg_flags;
    int check_inst = g_cfg_check_installed;
    ReleaseSRWLockShared(&g_lock);

    const wchar_t* scheme = NULL;
    const wchar_t* skip_scheme = NULL;
    int is_short = 0;
    int rc = rewrite_url_w_ex(url, flags, check_inst, rewritten, rewritten_cap,
                              &scheme, &is_short, &skip_scheme);
    if (rc > 0) {
        InterlockedIncrement(&g_rewrite_count);
        set_diag_fmt("open: ", rewritten);
        return 1;
    }
    if (is_short && allow_async) {
        if (spawn_shortlink_worker(url, show_cmd)) {
            if (out_async) *out_async = 1;
            set_diag_fmt("resolving: ", url);
            return 1;
        }
    }
    if (rc < 0 && skip_scheme) {
        set_diag_fmt("skip (no app): ", skip_scheme);
    }
    return 0;
}

static HINSTANCE WINAPI shell_exec_w_detour(HWND hwnd, LPCWSTR lpOperation, LPCWSTR lpFile,
                                             LPCWSTR lpParameters, LPCWSTR lpDirectory, INT nShowCmd) {
    if (lpFile && (lpOperation == NULL || _wcsicmp(lpOperation, L"open") == 0)) {
        wchar_t rewritten[2048];
        int is_async = 0;
        if (try_handle_launch(lpFile, nShowCmd, 1, rewritten, sizeof(rewritten) / sizeof(rewritten[0]), &is_async)) {
            if (is_async) return (HINSTANCE)33;
            return g_orig_shell_exec_w(hwnd, lpOperation, rewritten, lpParameters, lpDirectory, nShowCmd);
        }
    }
    return g_orig_shell_exec_w(hwnd, lpOperation, lpFile, lpParameters, lpDirectory, nShowCmd);
}

static BOOL WINAPI shell_exec_ex_w_detour(SHELLEXECUTEINFOW* pExecInfo) {
    if (pExecInfo && pExecInfo->cbSize >= sizeof(SHELLEXECUTEINFOW) && pExecInfo->lpFile &&
        (pExecInfo->lpVerb == NULL || _wcsicmp(pExecInfo->lpVerb, L"open") == 0)) {
        wchar_t rewritten[2048];
        int is_async = 0;
        int allow_async = (pExecInfo->fMask & SEE_MASK_NOCLOSEPROCESS) == 0;
        if (try_handle_launch(pExecInfo->lpFile, pExecInfo->nShow, allow_async,
                              rewritten, sizeof(rewritten) / sizeof(rewritten[0]), &is_async)) {
            if (is_async) {
                pExecInfo->hInstApp = (HINSTANCE)33;
                pExecInfo->hProcess = NULL;
                return TRUE;
            }
            if (pExecInfo->cbSize == sizeof(SHELLEXECUTEINFOW)) {
                SHELLEXECUTEINFOW copy = *pExecInfo;
                copy.lpFile = rewritten;
                BOOL ok = g_orig_shell_exec_ex_w(&copy);
                pExecInfo->hInstApp = copy.hInstApp;
                pExecInfo->hProcess = copy.hProcess;
                return ok;
            }
        }
    }
    return g_orig_shell_exec_ex_w(pExecInfo);
}

__declspec(dllexport) int32_t sunbird_native_init(const SunbirdApi* api) {
    if (!api || api->version < 1 || !api->hook) return -1;
    g_api = *api;

    HMODULE shell32 = GetModuleHandleW(L"shell32.dll");
    if (!shell32) shell32 = LoadLibraryW(L"shell32.dll");
    if (!shell32) {
        sb_log(0, "open-in-app: failed to locate shell32.dll");
        return -2;
    }

    FARPROC p_sew = GetProcAddress(shell32, "ShellExecuteW");
    FARPROC p_seexw = GetProcAddress(shell32, "ShellExecuteExW");
    if (!p_sew || !p_seexw) {
        sb_log(0, "open-in-app: failed to resolve ShellExecuteW / ShellExecuteExW");
        return -3;
    }

    void* orig = NULL;
    if (g_api.hook(g_api.context, (void*)p_sew, (void*)shell_exec_w_detour, &orig) != 0 || !orig) {
        sb_log(0, "open-in-app: failed to hook ShellExecuteW");
        return -4;
    }
    g_orig_shell_exec_w = (ShellExecuteWFn)orig;

    orig = NULL;
    if (g_api.hook(g_api.context, (void*)p_seexw, (void*)shell_exec_ex_w_detour, &orig) != 0 || !orig) {
        sb_log(0, "open-in-app: failed to hook ShellExecuteExW");
        return -5;
    }
    g_orig_shell_exec_ex_w = (ShellExecuteExWFn)orig;

    InterlockedExchange(&g_live, 1);
    sb_log(2, "open-in-app v1.0: ready (ShellExecuteW + ShellExecuteExW hooked)");
    return 0;
}

__declspec(dllexport) void sunbird_native_unload(void) {
    InterlockedExchange(&g_live, 0);
}

__declspec(dllexport) void oia_set_config(const uint8_t* arg, size_t len, SunbirdReply reply, void* slot) {
    char buf[64];
    size_t n = len < sizeof(buf) - 1 ? len : sizeof(buf) - 1;
    if (arg && n > 0) memcpy(buf, arg, n);
    buf[n] = '\0';

    unsigned int flags = FLAG_ALL;
    int check_inst = 1;
    if (sscanf(buf, "%u,%d", &flags, &check_inst) >= 2) {
        AcquireSRWLockExclusive(&g_lock);
        g_cfg_flags = (uint32_t)(flags & FLAG_ALL);
        g_cfg_check_installed = check_inst ? 1 : 0;
        ReleaseSRWLockExclusive(&g_lock);
    }
    if (reply) reply(slot, (const uint8_t*)"ok", 2);
}

__declspec(dllexport) void oia_status(const uint8_t* arg, size_t len, SunbirdReply reply, void* slot) {
    (void)arg; (void)len;
    AcquireSRWLockShared(&g_lock);
    uint32_t f = g_cfg_flags;
    int chk = g_cfg_check_installed;
    char diag[160];
    snprintf(diag, sizeof(diag), "%s", g_last_diag);
    ReleaseSRWLockShared(&g_lock);

    LONG cnt = InterlockedCompareExchange(&g_rewrite_count, 0, 0);
    char out[256];
    snprintf(out, sizeof(out),
             "v1.0 hooks=%d%d flags=%u%u%u%u%u check=%d count=%ld | %s",
             g_orig_shell_exec_w != NULL, g_orig_shell_exec_ex_w != NULL,
             (f & FLAG_SPOTIFY) ? 1u : 0u,
             (f & FLAG_STEAM) ? 1u : 0u,
             (f & FLAG_EPIC) ? 1u : 0u,
             (f & FLAG_TIDAL) ? 1u : 0u,
             (f & FLAG_ITUNES) ? 1u : 0u,
             chk, cnt, diag);
    if (reply) reply(slot, (const uint8_t*)out, strlen(out));
}

#endif /* !OIA_UNIT_TEST */
