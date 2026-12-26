#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#define WIN32_LEAN_AND_MEAN
#define COBJMACROS
#include <windows.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

static const GUID kIID_ID3D11Texture2D = {
    0x6f15aaf2, 0xd208, 0x4e89, {0x9a, 0xb4, 0x48, 0x95, 0x35, 0xd3, 0x4f, 0x9c}
};

typedef HRESULT (WINAPI *IzD3DCompileFn)(
    LPCVOID pSrcData, SIZE_T SrcDataSize, LPCSTR pSourceName,
    const D3D_SHADER_MACRO* pDefines, ID3DInclude* pInclude,
    LPCSTR pEntrypoint, LPCSTR pTarget, UINT Flags1, UINT Flags2,
    ID3DBlob** ppCode, ID3DBlob** ppErrorMsgs);

static const char k_vs_src[] =
    "struct VSOut { float4 pos : SV_Position; };\n"
    "VSOut main(uint id : SV_VertexID) {\n"
    "    float2 uv = float2((id << 1) & 2, id & 2);\n"
    "    VSOut o;\n"
    "    o.pos = float4(uv * float2(2.0, -2.0) + float2(-1.0, 1.0), 0.0, 1.0);\n"
    "    return o;\n"
    "}\n";

static const char k_ps_src[] =
    "Texture2D g_tex : register(t0);\n"
    "SamplerState g_samp : register(s0);\n"
    "cbuffer LensCB : register(b0) {\n"
    "    float2 screenSize;\n"
    "    float2 cursorPos;\n"
    "    float lensSize;\n"
    "    float zoom;\n"
    "    float isSquare;\n"
    "    float borderPx;\n"
    "};\n"
    "struct PSIn { float4 pos : SV_Position; };\n"
    "float4 main(PSIn input) : SV_Target {\n"
    "    float2 d = input.pos.xy - cursorPos;\n"
    "    float halfR = lensSize * 0.5;\n"
    "    float dist;\n"
    "    if (isSquare < 0.5) {\n"
    "        dist = length(d) - halfR;\n"
    "    } else {\n"
    "        float2 q = abs(d) - halfR;\n"
    "        dist = length(max(q, 0.0)) + min(max(q.x, q.y), 0.0);\n"
    "    }\n"
    "    float shadowW = max(3.0, borderPx * 2.0);\n"
    "    if (dist > shadowW) discard;\n"
    "    if (dist > 0.0) {\n"
    "        float alpha = smoothstep(shadowW, 0.0, dist) * 0.45;\n"
    "        return float4(0.5, 0.5, 0.5, alpha);\n"
    "    }\n"
    "    float2 samplePx = cursorPos + d / max(zoom, 1.0);\n"
    "    float2 uv = samplePx / screenSize;\n"
    "    float3 col;\n"
    "    if (all(uv >= 0.0) && all(uv <= 1.0)) {\n"
    "        col = g_tex.Sample(g_samp, uv).rgb;\n"
    "    } else {\n"
    "        col = float3(0.03, 0.03, 0.04);\n"
    "    }\n"
    "    float innerGlowSpan = max(1.0, borderPx * 5.0);\n"
    "    if (-dist < innerGlowSpan) {\n"
    "        float g = (1.0 - (-dist) / innerGlowSpan);\n"
    "        col = lerp(col, float3(0.5, 0.5, 0.5), g * g * 0.22);\n"
    "    }\n"
    "    if (dist > -borderPx) {\n"
    "        col = float3(0.502, 0.502, 0.502);\n"
    "    }\n"
    "    float edgeA = smoothstep(0.75, -0.75, dist);\n"
    "    return float4(col, edgeA);\n"
    "}\n";

static HRESULT compile_hlsl(IzD3DCompileFn compile_fn, const char* src, const char* target,
                            ID3DBlob** out_blob, ID3DBlob** out_err) {
    if (!compile_fn || !src || !target || !out_blob) return E_INVALIDARG;
    return compile_fn(src, strlen(src), "image_zoom.hlsl", NULL, NULL, "main", target,
                      (1u << 11) /* D3DCOMPILE_OPTIMIZATION_LEVEL3 */, 0, out_blob, out_err);
}

#define MEDIA_VIEW_RVA       0x0673B080ULL
#define MEDIA_MOUSE_DOWN_RVA 0x066EB820ULL
#define MEDIA_MOUSE_UP_RVA   0x066EB230ULL
#define HITBOX_HOVERED_RVA   0x0A8FD150ULL
#define DRAW_SIG_RVA         0x0D6389ECULL
#define VIEWER_ZOOM_OFF      0x4F8ULL
#define APP_PROPAGATE_OFF    0x5F0ULL
#define RENDERER_RTV_OFF     0x0018ULL
#define RENDERER_DAMAGE_OFF  0x0AD8ULL
#define RENDERER_CTX_OFF     0x1568ULL

#define IZ_HOLD_TIMER_ID     ((UINT_PTR)0x495A4844u)
#define WM_IZ_DEACTIVATE     (WM_APP + 0x5A)
#define IZ_HOLD_MOVE_PX      5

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

typedef void* (*MediaViewFn)(void* out, uint8_t* viewer, const float* rect, float a4,
                             uintptr_t a5, uintptr_t a6, uintptr_t a7, uintptr_t a8, uintptr_t a9);
typedef void (*MediaMouseDownFn)(uintptr_t self, const uint8_t* event, uint8_t phase,
                                 const void* hitbox, void* window, void* app);
typedef uint8_t (*HitboxHoveredFn)(const void* hitbox, void* window);
typedef UINT (WINAPI *GetDpiForWindowFn)(HWND hwnd);

typedef struct {
    float screen_w;
    float screen_h;
    float cursor_x;
    float cursor_y;
    float lens_size;
    float zoom;
    float is_square;
    float border_px;
} LensCB;

static SunbirdApi g_api;
static volatile LONG g_live = 0;
static SRWLOCK g_lock = SRWLOCK_INIT;

static uintptr_t g_base = 0;
static size_t g_img_size = 0;

static MediaViewFn g_orig_media_view = NULL;
static MediaMouseDownFn g_orig_media_mouse_down = NULL;
static MediaMouseDownFn g_orig_media_mouse_up = NULL;
static HitboxHoveredFn g_hitbox_hovered = NULL;
static GetDpiForWindowFn g_get_dpi_for_window = NULL;

/* Configuration & active lens state */
static int g_cfg_enabled = 1;
static int g_cfg_square = 0;
static int g_cfg_nearest = 0;
static int g_cfg_invert_scroll = 1;
static int g_cfg_save_values = 1;
static float g_cfg_zoom_speed = 0.9f;
static int g_cfg_hold_ms = 180;
static float g_cur_size = 560.0f;
static float g_cur_zoom = 2.0f;
static int g_saved_loaded = 0;

static volatile LONG g_lens_active = 0;
static volatile LONG g_lens_dirty_clear = 0;
static volatile LONG g_keep_frames_ok = 0;
static volatile LONG g_suppress_mouseup = 0;
static volatile LONG g_press_pending = 0;
static volatile LONG g_viewer_zoomed = 0;
static ULONGLONG g_press_ms = 0;
static LONG g_press_x = 0;
static LONG g_press_y = 0;
static volatile LONG g_cursor_x = 0;
static volatile LONG g_cursor_y = 0;
static volatile LONG g_activate_count = 0;
static volatile LONG g_draw_count = 0;
static volatile LONG g_obs_installed = 0;
static volatile LONG g_obs_hits = 0;

static HWND g_target_hwnd = NULL;
static HWND g_subclassed_hwnd = NULL;
static WNDPROC g_orig_wndproc = NULL;

static char g_storage_path[MAX_PATH] = {0};
static char g_last_diag[160] = "ready";

/* D3D11 lazy resources (used on draw callback thread) */
static ID3D11Device* g_d3d_dev = NULL;
static ID3D11VertexShader* g_vs = NULL;
static ID3D11PixelShader* g_ps = NULL;
static ID3D11SamplerState* g_samp_linear = NULL;
static ID3D11SamplerState* g_samp_point = NULL;
static ID3D11BlendState* g_blend_state = NULL;
static ID3D11RasterizerState* g_rast_state = NULL;
static ID3D11DepthStencilState* g_depth_state = NULL;
static ID3D11Buffer* g_cbuffer = NULL;
static ID3D11Texture2D* g_copy_tex = NULL;
static ID3D11ShaderResourceView* g_copy_srv = NULL;
static UINT g_copy_w = 0;
static UINT g_copy_h = 0;
static DXGI_FORMAT g_copy_fmt = DXGI_FORMAT_UNKNOWN;
static int g_d3d_failed = 0;

static void sb_log(uint32_t level, const char* msg) {
    if (g_api.log && msg) g_api.log(g_api.context, level, (const uint8_t*)msg, strlen(msg));
}

static void set_diag(const char* msg) {
    if (!msg) return;
    AcquireSRWLockExclusive(&g_lock);
    snprintf(g_last_diag, sizeof(g_last_diag), "%s", msg);
    ReleaseSRWLockExclusive(&g_lock);
}

typedef struct {
    char buf[MAX_PATH];
    size_t len;
} QueryBuf;

static void on_home_reply(void* slot, const uint8_t* bytes, size_t len) {
    QueryBuf* qb = (QueryBuf*)slot;
    if (!qb || !bytes || len == 0) return;
    size_t n = len < sizeof(qb->buf) - 1 ? len : sizeof(qb->buf) - 1;
    memcpy(qb->buf, bytes, n);
    qb->buf[n] = '\0';
    qb->len = n;
}

static void init_storage_path(void) {
    g_storage_path[0] = '\0';
    if (!g_api.query) return;
    QueryBuf qb;
    memset(&qb, 0, sizeof(qb));
    if (g_api.query(g_api.context, (const uint8_t*)"home", 4, on_home_reply, &qb) == 0 && qb.len > 0) {
        char dir[MAX_PATH];
        snprintf(dir, sizeof(dir), "%s\\storage", qb.buf);
        CreateDirectoryA(dir, NULL);
        snprintf(g_storage_path, sizeof(g_storage_path), "%s\\image-zoom.json", dir);
    }
}

static void save_values_locked(void) {
    if (!g_storage_path[0]) return;
    FILE* f = fopen(g_storage_path, "wb");
    if (!f) return;
    fprintf(f, "{\"zoom\":%.4f,\"size\":%.2f}\n", (double)g_cur_zoom, (double)g_cur_size);
    fclose(f);
}

static void load_values_locked(void) {
    if (!g_storage_path[0]) return;
    FILE* f = fopen(g_storage_path, "rb");
    if (!f) return;
    char buf[128];
    size_t n = fread(buf, 1, sizeof(buf) - 1, f);
    fclose(f);
    buf[n] = '\0';
    float z = 0.0f, s = 0.0f;
    const char* pz = strstr(buf, "\"zoom\"");
    const char* ps = strstr(buf, "\"size\"");
    if (pz) {
        const char* col = strchr(pz, ':');
        if (col) z = strtof(col + 1, NULL);
    }
    if (ps) {
        const char* col = strchr(ps, ':');
        if (col) s = strtof(col + 1, NULL);
    }
    if (isfinite(z) && z >= 1.0f && z <= 50.0f &&
        isfinite(s) && s >= 50.0f && s <= 1500.0f) {
        g_cur_zoom = z;
        g_cur_size = s;
        g_saved_loaded = 1;
    }
}

static int is_primary_mouse_down(void) {
    int vk = GetSystemMetrics(SM_SWAPBUTTON) ? VK_RBUTTON : VK_LBUTTON;
    return (GetAsyncKeyState(vk) & 0x8000) != 0;
}

static void activate_lens_ui(HWND hwnd) {
    if (hwnd && IsWindow(hwnd)) {
        KillTimer(hwnd, IZ_HOLD_TIMER_ID);
        POINT pt;
        if (GetCursorPos(&pt) && ScreenToClient(hwnd, &pt)) {
            InterlockedExchange(&g_cursor_x, pt.x);
            InterlockedExchange(&g_cursor_y, pt.y);
        }
    }
    InterlockedExchange(&g_press_pending, 0);
    InterlockedExchange(&g_suppress_mouseup, 1);
    if (InterlockedExchange(&g_lens_active, 1) == 0) {
        InterlockedIncrement(&g_activate_count);
    }
    SetCursor(NULL);
    set_diag("active");
    if (g_api.keep_frames && g_api.present_again) {
        int32_t krc = g_api.keep_frames(g_api.context, 1);
        InterlockedExchange(&g_keep_frames_ok, (krc == 0) ? 1 : 0);
    }
    if (g_api.redraw) g_api.redraw(g_api.context);
}

static void deactivate_lens_ui(bool clear_suppress) {
    HWND hwnd = g_target_hwnd;
    if (hwnd && IsWindow(hwnd)) {
        KillTimer(hwnd, IZ_HOLD_TIMER_ID);
    }
    InterlockedExchange(&g_press_pending, 0);
    if (clear_suppress) {
        InterlockedExchange(&g_suppress_mouseup, 0);
    }
    if (InterlockedExchange(&g_lens_active, 0) == 1) {
        InterlockedExchange(&g_lens_dirty_clear, 1);
        InterlockedExchange(&g_keep_frames_ok, 0);
        AcquireSRWLockShared(&g_lock);
        int do_save = g_cfg_save_values;
        ReleaseSRWLockShared(&g_lock);
        if (do_save) {
            AcquireSRWLockExclusive(&g_lock);
            save_values_locked();
            ReleaseSRWLockExclusive(&g_lock);
        }
        if (g_api.keep_frames) g_api.keep_frames(g_api.context, 0);
        if (g_api.redraw) g_api.redraw(g_api.context);
        SetCursor(LoadCursorW(NULL, MAKEINTRESOURCEW(32512)));
    }
}

static LRESULT CALLBACK discord_wndproc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    WNDPROC orig = g_orig_wndproc ? g_orig_wndproc : DefWindowProcW;
    if (msg == WM_IZ_DEACTIVATE) {
        deactivate_lens_ui(false);
        return 0;
    }
    if (InterlockedCompareExchange(&g_live, 0, 0) != 0) {
        switch (msg) {
            case WM_TIMER: {
                if (wp == IZ_HOLD_TIMER_ID) {
                    if (InterlockedCompareExchange(&g_press_pending, 0, 0) != 0) {
                        if (!is_primary_mouse_down()) {
                            KillTimer(hwnd, IZ_HOLD_TIMER_ID);
                            InterlockedExchange(&g_press_pending, 0);
                        } else {
                            AcquireSRWLockShared(&g_lock);
                            int hold_ms = g_cfg_hold_ms;
                            ReleaseSRWLockShared(&g_lock);
                            if (GetTickCount64() - g_press_ms >= (ULONGLONG)hold_ms) {
                                activate_lens_ui(hwnd);
                            }
                        }
                    } else {
                        KillTimer(hwnd, IZ_HOLD_TIMER_ID);
                    }
                    return 0;
                }
                break;
            }
            case WM_MOUSEMOVE: {
                int x = (int)(short)LOWORD(lp);
                int y = (int)(short)HIWORD(lp);
                InterlockedExchange(&g_cursor_x, x);
                InterlockedExchange(&g_cursor_y, y);
                if (InterlockedCompareExchange(&g_press_pending, 0, 0) != 0) {
                    if (!is_primary_mouse_down()) {
                        KillTimer(hwnd, IZ_HOLD_TIMER_ID);
                        InterlockedExchange(&g_press_pending, 0);
                    } else {
                        LONG dx = (LONG)x - g_press_x;
                        LONG dy = (LONG)y - g_press_y;
                        if (dx < -IZ_HOLD_MOVE_PX || dx > IZ_HOLD_MOVE_PX ||
                            dy < -IZ_HOLD_MOVE_PX || dy > IZ_HOLD_MOVE_PX) {
                            activate_lens_ui(hwnd);
                        }
                    }
                }
                if (InterlockedCompareExchange(&g_lens_active, 0, 0) != 0) {
                    if (!is_primary_mouse_down()) {
                        deactivate_lens_ui(false);
                    } else if (InterlockedCompareExchange(&g_keep_frames_ok, 0, 0) == 0 && g_api.redraw) {
                        g_api.redraw(g_api.context);
                    }
                }
                /* Always forward WM_MOUSEMOVE so GPUI hover/hitbox state stays fresh */
                break;
            }
            case WM_MOUSEWHEEL: {
                if (InterlockedCompareExchange(&g_press_pending, 0, 0) != 0 && is_primary_mouse_down()) {
                    activate_lens_ui(hwnd);
                }
                if (InterlockedCompareExchange(&g_lens_active, 0, 0) != 0) {
                    short delta = (short)HIWORD(wp);
                    if (delta != 0) {
                        int shift_down = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
                        AcquireSRWLockExclusive(&g_lock);
                        float dir = g_cfg_invert_scroll ? 1.0f : -1.0f;
                        float spd = g_cfg_zoom_speed;
                        if (shift_down) {
                            float ns = g_cur_size + ((float)delta / 120.0f) * 100.0f * dir * spd;
                            if (ns < 50.0f) ns = 50.0f;
                            if (ns > 1500.0f) ns = 1500.0f;
                            g_cur_size = ns;
                        } else {
                            float nz = g_cur_zoom + ((float)delta / 120.0f) * dir * spd;
                            if (nz < 1.0f) nz = 1.0f;
                            if (nz > 50.0f) nz = 50.0f;
                            g_cur_zoom = nz;
                        }
                        ReleaseSRWLockExclusive(&g_lock);
                        if (InterlockedCompareExchange(&g_keep_frames_ok, 0, 0) == 0 && g_api.redraw) {
                            g_api.redraw(g_api.context);
                        }
                    }
                    return 0;
                }
                break;
            }
            case WM_SETCURSOR: {
                if (InterlockedCompareExchange(&g_lens_active, 0, 0) != 0 && LOWORD(lp) == HTCLIENT) {
                    SetCursor(NULL);
                    return TRUE;
                }
                break;
            }
            case WM_LBUTTONDOWN:
            case WM_LBUTTONDBLCLK: {
                if (InterlockedCompareExchange(&g_lens_active, 0, 0) == 0 &&
                    InterlockedCompareExchange(&g_press_pending, 0, 0) == 0) {
                    InterlockedExchange(&g_suppress_mouseup, 0);
                }
                break;
            }
            case WM_LBUTTONUP: {
                bool was_lens = (InterlockedCompareExchange(&g_lens_active, 0, 0) != 0) ||
                                (InterlockedCompareExchange(&g_suppress_mouseup, 0, 0) != 0);
                if (was_lens) {
                    deactivate_lens_ui(false);
                } else if (InterlockedExchange(&g_press_pending, 0) == 1) {
                    KillTimer(hwnd, IZ_HOLD_TIMER_ID);
                }
                LPARAM pass_lp = was_lens ? (LPARAM)0xFFF0FFF0u : lp;
                LRESULT lr = CallWindowProcW(orig, hwnd, msg, wp, pass_lp);
                /* Guarantee g_suppress_mouseup cannot leak to next click if release was outside image */
                InterlockedExchange(&g_suppress_mouseup, 0);
                return lr;
            }
            case WM_RBUTTONUP:
            case WM_KILLFOCUS:
            case WM_CAPTURECHANGED:
            case WM_CANCELMODE:
                deactivate_lens_ui(true);
                break;
            case WM_KEYDOWN:
                if (wp == VK_ESCAPE) deactivate_lens_ui(true);
                break;
            default:
                break;
        }
    }
    return CallWindowProcW(orig, hwnd, msg, wp, lp);
}

static void ensure_window_subclass(HWND hwnd) {
    if (!hwnd || !IsWindow(hwnd)) return;
    if (g_subclassed_hwnd == hwnd && g_orig_wndproc != NULL) return;
    if (g_subclassed_hwnd && IsWindow(g_subclassed_hwnd) && g_orig_wndproc) {
        LONG_PTR cur = GetWindowLongPtrW(g_subclassed_hwnd, GWLP_WNDPROC);
        if (cur == (LONG_PTR)discord_wndproc) {
            SetWindowLongPtrW(g_subclassed_hwnd, GWLP_WNDPROC, (LONG_PTR)g_orig_wndproc);
        }
        g_subclassed_hwnd = NULL;
        g_orig_wndproc = NULL;
    }
    WNDPROC prev = (WNDPROC)(void*)SetWindowLongPtrW(hwnd, GWLP_WNDPROC, (LONG_PTR)discord_wndproc);
    if (prev && prev != discord_wndproc) {
        g_orig_wndproc = prev;
        g_subclassed_hwnd = hwnd;
    }
}

typedef struct {
    DWORD pid;
    HWND best_hwnd;
    LONG best_area;
} EnumDiscordCtx;

static BOOL CALLBACK enum_discord_win_cb(HWND hwnd, LPARAM lp) {
    EnumDiscordCtx* ctx = (EnumDiscordCtx*)lp;
    if (!IsWindowVisible(hwnd)) return TRUE;
    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    if (pid != ctx->pid) return TRUE;
    RECT rc;
    if (!GetClientRect(hwnd, &rc)) return TRUE;
    LONG w = rc.right - rc.left;
    LONG h = rc.bottom - rc.top;
    if (w >= 200 && h >= 200) {
        LONG area = w * h;
        if (area > ctx->best_area) {
            ctx->best_area = area;
            ctx->best_hwnd = hwnd;
        }
    }
    return TRUE;
}

static HWND find_discord_hwnd(void) {
    DWORD self_pid = GetCurrentProcessId();
    HWND fg = GetForegroundWindow();
    if (fg && IsWindow(fg)) {
        DWORD pid = 0;
        GetWindowThreadProcessId(fg, &pid);
        if (pid == self_pid) return fg;
    }
    if (g_subclassed_hwnd && IsWindow(g_subclassed_hwnd)) return g_subclassed_hwnd;
    EnumDiscordCtx ctx;
    ctx.pid = self_pid;
    ctx.best_hwnd = NULL;
    ctx.best_area = 0;
    EnumWindows(enum_discord_win_cb, (LPARAM)&ctx);
    return ctx.best_hwnd;
}

static void* media_view_detour(void* out, uint8_t* viewer, const float* rect, float a4,
                                 uintptr_t a5, uintptr_t a6, uintptr_t a7, uintptr_t a8, uintptr_t a9) {
    void* res = g_orig_media_view(out, viewer, rect, a4, a5, a6, a7, a8, a9);
    if (InterlockedCompareExchange(&g_live, 0, 0) != 0 && viewer != NULL) {
        float z = *(const float*)((uintptr_t)viewer + (uintptr_t)VIEWER_ZOOM_OFF);
        LONG zoomed = (isfinite(z) && z > 1.001f) ? 1 : 0;
        InterlockedExchange(&g_viewer_zoomed, zoomed);
    }
    return res;
}

static void media_mouse_down_detour(uintptr_t self, const uint8_t* event, uint8_t phase,
                                    const void* hitbox, void* window, void* app) {
    if (InterlockedCompareExchange(&g_live, 0, 0) != 0 &&
        phase == 0 && event != NULL && event[0x10] == 2 &&
        hitbox != NULL && window != NULL && g_hitbox_hovered != NULL) {
        AcquireSRWLockShared(&g_lock);
        int en = g_cfg_enabled;
        int hold_ms = g_cfg_hold_ms;
        ReleaseSRWLockShared(&g_lock);

        if (!en || InterlockedCompareExchange(&g_viewer_zoomed, 0, 0) != 0) {
            deactivate_lens_ui(true);
            g_orig_media_mouse_down(self, event, phase, hitbox, window, app);
            return;
        }

        if (g_hitbox_hovered(hitbox, window) != 0) {
            HWND hwnd = find_discord_hwnd();
            if (hwnd) {
                ensure_window_subclass(hwnd);
                POINT pt = {0, 0};
                if (GetCursorPos(&pt) && ScreenToClient(hwnd, &pt)) {
                    InterlockedExchange(&g_cursor_x, pt.x);
                    InterlockedExchange(&g_cursor_y, pt.y);
                }
                g_press_x = pt.x;
                g_press_y = pt.y;
                g_target_hwnd = hwnd;

                if (hold_ms <= 0) {
                    if (app != NULL) {
                        *(volatile uint8_t*)((uintptr_t)app + (uintptr_t)APP_PROPAGATE_OFF) = 0;
                    }
                    activate_lens_ui(hwnd);
                    return;
                }

                g_press_ms = GetTickCount64();
                InterlockedExchange(&g_suppress_mouseup, 0);
                InterlockedExchange(&g_press_pending, 1);
                SetTimer(hwnd, IZ_HOLD_TIMER_ID, 20, NULL);
            }
        }
    }
    g_orig_media_mouse_down(self, event, phase, hitbox, window, app);
}

static void media_mouse_up_detour(uintptr_t self, const uint8_t* event, uint8_t phase,
                                  const void* hitbox, void* window, void* app) {
    if (phase == 0 && event != NULL && event[0x10] == 2) {
        if (InterlockedExchange(&g_suppress_mouseup, 0) == 1) {
            deactivate_lens_ui(false);
            if (app != NULL) {
                *(volatile uint8_t*)((uintptr_t)app + (uintptr_t)APP_PROPAGATE_OFF) = 0;
            }
            return;
        }
        if (InterlockedExchange(&g_press_pending, 0) == 1) {
            HWND hwnd = g_target_hwnd;
            if (hwnd && IsWindow(hwnd)) {
                KillTimer(hwnd, IZ_HOLD_TIMER_ID);
            }
        }
    }
    g_orig_media_mouse_up(self, event, phase, hitbox, window, app);
}

static void release_copy_tex(void) {
    if (g_copy_srv) { ID3D11ShaderResourceView_Release(g_copy_srv); g_copy_srv = NULL; }
    if (g_copy_tex) { ID3D11Texture2D_Release(g_copy_tex); g_copy_tex = NULL; }
    g_copy_w = 0;
    g_copy_h = 0;
    g_copy_fmt = DXGI_FORMAT_UNKNOWN;
}

static void release_d3d_resources(void) {
    release_copy_tex();
    if (g_cbuffer) { ID3D11Buffer_Release(g_cbuffer); g_cbuffer = NULL; }
    if (g_depth_state) { ID3D11DepthStencilState_Release(g_depth_state); g_depth_state = NULL; }
    if (g_rast_state) { ID3D11RasterizerState_Release(g_rast_state); g_rast_state = NULL; }
    if (g_blend_state) { ID3D11BlendState_Release(g_blend_state); g_blend_state = NULL; }
    if (g_samp_point) { ID3D11SamplerState_Release(g_samp_point); g_samp_point = NULL; }
    if (g_samp_linear) { ID3D11SamplerState_Release(g_samp_linear); g_samp_linear = NULL; }
    if (g_ps) { ID3D11PixelShader_Release(g_ps); g_ps = NULL; }
    if (g_vs) { ID3D11VertexShader_Release(g_vs); g_vs = NULL; }
    if (g_d3d_dev) { ID3D11Device_Release(g_d3d_dev); g_d3d_dev = NULL; }
    g_d3d_failed = 0;
}

static int init_d3d_resources(ID3D11Device* dev) {
    if (g_d3d_dev == dev && g_vs && g_ps && g_cbuffer) return 1;
    if (g_d3d_dev != dev) release_d3d_resources();
    if (g_d3d_failed) return 0;

    HMODULE d3dc = GetModuleHandleW(L"d3dcompiler_47.dll");
    if (!d3dc) d3dc = LoadLibraryW(L"d3dcompiler_47.dll");
    IzD3DCompileFn compile_fn = d3dc ? (IzD3DCompileFn)(void*)GetProcAddress(d3dc, "D3DCompile") : NULL;
    if (!compile_fn) {
        g_d3d_failed = 1;
        sb_log(0, "image-zoom: D3DCompile unavailable");
        return 0;
    }

    ID3DBlob* vs_blob = NULL;
    ID3DBlob* ps_blob = NULL;
    ID3DBlob* err_blob = NULL;
    if (FAILED(compile_hlsl(compile_fn, k_vs_src, "vs_4_0", &vs_blob, &err_blob)) || !vs_blob) {
        g_d3d_failed = 1;
        sb_log(0, "image-zoom: VS compile failed");
        if (err_blob) err_blob->lpVtbl->Release(err_blob);
        return 0;
    }
    if (err_blob) { err_blob->lpVtbl->Release(err_blob); err_blob = NULL; }

    if (FAILED(compile_hlsl(compile_fn, k_ps_src, "ps_4_0", &ps_blob, &err_blob)) || !ps_blob) {
        g_d3d_failed = 1;
        sb_log(0, "image-zoom: PS compile failed");
        vs_blob->lpVtbl->Release(vs_blob);
        if (err_blob) err_blob->lpVtbl->Release(err_blob);
        return 0;
    }
    if (err_blob) { err_blob->lpVtbl->Release(err_blob); err_blob = NULL; }

    HRESULT hr = ID3D11Device_CreateVertexShader(
        dev, vs_blob->lpVtbl->GetBufferPointer(vs_blob),
        vs_blob->lpVtbl->GetBufferSize(vs_blob), NULL, &g_vs);
    vs_blob->lpVtbl->Release(vs_blob);
    if (FAILED(hr)) { ps_blob->lpVtbl->Release(ps_blob); release_d3d_resources(); g_d3d_failed = 1; return 0; }

    hr = ID3D11Device_CreatePixelShader(
        dev, ps_blob->lpVtbl->GetBufferPointer(ps_blob),
        ps_blob->lpVtbl->GetBufferSize(ps_blob), NULL, &g_ps);
    ps_blob->lpVtbl->Release(ps_blob);
    if (FAILED(hr)) { release_d3d_resources(); g_d3d_failed = 1; return 0; }

    D3D11_SAMPLER_DESC sd;
    memset(&sd, 0, sizeof(sd));
    sd.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    sd.AddressU = D3D11_TEXTURE_ADDRESS_CLAMP;
    sd.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
    sd.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    sd.ComparisonFunc = D3D11_COMPARISON_NEVER;
    sd.MaxLOD = D3D11_FLOAT32_MAX;
    if (FAILED(ID3D11Device_CreateSamplerState(dev, &sd, &g_samp_linear))) {
        release_d3d_resources(); g_d3d_failed = 1; return 0;
    }
    sd.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT;
    if (FAILED(ID3D11Device_CreateSamplerState(dev, &sd, &g_samp_point))) {
        release_d3d_resources(); g_d3d_failed = 1; return 0;
    }

    D3D11_BLEND_DESC bd;
    memset(&bd, 0, sizeof(bd));
    bd.RenderTarget[0].BlendEnable = TRUE;
    bd.RenderTarget[0].SrcBlend = D3D11_BLEND_SRC_ALPHA;
    bd.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
    bd.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
    bd.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
    bd.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
    bd.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
    bd.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    if (FAILED(ID3D11Device_CreateBlendState(dev, &bd, &g_blend_state))) {
        release_d3d_resources(); g_d3d_failed = 1; return 0;
    }

    D3D11_RASTERIZER_DESC rd;
    memset(&rd, 0, sizeof(rd));
    rd.FillMode = D3D11_FILL_SOLID;
    rd.CullMode = D3D11_CULL_NONE;
    rd.ScissorEnable = TRUE;
    rd.DepthClipEnable = FALSE;
    if (FAILED(ID3D11Device_CreateRasterizerState(dev, &rd, &g_rast_state))) {
        release_d3d_resources(); g_d3d_failed = 1; return 0;
    }

    D3D11_DEPTH_STENCIL_DESC dsd;
    memset(&dsd, 0, sizeof(dsd));
    dsd.DepthEnable = FALSE;
    dsd.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
    if (FAILED(ID3D11Device_CreateDepthStencilState(dev, &dsd, &g_depth_state))) {
        release_d3d_resources(); g_d3d_failed = 1; return 0;
    }

    D3D11_BUFFER_DESC cbd;
    memset(&cbd, 0, sizeof(cbd));
    cbd.ByteWidth = sizeof(LensCB);
    cbd.Usage = D3D11_USAGE_DYNAMIC;
    cbd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    cbd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    if (FAILED(ID3D11Device_CreateBuffer(dev, &cbd, NULL, &g_cbuffer))) {
        release_d3d_resources(); g_d3d_failed = 1; return 0;
    }

    ID3D11Device_AddRef(dev);
    g_d3d_dev = dev;
    return 1;
}

static int ensure_copy_tex(ID3D11Device* dev, UINT w, UINT h, DXGI_FORMAT fmt) {
    if (g_copy_tex && g_copy_srv && g_copy_w == w && g_copy_h == h && g_copy_fmt == fmt) return 1;
    release_copy_tex();

    D3D11_TEXTURE2D_DESC td;
    memset(&td, 0, sizeof(td));
    td.Width = w;
    td.Height = h;
    td.MipLevels = 1;
    td.ArraySize = 1;
    td.Format = fmt;
    td.SampleDesc.Count = 1;
    td.Usage = D3D11_USAGE_DEFAULT;
    td.BindFlags = D3D11_BIND_SHADER_RESOURCE;

    if (FAILED(ID3D11Device_CreateTexture2D(dev, &td, NULL, &g_copy_tex)) || !g_copy_tex) return 0;
    if (FAILED(ID3D11Device_CreateShaderResourceView(dev, (ID3D11Resource*)g_copy_tex, NULL, &g_copy_srv)) || !g_copy_srv) {
        release_copy_tex();
        return 0;
    }
    g_copy_w = w;
    g_copy_h = h;
    g_copy_fmt = fmt;
    return 1;
}

static void draw_lens_on_renderer(uintptr_t renderer) {
    if (renderer == 0 || InterlockedCompareExchange(&g_live, 0, 0) == 0 ||
        InterlockedCompareExchange(&g_lens_active, 0, 0) == 0) {
        return;
    }
    if (!is_primary_mouse_down()) {
        InterlockedExchange(&g_lens_active, 0);
        InterlockedExchange(&g_lens_dirty_clear, 1);
        HWND th = g_target_hwnd;
        if (th && IsWindow(th)) PostMessageW(th, WM_IZ_DEACTIVATE, 0, 0);
        return;
    }

    HWND hwnd = g_target_hwnd;
    if (!hwnd || !IsWindow(hwnd)) return;
    RECT rc;
    if (!GetClientRect(hwnd, &rc)) return;
    LONG win_w = rc.right - rc.left;
    LONG win_h = rc.bottom - rc.top;
    if (win_w <= 0 || win_h <= 0) return;

    ID3D11DeviceContext* ctx = *(ID3D11DeviceContext**)(renderer + (uintptr_t)RENDERER_CTX_OFF);
    ID3D11RenderTargetView* rtv = *(ID3D11RenderTargetView**)(renderer + (uintptr_t)RENDERER_RTV_OFF);
    if (!ctx || !rtv) {
        set_diag("err_null_ctx_rtv");
        return;
    }

    ID3D11Resource* res = NULL;
    ID3D11RenderTargetView_GetResource(rtv, &res);
    if (!res) {
        set_diag("err_buf");
        return;
    }
    ID3D11Texture2D* backbuf = NULL;
    HRESULT qi_hr = ID3D11Resource_QueryInterface(res, &kIID_ID3D11Texture2D, (void**)&backbuf);
    ID3D11Resource_Release(res);
    if (FAILED(qi_hr) || !backbuf) {
        set_diag("err_buf");
        return;
    }

    D3D11_TEXTURE2D_DESC bdesc;
    ID3D11Texture2D_GetDesc(backbuf, &bdesc);

    if (bdesc.Width < 200 || bdesc.Height < 200) {
        char msg[96];
        snprintf(msg, sizeof(msg), "skip_sz:%ux%u vs %ldx%ld",
                 (unsigned)bdesc.Width, (unsigned)bdesc.Height, win_w, win_h);
        set_diag(msg);
        ID3D11Texture2D_Release(backbuf);
        return;
    }

    D3D11_RENDER_TARGET_VIEW_DESC rtv_desc;
    memset(&rtv_desc, 0, sizeof(rtv_desc));
    ID3D11RenderTargetView_GetDesc(rtv, &rtv_desc);
    DXGI_FORMAT sample_fmt = (rtv_desc.Format != DXGI_FORMAT_UNKNOWN) ? rtv_desc.Format : bdesc.Format;

    ID3D11Device* dev = NULL;
    ID3D11DeviceContext_GetDevice(ctx, &dev);
    if (!dev) {
        set_diag("err_dev");
        ID3D11Texture2D_Release(backbuf);
        return;
    }

    if (!init_d3d_resources(dev)) {
        set_diag("err_d3d");
        ID3D11Device_Release(dev);
        ID3D11Texture2D_Release(backbuf);
        return;
    }
    if (!ensure_copy_tex(dev, bdesc.Width, bdesc.Height, sample_fmt)) {
        set_diag("err_copy");
        ID3D11Device_Release(dev);
        ID3D11Texture2D_Release(backbuf);
        return;
    }

    /* Copy backbuffer so PS can read undisturbed pixels under the lens */
    if (bdesc.SampleDesc.Count > 1) {
        ID3D11DeviceContext_ResolveSubresource(ctx, (ID3D11Resource*)g_copy_tex, 0,
                                               (ID3D11Resource*)backbuf, 0, sample_fmt);
    } else {
        ID3D11DeviceContext_CopyResource(ctx, (ID3D11Resource*)g_copy_tex, (ID3D11Resource*)backbuf);
    }

    /* Compute cursor & lens metrics in physical backbuffer pixels */
    POINT pt;
    if (GetCursorPos(&pt) && ScreenToClient(hwnd, &pt)) {
        InterlockedExchange(&g_cursor_x, pt.x);
        InterlockedExchange(&g_cursor_y, pt.y);
    } else {
        pt.x = InterlockedCompareExchange(&g_cursor_x, 0, 0);
        pt.y = InterlockedCompareExchange(&g_cursor_y, 0, 0);
    }

    float scale_x = (float)bdesc.Width / (float)win_w;
    float scale_y = (float)bdesc.Height / (float)win_h;
    float dpi_scale = g_get_dpi_for_window ? ((float)g_get_dpi_for_window(hwnd) / 96.0f) : 1.0f;
    if (dpi_scale < 0.5f) dpi_scale = 1.0f;

    AcquireSRWLockShared(&g_lock);
    float lens_px = g_cur_size * dpi_scale;
    float zoom_val = g_cur_zoom;
    int sq = g_cfg_square;
    int nn = g_cfg_nearest;
    ReleaseSRWLockShared(&g_lock);

    float cur_px_x = (float)pt.x * scale_x;
    float cur_px_y = (float)pt.y * scale_y;
    float border_px = 2.0f * dpi_scale;

    float shadow_w = 2.0f * border_px;
    if (shadow_w < 3.0f) shadow_w = 3.0f;
    float rad = lens_px * 0.5f + shadow_w + 4.0f;
    LONG sx0 = (LONG)floorf(cur_px_x - rad);
    LONG sy0 = (LONG)floorf(cur_px_y - rad);
    LONG sx1 = (LONG)ceilf(cur_px_x + rad);
    LONG sy1 = (LONG)ceilf(cur_px_y + rad);
    if (sx0 < 0) sx0 = 0;
    if (sy0 < 0) sy0 = 0;
    if (sx1 > (LONG)bdesc.Width) sx1 = (LONG)bdesc.Width;
    if (sy1 > (LONG)bdesc.Height) sy1 = (LONG)bdesc.Height;
    if (sx1 <= sx0 || sy1 <= sy0) {
        ID3D11Device_Release(dev);
        ID3D11Texture2D_Release(backbuf);
        return;
    }
    D3D11_RECT lens_sc;
    lens_sc.left = sx0;
    lens_sc.top = sy0;
    lens_sc.right = sx1;
    lens_sc.bottom = sy1;

    D3D11_MAPPED_SUBRESOURCE mapped;
    if (SUCCEEDED(ID3D11DeviceContext_Map(ctx, (ID3D11Resource*)g_cbuffer, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) {
        LensCB* cb = (LensCB*)mapped.pData;
        cb->screen_w = (float)bdesc.Width;
        cb->screen_h = (float)bdesc.Height;
        cb->cursor_x = cur_px_x;
        cb->cursor_y = cur_px_y;
        cb->lens_size = lens_px;
        cb->zoom = zoom_val;
        cb->is_square = sq ? 1.0f : 0.0f;
        cb->border_px = border_px;
        ID3D11DeviceContext_Unmap(ctx, (ID3D11Resource*)g_cbuffer, 0);
    }

    /* Save touched D3D11 pipeline state */
    ID3D11RenderTargetView* old_rtvs[8] = {0};
    ID3D11DepthStencilView* old_dsv = NULL;
    ID3D11DeviceContext_OMGetRenderTargets(ctx, 8, old_rtvs, &old_dsv);

    UINT old_num_vp = 16;
    D3D11_VIEWPORT old_vps[16];
    ID3D11DeviceContext_RSGetViewports(ctx, &old_num_vp, old_vps);

    UINT old_num_sc = 16;
    D3D11_RECT old_scs[16];
    ID3D11DeviceContext_RSGetScissorRects(ctx, &old_num_sc, old_scs);

    ID3D11VertexShader* old_vs = NULL;
    ID3D11ClassInstance* old_vs_ci[8] = {0};
    UINT old_vs_nci = 8;
    ID3D11DeviceContext_VSGetShader(ctx, &old_vs, old_vs_ci, &old_vs_nci);

    ID3D11PixelShader* old_ps = NULL;
    ID3D11ClassInstance* old_ps_ci[8] = {0};
    UINT old_ps_nci = 8;
    ID3D11DeviceContext_PSGetShader(ctx, &old_ps, old_ps_ci, &old_ps_nci);

    ID3D11GeometryShader* old_gs = NULL;
    ID3D11ClassInstance* old_gs_ci[8] = {0};
    UINT old_gs_nci = 8;
    ID3D11DeviceContext_GSGetShader(ctx, &old_gs, old_gs_ci, &old_gs_nci);

    ID3D11ShaderResourceView* old_srv = NULL;
    ID3D11DeviceContext_PSGetShaderResources(ctx, 0, 1, &old_srv);

    ID3D11SamplerState* old_samp = NULL;
    ID3D11DeviceContext_PSGetSamplers(ctx, 0, 1, &old_samp);

    ID3D11Buffer* old_cb = NULL;
    ID3D11DeviceContext_PSGetConstantBuffers(ctx, 0, 1, &old_cb);

    ID3D11BlendState* old_blend = NULL;
    FLOAT old_bf[4] = {0};
    UINT old_smask = 0;
    ID3D11DeviceContext_OMGetBlendState(ctx, &old_blend, old_bf, &old_smask);

    ID3D11DepthStencilState* old_dss = NULL;
    UINT old_sref = 0;
    ID3D11DeviceContext_OMGetDepthStencilState(ctx, &old_dss, &old_sref);

    ID3D11RasterizerState* old_rs = NULL;
    ID3D11DeviceContext_RSGetState(ctx, &old_rs);

    ID3D11InputLayout* old_il = NULL;
    ID3D11DeviceContext_IAGetInputLayout(ctx, &old_il);

    D3D11_PRIMITIVE_TOPOLOGY old_topo = D3D11_PRIMITIVE_TOPOLOGY_UNDEFINED;
    ID3D11DeviceContext_IAGetPrimitiveTopology(ctx, &old_topo);

    /* Draw fullscreen triangle with lens SDF pixel shader */
    D3D11_VIEWPORT vp;
    memset(&vp, 0, sizeof(vp));
    vp.Width = (FLOAT)bdesc.Width;
    vp.Height = (FLOAT)bdesc.Height;
    vp.MaxDepth = 1.0f;

    FLOAT bf_zero[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    ID3D11DeviceContext_OMSetRenderTargets(ctx, 1, &rtv, NULL);
    ID3D11DeviceContext_RSSetViewports(ctx, 1, &vp);
    ID3D11DeviceContext_RSSetScissorRects(ctx, 1, &lens_sc);
    ID3D11DeviceContext_RSSetState(ctx, g_rast_state);
    ID3D11DeviceContext_OMSetDepthStencilState(ctx, g_depth_state, 0);
    ID3D11DeviceContext_OMSetBlendState(ctx, g_blend_state, bf_zero, 0xFFFFFFFFu);
    ID3D11DeviceContext_IASetInputLayout(ctx, NULL);
    ID3D11DeviceContext_IASetPrimitiveTopology(ctx, D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ID3D11DeviceContext_VSSetShader(ctx, g_vs, NULL, 0);
    ID3D11DeviceContext_GSSetShader(ctx, NULL, NULL, 0);
    ID3D11DeviceContext_PSSetShader(ctx, g_ps, NULL, 0);
    ID3D11DeviceContext_PSSetShaderResources(ctx, 0, 1, &g_copy_srv);
    ID3D11SamplerState* samp = nn ? g_samp_point : g_samp_linear;
    ID3D11DeviceContext_PSSetSamplers(ctx, 0, 1, &samp);
    ID3D11DeviceContext_PSSetConstantBuffers(ctx, 0, 1, &g_cbuffer);

    ID3D11DeviceContext_Draw(ctx, 3, 0);

    /* Restore saved D3D11 state & release temporary Get* references */
    ID3D11DeviceContext_OMSetRenderTargets(ctx, 8, old_rtvs, old_dsv);
    for (int i = 0; i < 8; i++) {
        if (old_rtvs[i]) ID3D11RenderTargetView_Release(old_rtvs[i]);
    }
    if (old_dsv) ID3D11DepthStencilView_Release(old_dsv);

    ID3D11DeviceContext_RSSetViewports(ctx, old_num_vp, old_vps);
    ID3D11DeviceContext_RSSetScissorRects(ctx, old_num_sc, old_scs);
    ID3D11DeviceContext_VSSetShader(ctx, old_vs, old_vs_ci, old_vs_nci);
    if (old_vs) ID3D11VertexShader_Release(old_vs);
    for (UINT i = 0; i < old_vs_nci && i < 8; i++) {
        if (old_vs_ci[i]) ID3D11ClassInstance_Release(old_vs_ci[i]);
    }

    ID3D11DeviceContext_PSSetShader(ctx, old_ps, old_ps_ci, old_ps_nci);
    if (old_ps) ID3D11PixelShader_Release(old_ps);
    for (UINT i = 0; i < old_ps_nci && i < 8; i++) {
        if (old_ps_ci[i]) ID3D11ClassInstance_Release(old_ps_ci[i]);
    }

    ID3D11DeviceContext_GSSetShader(ctx, old_gs, old_gs_ci, old_gs_nci);
    if (old_gs) ID3D11GeometryShader_Release(old_gs);
    for (UINT i = 0; i < old_gs_nci && i < 8; i++) {
        if (old_gs_ci[i]) ID3D11ClassInstance_Release(old_gs_ci[i]);
    }

    ID3D11DeviceContext_PSSetShaderResources(ctx, 0, 1, &old_srv);
    if (old_srv) ID3D11ShaderResourceView_Release(old_srv);

    ID3D11DeviceContext_PSSetSamplers(ctx, 0, 1, &old_samp);
    if (old_samp) ID3D11SamplerState_Release(old_samp);

    ID3D11DeviceContext_PSSetConstantBuffers(ctx, 0, 1, &old_cb);
    if (old_cb) ID3D11Buffer_Release(old_cb);

    ID3D11DeviceContext_OMSetBlendState(ctx, old_blend, old_bf, old_smask);
    if (old_blend) ID3D11BlendState_Release(old_blend);

    ID3D11DeviceContext_OMSetDepthStencilState(ctx, old_dss, old_sref);
    if (old_dss) ID3D11DepthStencilState_Release(old_dss);

    ID3D11DeviceContext_RSSetState(ctx, old_rs);
    if (old_rs) ID3D11RasterizerState_Release(old_rs);

    ID3D11DeviceContext_IASetInputLayout(ctx, old_il);
    if (old_il) ID3D11InputLayout_Release(old_il);

    ID3D11DeviceContext_IASetPrimitiveTopology(ctx, old_topo);

    ID3D11Device_Release(dev);
    ID3D11Texture2D_Release(backbuf);

    InterlockedIncrement(&g_draw_count);
    AcquireSRWLockExclusive(&g_lock);
    snprintf(g_last_diag, sizeof(g_last_diag), "lens=%.0fpx zoom=%.2fx sq=%d nn=%d fmt=%u",
             (double)g_cur_size, (double)zoom_val, sq, nn, (unsigned)sample_fmt);
    ReleaseSRWLockExclusive(&g_lock);
}

static void on_draw_cb(uintptr_t renderer, int32_t entering) {
    if (InterlockedCompareExchange(&g_live, 0, 0) == 0 || renderer == 0) return;
    if (entering != 0) {
        if (InterlockedCompareExchange(&g_lens_active, 0, 0) != 0 ||
            InterlockedExchange(&g_lens_dirty_clear, 0) != 0) {
            *(volatile uint32_t*)(renderer + (uintptr_t)RENDERER_DAMAGE_OFF) = 0;
        }
        return;
    }
    InterlockedIncrement(&g_obs_hits);
    draw_lens_on_renderer(renderer);
    if (InterlockedCompareExchange(&g_lens_active, 0, 0) != 0 &&
        InterlockedCompareExchange(&g_keep_frames_ok, 0, 0) != 0 &&
        g_api.present_again) {
        g_api.present_again(g_api.context, 1);
    }
}

static bool resolve_image(void) {
    HMODULE mod = GetModuleHandleW(NULL);
    if (!mod) return false;
    g_base = (uintptr_t)mod;
    const IMAGE_DOS_HEADER* dos = (const IMAGE_DOS_HEADER*)g_base;
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return false;
    const IMAGE_NT_HEADERS64* nt = (const IMAGE_NT_HEADERS64*)(g_base + (uintptr_t)dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) return false;
    g_img_size = (size_t)nt->OptionalHeader.SizeOfImage;
    return g_img_size > 0x100000;
}

static bool check_sig16(uintptr_t rva, const uint8_t sig[16]) {
    if (rva + 16 > g_img_size) return false;
    return memcmp((const void*)(g_base + rva), sig, 16) == 0;
}

__declspec(dllexport) int32_t sunbird_native_init(const SunbirdApi* api) {
    if (!api || api->version < 1 || !api->hook || !api->observe_draw) return -1;
    g_api = *api;
    if (!resolve_image()) return -2;

    static const uint8_t sig_view[16] = {
        0x55,0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x56,0x57,0x53,0x48,0x81,0xEC,0x98
    };
    static const uint8_t sig_mouse_down[16] = {
        0x55,0x41,0x57,0x41,0x56,0x56,0x57,0x53,0x48,0x81,0xEC,0xB8,0x00,0x00,0x00,0x48
    };
    static const uint8_t sig_mouse_up[16] = {
        0x55,0x41,0x57,0x41,0x56,0x56,0x57,0x53,0x48,0x81,0xEC,0xB8,0x00,0x00,0x00,0x48
    };
    static const uint8_t sig_hovered[16] = {
        0x56,0x48,0x83,0xEC,0x30,0x48,0x8B,0x09,0x83,0xBA,0x00,0x1C,0x00,0x00,0x01,0x75
    };
    static const uint8_t sig_draw_ctx[16] = {
        0x00,0x48,0x8B,0x01,0x48,0x8B,0x80,0x08,0x01,0x00,0x00,0xBA,0x01,0x00,0x00,0x00
    };
    if (!check_sig16((uintptr_t)MEDIA_VIEW_RVA, sig_view) ||
        !check_sig16((uintptr_t)MEDIA_MOUSE_DOWN_RVA, sig_mouse_down) ||
        !check_sig16((uintptr_t)MEDIA_MOUSE_UP_RVA, sig_mouse_up) ||
        !check_sig16((uintptr_t)HITBOX_HOVERED_RVA, sig_hovered) ||
        !check_sig16((uintptr_t)DRAW_SIG_RVA, sig_draw_ctx)) {
        sb_log(0, "image-zoom: binary signature mismatch (Discord updated?)");
        return -3;
    }

    g_hitbox_hovered = (HitboxHoveredFn)(g_base + (uintptr_t)HITBOX_HOVERED_RVA);

    HMODULE u32 = GetModuleHandleW(L"user32.dll");
    if (u32) g_get_dpi_for_window = (GetDpiForWindowFn)(void*)GetProcAddress(u32, "GetDpiForWindow");

    init_storage_path();
    AcquireSRWLockExclusive(&g_lock);
    load_values_locked();
    ReleaseSRWLockExclusive(&g_lock);

    void* orig = NULL;
    if (g_api.hook(g_api.context, (void*)(g_base + (uintptr_t)MEDIA_VIEW_RVA),
                   (void*)media_view_detour, &orig) != 0 || !orig) {
        sb_log(0, "image-zoom: failed to hook MediaViewer view");
        return -4;
    }
    g_orig_media_view = (MediaViewFn)orig;

    orig = NULL;
    if (g_api.hook(g_api.context, (void*)(g_base + (uintptr_t)MEDIA_MOUSE_DOWN_RVA),
                   (void*)media_mouse_down_detour, &orig) != 0 || !orig) {
        sb_log(0, "image-zoom: failed to hook MediaViewer mouse_down");
        return -4;
    }
    g_orig_media_mouse_down = (MediaMouseDownFn)orig;

    orig = NULL;
    if (g_api.hook(g_api.context, (void*)(g_base + (uintptr_t)MEDIA_MOUSE_UP_RVA),
                   (void*)media_mouse_up_detour, &orig) != 0 || !orig) {
        sb_log(0, "image-zoom: failed to hook MediaViewer mouse_up");
        return -4;
    }
    g_orig_media_mouse_up = (MediaMouseDownFn)orig;

    if (g_api.observe_draw(g_api.context, on_draw_cb) != 0) {
        sb_log(0, "image-zoom: failed to register observe_draw");
        return -5;
    }
    InterlockedExchange(&g_obs_installed, 1);

    InterlockedExchange(&g_live, 1);
    sb_log(2, "image-zoom v1.4.3: ready (MediaViewer view+down+up + observe_draw D3D11 lens)");
    return 0;
}

__declspec(dllexport) void sunbird_native_unload(void) {
    InterlockedExchange(&g_live, 0);
    InterlockedExchange(&g_press_pending, 0);
    InterlockedExchange(&g_suppress_mouseup, 0);
    if (g_target_hwnd && IsWindow(g_target_hwnd)) {
        KillTimer(g_target_hwnd, IZ_HOLD_TIMER_ID);
    }
    if (InterlockedExchange(&g_lens_active, 0) == 1 && g_api.keep_frames) {
        g_api.keep_frames(g_api.context, 0);
    }
    if (g_subclassed_hwnd && IsWindow(g_subclassed_hwnd) && g_orig_wndproc) {
        LONG_PTR cur = GetWindowLongPtrW(g_subclassed_hwnd, GWLP_WNDPROC);
        if (cur == (LONG_PTR)discord_wndproc) {
            SetWindowLongPtrW(g_subclassed_hwnd, GWLP_WNDPROC, (LONG_PTR)g_orig_wndproc);
        }
    }
    g_subclassed_hwnd = NULL;
    g_orig_wndproc = NULL;
}

__declspec(dllexport) void iz_set_config(const uint8_t* arg, size_t len, SunbirdReply reply, void* slot) {
    char buf[192];
    size_t n = len < sizeof(buf) - 1 ? len : sizeof(buf) - 1;
    if (arg && n > 0) memcpy(buf, arg, n);
    buf[n] = '\0';

    int en = 1, sq = 0, nn = 0, inv = 1, save = 1, apply_vals = 0, hold_ms = 180;
    float sz = 560.0f, zm = 2.0f, spd = 0.9f;
    int parsed = sscanf(buf, "%d,%f,%f,%f,%d,%d,%d,%d,%d,%d",
                        &en, &sz, &zm, &spd, &sq, &nn, &inv, &save, &apply_vals, &hold_ms);
    if (parsed >= 9) {
        if (!isfinite(sz) || sz < 50.0f) sz = 50.0f;
        if (sz > 1500.0f) sz = 1500.0f;
        if (!isfinite(zm) || zm < 1.0f) zm = 1.0f;
        if (zm > 50.0f) zm = 50.0f;
        if (!isfinite(spd) || spd < 0.1f) spd = 0.1f;
        if (spd > 5.0f) spd = 5.0f;
        if (parsed >= 10) {
            if (hold_ms < 0) hold_ms = 0;
            if (hold_ms > 1000) hold_ms = 1000;
        }

        AcquireSRWLockExclusive(&g_lock);
        g_cfg_enabled = en ? 1 : 0;
        g_cfg_square = sq ? 1 : 0;
        g_cfg_nearest = nn ? 1 : 0;
        g_cfg_invert_scroll = inv ? 1 : 0;
        g_cfg_save_values = save ? 1 : 0;
        g_cfg_zoom_speed = spd;
        if (parsed >= 10) g_cfg_hold_ms = hold_ms;
        if (apply_vals || !g_cfg_save_values || !g_saved_loaded) {
            g_cur_size = sz;
            g_cur_zoom = zm;
            if (apply_vals && g_cfg_save_values) save_values_locked();
        }
        ReleaseSRWLockExclusive(&g_lock);
    }
    if (reply) reply(slot, (const uint8_t*)"ok", 2);
}

__declspec(dllexport) void iz_reset_saved(const uint8_t* arg, size_t len, SunbirdReply reply, void* slot) {
    (void)arg; (void)len;
    AcquireSRWLockExclusive(&g_lock);
    g_cur_size = 560.0f;
    g_cur_zoom = 2.0f;
    g_saved_loaded = 0;
    save_values_locked();
    snprintf(g_last_diag, sizeof(g_last_diag), "reset 560px 2.00x");
    ReleaseSRWLockExclusive(&g_lock);
    if (reply) reply(slot, (const uint8_t*)"ok", 2);
}

__declspec(dllexport) void iz_status(const uint8_t* arg, size_t len, SunbirdReply reply, void* slot) {
    (void)arg; (void)len;
    AcquireSRWLockShared(&g_lock);
    int en = g_cfg_enabled;
    int hold_ms = g_cfg_hold_ms;
    float sz = g_cur_size;
    float zm = g_cur_zoom;
    char diag[160];
    snprintf(diag, sizeof(diag), "%s", g_last_diag);
    ReleaseSRWLockShared(&g_lock);

    LONG kf = InterlockedCompareExchange(&g_keep_frames_ok, 0, 0);
    LONG obs = InterlockedCompareExchange(&g_obs_hits, 0, 0);
    LONG act = InterlockedCompareExchange(&g_activate_count, 0, 0);
    LONG drw = InterlockedCompareExchange(&g_draw_count, 0, 0);
    char out[256];
    snprintf(out, sizeof(out),
             "v1.4.3 on=%d hooks=%d%d%d%d z=%ld hold=%dms kf=%ld obs=%ld act=%ld drw=%ld size=%.0f zm=%.2fx | %s",
             en, g_orig_media_view != NULL, g_orig_media_mouse_down != NULL,
             g_orig_media_mouse_up != NULL, InterlockedCompareExchange(&g_obs_installed, 0, 0) != 0,
             InterlockedCompareExchange(&g_viewer_zoomed, 0, 0), hold_ms,
             kf, obs, act, drw, (double)sz, (double)zm, diag);
    if (reply) reply(slot, (const uint8_t*)out, strlen(out));
}
