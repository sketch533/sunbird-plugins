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

typedef HRESULT (WINAPI *DfgD3DCompileFn)(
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
    "cbuffer DragCB : register(b0) {\n"
    "    float4 srcRect;\n"
    "    float4 dstRect;\n"
    "    float4 barRect;\n"
    "    float4 prevRect;\n"
    "    float4 capSrcRect;\n"
    "    float2 screenSize;\n"
    "    float hasPreview;\n"
    "    float borderPx;\n"
    "};\n"
    "float sd_round_rect(float2 p, float4 r, float rad) {\n"
    "    float2 halfSz = r.zw * 0.5;\n"
    "    float2 center = r.xy + halfSz;\n"
    "    float cr = min(rad, min(halfSz.x, halfSz.y));\n"
    "    float2 q = abs(p - center) - (halfSz - cr);\n"
    "    return length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - cr;\n"
    "}\n"
    "struct PSIn { float4 pos : SV_Position; };\n"
    "float4 over(float4 dst, float4 src) {\n"
    "    float a = src.a + dst.a * (1.0 - src.a);\n"
    "    if (a <= 0.0001) return float4(0.0, 0.0, 0.0, 0.0);\n"
    "    return float4((src.rgb * src.a + dst.rgb * dst.a * (1.0 - src.a)) / a, a);\n"
    "}\n"
    "float4 main(PSIn input) : SV_Target {\n"
    "    float2 p = input.pos.xy;\n"
    "    float3 accent = float3(0.482, 0.510, 0.812);\n"
    "    float bw = max(2.0, borderPx);\n"
    "    float rad = max(4.0, borderPx * 3.0);\n"
    "    float4 outCol = float4(0.0, 0.0, 0.0, 0.0);\n"
    "    if (srcRect.z > 0.0 && srcRect.w > 0.0) {\n"
    "        float d = sd_round_rect(p, srcRect, rad);\n"
    "        float a = saturate(0.5 - d) * 0.52;\n"
    "        if (a > 0.001) outCol = over(outCol, float4(0.03, 0.03, 0.05, a));\n"
    "    }\n"
    "    if (dstRect.z > 0.0 && dstRect.w > 0.0) {\n"
    "        float d = sd_round_rect(p, dstRect, rad);\n"
    "        float fillA = saturate(0.5 - d) * 0.14;\n"
    "        float ringA = saturate(0.5 - abs(d + bw * 0.5) + bw * 0.5) * 0.88;\n"
    "        if (fillA > 0.001) outCol = over(outCol, float4(accent, fillA));\n"
    "        if (ringA > 0.001) outCol = over(outCol, float4(accent, ringA));\n"
    "    }\n"
    "    if (barRect.z > 0.0 && barRect.w > 0.0) {\n"
    "        float d = sd_round_rect(p, barRect, barRect.z * 0.5);\n"
    "        float a = saturate(0.5 - d) * 0.96;\n"
    "        if (a > 0.001) outCol = over(outCol, float4(accent, a));\n"
    "    }\n"
    "    if (hasPreview > 0.5 && prevRect.z > 0.0 && prevRect.w > 0.0 && capSrcRect.z > 1.0 && capSrcRect.w > 1.0) {\n"
    "        float4 shRect = float4(prevRect.x, prevRect.y + max(4.0, borderPx * 3.0), prevRect.z, prevRect.w);\n"
    "        float sdSh = sd_round_rect(p, shRect, rad);\n"
    "        float spread = max(8.0, borderPx * 5.0);\n"
    "        float shA = (1.0 - smoothstep(-2.0, spread, sdSh)) * 0.35;\n"
    "        if (shA > 0.001) outCol = over(outCol, float4(0.0, 0.0, 0.0, shA));\n"
    "        float d = sd_round_rect(p, prevRect, rad);\n"
    "        float insideA = saturate(0.5 - d);\n"
    "        if (insideA > 0.001) {\n"
    "            float2 t = clamp((p - prevRect.xy) / prevRect.zw, 0.0, 1.0);\n"
    "            float2 capPx = capSrcRect.xy + t * capSrcRect.zw;\n"
    "            float2 uv = capPx / screenSize;\n"
    "            if (all(uv >= 0.0) && all(uv <= 1.0)) {\n"
    "                float3 texCol = g_tex.Sample(g_samp, uv).rgb;\n"
    "                outCol = over(outCol, float4(texCol, insideA * 0.90));\n"
    "            }\n"
    "        }\n"
    "        float ringA = saturate(0.5 - abs(d + bw * 0.5) + bw * 0.5) * 0.95;\n"
    "        if (ringA > 0.001) outCol = over(outCol, float4(accent, ringA));\n"
    "    }\n"
    "    if (outCol.a <= 0.001) discard;\n"
    "    return outCol;\n"
    "}\n";

#include "../common/sb_scan.h"
#include "dfg_scan.h"

#define FAV_SET_CAP  4096u
#define FAV_SET_MASK (FAV_SET_CAP - 1u)
#define MAX_TILES    256
#define URL_CAP      512

typedef void* (*RenderGifTileFn)(void* sret, const uint8_t* picker, uint64_t index,
                                 const uint8_t* item, uint64_t a5, uint64_t a6,
                                 uint64_t a7, uint64_t a8, uint64_t a9,
                                 uint64_t a10, void* window, void* cx);
typedef void* (*DivPaintFn)(void* sret, uint8_t* drawable, void* window, void* cx);
typedef UINT (WINAPI *GetDpiForWindowFn)(HWND);

typedef struct {
    uint64_t hash;
    uint8_t used;
    char url[URL_CAP];
} FavSlot;

typedef struct {
    void* drawable;
    char url[URL_CAP];
    uint32_t index;
    float exp_w;
    float exp_h;
    uint32_t gen;
} PendingTile;

typedef struct {
    char url[URL_CAP];
    uint32_t index;
    float x;
    float y;
    float w;
    float h;
    ULONGLONG last_seen_ms;
} TileRect;

typedef struct {
    float srcRect[4];
    float dstRect[4];
    float barRect[4];
    float prevRect[4];
    float capSrcRect[4];
    float screenW;
    float screenH;
    float hasPreview;
    float borderPx;
} DragCB;

static SunbirdApi g_api;
static SRWLOCK g_lock = SRWLOCK_INIT;
static volatile LONG g_live = 0;
static volatile LONG g_has_pending = 0;
static volatile LONG g_obs_installed = 0;
static volatile LONG g_keep_frames_ok = 0;
static volatile LONG g_dirty_clear = 0;

static DfgScan g_scan;
static char g_cache_tag[24] = "none";

static RenderGifTileFn g_orig_render_gif_tile = NULL;
static DivPaintFn g_orig_div_paint = NULL;
static GetDpiForWindowFn g_get_dpi_for_window = NULL;

static int g_cfg_enabled = 1;
static int g_cfg_threshold_px = 6;

static FavSlot g_fav_set[FAV_SET_CAP];
static uint32_t g_fav_count = 0;

static PendingTile g_pending[MAX_TILES];
static uint32_t g_pending_count = 0;
static uint32_t g_render_gen = 1;
static uint32_t g_last_render_index = 0xFFFFFFFFu;
static ULONGLONG g_pending_tick = 0;

static TileRect g_tiles[MAX_TILES];
static uint32_t g_tiles_count = 0;
static uint32_t g_tiles_gen = 0;
static ULONGLONG g_last_tile_tick = 0;

static HWND g_subclassed_hwnd = NULL;
static WNDPROC g_orig_wndproc = NULL;

static bool g_arming = false;
static bool g_dragging = false;
static bool g_suppress_next_up = false;
static bool g_need_capture_tex = false;
static bool g_preview_captured = false;
static bool g_dst_valid = false;
static int g_dst_after = 0;
static LONG g_down_x = 0;
static LONG g_down_y = 0;
static LONG g_cur_x = 0;
static LONG g_cur_y = 0;
static WPARAM g_down_wp = 0;
static LPARAM g_down_lp = 0;
static bool g_replaying_click = false;
static double g_last_redraw_qpc = 0.0;
static LARGE_INTEGER g_qpc_freq = {0};
static float g_grab_rx = 0.5f;
static float g_grab_ry = 0.5f;
static TileRect g_src_tile;
static TileRect g_dst_tile;
static float g_cap_src_phys[4] = {0};

static char g_pending_move[1200] = "";
static volatile LONG64 g_stat_moves = 0;
static volatile LONG64 g_stat_render_calls = 0;
static volatile LONG64 g_stat_render_pending = 0;
static volatile LONG64 g_stat_paint_calls = 0;
static volatile LONG64 g_stat_paint_hits = 0;
static volatile LONG64 g_stat_armed = 0;
static volatile LONG64 g_stat_mdown = 0;
static float g_last_md_lx = 0.0f;
static float g_last_md_ly = 0.0f;
static float g_last_dpi = 1.0f;

static ID3D11Device* g_d3d_dev = NULL;
static ID3D11VertexShader* g_vs = NULL;
static ID3D11PixelShader* g_ps = NULL;
static ID3D11SamplerState* g_samp_linear = NULL;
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

static uint64_t fnv1a_64(const char* s, size_t n) {
    uint64_t h = 14695981039346656037ULL;
    for (size_t i = 0; i < n; i++) {
        h ^= (uint8_t)s[i];
        h *= 1099511628211ULL;
    }
    return h ? h : 1ULL;
}

static void insert_fav_locked(const char* url, size_t n) {
    if (!url || n == 0 || n >= URL_CAP) return;
    uint64_t h = fnv1a_64(url, n);
    uint32_t pos = (uint32_t)(h & FAV_SET_MASK);
    for (uint32_t step = 0; step < FAV_SET_CAP; step++) {
        FavSlot* sl = &g_fav_set[pos];
        if (!sl->used) {
            sl->used = 1;
            sl->hash = h;
            memcpy(sl->url, url, n);
            sl->url[n] = '\0';
            g_fav_count++;
            return;
        }
        if (sl->hash == h && strncmp(sl->url, url, n) == 0 && sl->url[n] == '\0') {
            return;
        }
        pos = (pos + 1u) & FAV_SET_MASK;
    }
}

static bool is_fav_url_locked(const char* url, size_t n) {
    if (g_fav_count == 0) return true;
    if (!url || n == 0 || n >= URL_CAP) return false;
    uint64_t h = fnv1a_64(url, n);
    uint32_t pos = (uint32_t)(h & FAV_SET_MASK);
    for (uint32_t step = 0; step < FAV_SET_CAP; step++) {
        const FavSlot* sl = &g_fav_set[pos];
        if (!sl->used) return false;
        if (sl->hash == h && strncmp(sl->url, url, n) == 0 && sl->url[n] == '\0') {
            return true;
        }
        pos = (pos + 1u) & FAV_SET_MASK;
    }
    return false;
}

static float get_dpi_scale(HWND hwnd) {
    float dpi = g_get_dpi_for_window ? ((float)g_get_dpi_for_window(hwnd) / 96.0f) : 1.0f;
    if (!isfinite(dpi) || dpi < 0.5f || dpi > 4.0f) dpi = 1.0f;
    return dpi;
}

static int is_primary_mouse_down(void) {
    int vk = GetSystemMetrics(SM_SWAPBUTTON) ? VK_RBUTTON : VK_LBUTTON;
    return (GetAsyncKeyState(vk) & 0x8000) != 0;
}

static double qpc_now_ms(void) {
    if (g_qpc_freq.QuadPart == 0) {
        QueryPerformanceFrequency(&g_qpc_freq);
    }
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    return (g_qpc_freq.QuadPart > 0) ? ((double)now.QuadPart * 1000.0 / (double)g_qpc_freq.QuadPart) : (double)GetTickCount64();
}

static float clampf_val(float v, float lo, float hi) {
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static int adjust_adjacent_after_locked(const TileRect* src, const TileRect* dst, int aft) {
    if (!src || !dst) return aft;
    if (src->index + 1u == dst->index && aft == 0) return 1;
    if (dst->index + 1u == src->index && aft == 1) return 0;
    return aft;
}

static bool hit_test_tile_locked(float lx, float ly, bool allow_nearest, TileRect* out_tile, int* out_after) {
    ULONGLONG now = GetTickCount64();
    if (g_tiles_count == 0 || (now - g_last_tile_tick) > 30000ULL) {
        return false;
    }
    for (uint32_t i = 0; i < g_tiles_count; i++) {
        const TileRect* t = &g_tiles[i];
        if ((now - t->last_seen_ms) > 30000ULL) continue;
        if (lx >= t->x && lx <= t->x + t->w && ly >= t->y && ly <= t->y + t->h) {
            *out_tile = *t;
            *out_after = (lx > t->x + t->w * 0.5f) ? 1 : 0;
            return true;
        }
    }
    if (!allow_nearest) return false;

    float best_d2 = 96.0f * 96.0f;
    int best_idx = -1;
    for (uint32_t i = 0; i < g_tiles_count; i++) {
        const TileRect* t = &g_tiles[i];
        if ((now - t->last_seen_ms) > 30000ULL) continue;
        float dx = 0.0f, dy = 0.0f;
        if (lx < t->x) dx = t->x - lx;
        else if (lx > t->x + t->w) dx = lx - (t->x + t->w);
        if (ly < t->y) dy = t->y - ly;
        else if (ly > t->y + t->h) dy = ly - (t->y + t->h);
        float d2 = dx * dx + dy * dy;
        if (d2 <= best_d2) {
            best_d2 = d2;
            best_idx = (int)i;
        }
    }
    if (best_idx >= 0) {
        *out_tile = g_tiles[best_idx];
        *out_after = (lx > out_tile->x + out_tile->w * 0.5f) ? 1 : 0;
        return true;
    }
    return false;
}

static void cancel_drag_locked(void) {
    if (g_dragging) {
        g_dragging = false;
        g_suppress_next_up = true;
        InterlockedExchange(&g_dirty_clear, 1);
    }
    g_arming = false;
    g_dst_valid = false;
    g_need_capture_tex = false;
    g_preview_captured = false;
}

static void stop_keep_frames(void) {
    if (InterlockedExchange(&g_keep_frames_ok, 0) != 0 && g_api.keep_frames) {
        g_api.keep_frames(g_api.context, 0);
    }
}

static LRESULT CALLBACK dfg_wndproc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    WNDPROC orig = g_orig_wndproc ? g_orig_wndproc : DefWindowProcW;
    if (InterlockedCompareExchange(&g_live, 0, 0) != 0) {
        if (g_replaying_click) {
            return CallWindowProcW(orig, hwnd, msg, wp, lp);
        }
        switch (msg) {
            case WM_LBUTTONDOWN: {
                int mx = (int)(short)LOWORD(lp);
                int my = (int)(short)HIWORD(lp);
                float dpi = get_dpi_scale(hwnd);
                float lx = (float)mx / dpi;
                float ly = (float)my / dpi;
                bool swallow = false;
                AcquireSRWLockExclusive(&g_lock);
                InterlockedIncrement64(&g_stat_mdown);
                g_last_md_lx = lx;
                g_last_md_ly = ly;
                g_last_dpi = dpi;
                g_suppress_next_up = false;
                g_arming = false;
                g_dragging = false;
                if (g_cfg_enabled) {
                    TileRect hit;
                    int aft = 0;
                    if (hit_test_tile_locked(lx, ly, false, &hit, &aft)) {
                        bool in_star = (lx >= hit.x + hit.w - 34.0f && ly <= hit.y + 34.0f);
                        if (!in_star) {
                            g_arming = true;
                            g_down_x = mx;
                            g_down_y = my;
                            g_cur_x = mx;
                            g_cur_y = my;
                            g_down_wp = wp;
                            g_down_lp = lp;
                            g_src_tile = hit;
                            g_grab_rx = (hit.w > 1.0f) ? clampf_val((lx - hit.x) / hit.w, 0.15f, 0.85f) : 0.5f;
                            g_grab_ry = (hit.h > 1.0f) ? clampf_val((ly - hit.y) / hit.h, 0.15f, 0.85f) : 0.5f;
                            g_dst_valid = false;
                            swallow = true;
                            InterlockedIncrement64(&g_stat_armed);
                        }
                    } else {
                        g_tiles_count = 0;
                    }
                }
                ReleaseSRWLockExclusive(&g_lock);
                if (swallow) return 0;
                break;
            }
            case WM_MOUSEMOVE: {
                int mx = (int)(short)LOWORD(lp);
                int my = (int)(short)HIWORD(lp);
                float dpi = get_dpi_scale(hwnd);
                float lx = (float)mx / dpi;
                float ly = (float)my / dpi;
                bool start_drag = false;
                bool do_redraw = false;
                bool do_release_cap = false;

                AcquireSRWLockExclusive(&g_lock);
                g_cur_x = mx;
                g_cur_y = my;
                if (g_arming) {
                    if ((wp & MK_LBUTTON) == 0 && !is_primary_mouse_down()) {
                        g_arming = false;
                    } else {
                        float dist = hypotf((float)(mx - g_down_x), (float)(my - g_down_y));
                        if (dist >= (float)g_cfg_threshold_px) {
                            g_arming = false;
                            g_dragging = true;
                            g_need_capture_tex = true;
                            g_preview_captured = false;
                            g_dst_valid = false;
                            TileRect dst;
                            int aft = 0;
                            if (hit_test_tile_locked(lx, ly, true, &dst, &aft)) {
                                g_dst_tile = dst;
                                g_dst_after = adjust_adjacent_after_locked(&g_src_tile, &dst, aft);
                                g_dst_valid = true;
                            }
                            start_drag = true;
                            do_redraw = true;
                        }
                    }
                } else if (g_dragging) {
                    if ((wp & MK_LBUTTON) == 0 && !is_primary_mouse_down()) {
                        cancel_drag_locked();
                        do_release_cap = true;
                        do_redraw = true;
                    } else {
                        TileRect dst;
                        int aft = 0;
                        if (hit_test_tile_locked(lx, ly, true, &dst, &aft)) {
                            g_dst_tile = dst;
                            g_dst_after = adjust_adjacent_after_locked(&g_src_tile, &dst, aft);
                            g_dst_valid = true;
                        } else {
                            g_dst_valid = false;
                        }
                        if (InterlockedCompareExchange(&g_keep_frames_ok, 0, 0) == 0) {
                            double now_ms = qpc_now_ms();
                            if (now_ms - g_last_redraw_qpc >= 8.0) {
                                g_last_redraw_qpc = now_ms;
                                do_redraw = true;
                            }
                        }
                    }
                }
                ReleaseSRWLockExclusive(&g_lock);

                if (start_drag) {
                    SetCapture(hwnd);
                    if (g_api.keep_frames && g_api.present_again) {
                        int32_t krc = g_api.keep_frames(g_api.context, 1);
                        InterlockedExchange(&g_keep_frames_ok, (krc == 0) ? 1 : 0);
                    }
                }
                if (do_release_cap) {
                    ReleaseCapture();
                    stop_keep_frames();
                }
                if (do_redraw && g_api.redraw) {
                    g_api.redraw(g_api.context);
                }
                if (g_dragging) {
                    return 0;
                }
                break;
            }
            case WM_LBUTTONUP: {
                bool intercept = false;
                bool rel_cap = false;
                bool replay_click = false;
                WPARAM dwp = 0;
                LPARAM dlp = 0;

                AcquireSRWLockExclusive(&g_lock);
                replay_click = (g_arming && !g_dragging);
                dwp = g_down_wp;
                dlp = g_down_lp;
                if (g_dragging || g_suppress_next_up) {
                    intercept = true;
                    if (g_dragging) {
                        rel_cap = true;
                        if (g_dst_valid && strcmp(g_src_tile.url, g_dst_tile.url) != 0) {
                            snprintf(g_pending_move, sizeof(g_pending_move), "%s\t%s\t%d",
                                     g_src_tile.url, g_dst_tile.url, g_dst_after);
                            InterlockedIncrement64(&g_stat_moves);
                        }
                    }
                    InterlockedExchange(&g_dirty_clear, 1);
                }
                g_arming = false;
                g_dragging = false;
                g_suppress_next_up = false;
                g_dst_valid = false;
                g_need_capture_tex = false;
                g_preview_captured = false;
                ReleaseSRWLockExclusive(&g_lock);

                if (replay_click) {
                    g_replaying_click = true;
                    CallWindowProcW(orig, hwnd, WM_LBUTTONDOWN, dwp, dlp);
                    LRESULT lr = CallWindowProcW(orig, hwnd, WM_LBUTTONUP, wp, lp);
                    g_replaying_click = false;
                    return lr;
                }
                if (rel_cap) {
                    ReleaseCapture();
                    stop_keep_frames();
                }
                if (intercept) {
                    if (g_api.redraw) g_api.redraw(g_api.context);
                    return 0;
                }
                break;
            }
            case WM_KEYDOWN:
                if (wp != VK_ESCAPE) break;
                AcquireSRWLockExclusive(&g_lock);
                g_tiles_count = 0;
                ReleaseSRWLockExclusive(&g_lock);
                /* fallthrough */
            case WM_RBUTTONDOWN:
            case WM_CANCELMODE:
            case WM_CAPTURECHANGED: {
                bool was_drag = false;
                AcquireSRWLockExclusive(&g_lock);
                was_drag = g_dragging || g_arming;
                cancel_drag_locked();
                ReleaseSRWLockExclusive(&g_lock);
                if (was_drag) {
                    if (msg != WM_CAPTURECHANGED) ReleaseCapture();
                    stop_keep_frames();
                    if (g_api.redraw) g_api.redraw(g_api.context);
                    if (msg == WM_KEYDOWN || msg == WM_RBUTTONDOWN) return 0;
                }
                break;
            }
            default:
                break;
        }
    }
    return CallWindowProcW(orig, hwnd, msg, wp, lp);
}

static void ensure_window_subclass(HWND hwnd) {
    if (!hwnd || !IsWindow(hwnd)) return;
    if (GetWindowThreadProcessId(hwnd, NULL) != GetCurrentThreadId()) return;
    if (g_subclassed_hwnd == hwnd && g_orig_wndproc != NULL) return;
    if (g_subclassed_hwnd && IsWindow(g_subclassed_hwnd) && g_orig_wndproc) {
        LONG_PTR cur = GetWindowLongPtrW(g_subclassed_hwnd, GWLP_WNDPROC);
        if (cur == (LONG_PTR)dfg_wndproc) {
            SetWindowLongPtrW(g_subclassed_hwnd, GWLP_WNDPROC, (LONG_PTR)g_orig_wndproc);
        }
        g_subclassed_hwnd = NULL;
        g_orig_wndproc = NULL;
    }
    WNDPROC prev = (WNDPROC)(void*)SetWindowLongPtrW(hwnd, GWLP_WNDPROC, (LONG_PTR)dfg_wndproc);
    if (prev && prev != dfg_wndproc) {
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
    EnumDiscordCtx ctx = { self_pid, NULL, 0 };
    EnumWindows(enum_discord_win_cb, (LPARAM)&ctx);
    return ctx.best_hwnd;
}

static void* render_gif_tile_detour(void* sret, const uint8_t* picker, uint64_t index,
                                    const uint8_t* item, uint64_t a5, uint64_t a6,
                                    uint64_t a7, uint64_t a8, uint64_t a9,
                                    uint64_t a10, void* window, void* cx) {
    char url_buf[URL_CAP];
    url_buf[0] = '\0';
    bool track = false;
    float exp_w = 0.0f, exp_h = 0.0f;

    if (InterlockedCompareExchange(&g_live, 0, 0) != 0 && picker != NULL && item != NULL) {
        InterlockedIncrement64(&g_stat_render_calls);

        AcquireSRWLockShared(&g_lock);
        int en = g_cfg_enabled;
        ReleaseSRWLockShared(&g_lock);

        if (en) {
            const char* uptr = *(const char* const*)(item + 0x08);
            uint64_t ulen = *(const uint64_t*)(item + 0x10);
            const char* sptr = *(const char* const*)(item + 0x38);
            uint64_t slen = *(const uint64_t*)(item + 0x40);

            const char* matched_ptr = NULL;
            size_t matched_len = 0;

            AcquireSRWLockShared(&g_lock);
            if (uptr && ulen > 0 && ulen < URL_CAP && is_fav_url_locked(uptr, (size_t)ulen)) {
                matched_ptr = uptr;
                matched_len = (size_t)ulen;
            } else if (sptr && slen > 0 && slen < URL_CAP && is_fav_url_locked(sptr, (size_t)slen)) {
                matched_ptr = sptr;
                matched_len = (size_t)slen;
            }
            ReleaseSRWLockShared(&g_lock);

            if (matched_ptr && matched_len > 0 && matched_len < sizeof(url_buf)) {
                memcpy(url_buf, matched_ptr, matched_len);
                url_buf[matched_len] = '\0';
                uint32_t wbits = (uint32_t)(a8 & 0xFFFFFFFFULL);
                uint32_t hbits = (uint32_t)(a9 & 0xFFFFFFFFULL);
                memcpy(&exp_w, &wbits, sizeof(float));
                memcpy(&exp_h, &hbits, sizeof(float));
                track = true;
            }
        }
    }

    void* ret = g_orig_render_gif_tile(sret, picker, index, item, a5, a6, a7, a8, a9, a10, window, cx);

    if (track && sret != NULL) {
        void* drawable = *(void* const*)((const uint8_t*)sret + 0x08);
        if ((uintptr_t)drawable >= 0x10000ULL) {
            ULONGLONG now = GetTickCount64();
            AcquireSRWLockExclusive(&g_lock);
            if ((now - g_pending_tick) > 500ULL || g_pending_count >= MAX_TILES) {
                g_pending_count = 0;
                g_render_gen++;
            }
            g_last_render_index = (uint32_t)index;
            g_pending_tick = now;

            int existing = -1;
            for (uint32_t i = 0; i < g_pending_count; i++) {
                if (g_pending[i].drawable == drawable) {
                    existing = (int)i;
                    break;
                }
            }
            PendingTile* pt = NULL;
            if (existing >= 0) {
                pt = &g_pending[existing];
            } else if (g_pending_count < MAX_TILES) {
                pt = &g_pending[g_pending_count++];
            }
            if (pt) {
                pt->drawable = drawable;
                memcpy(pt->url, url_buf, sizeof(pt->url));
                pt->index = (uint32_t)index;
                pt->exp_w = exp_w;
                pt->exp_h = exp_h;
                pt->gen = g_render_gen;
                InterlockedExchange(&g_has_pending, 1);
                InterlockedIncrement64(&g_stat_render_pending);
            }
            ReleaseSRWLockExclusive(&g_lock);
        }
    }
    return ret;
}

static void* div_paint_detour(void* sret, uint8_t* drawable, void* window, void* cx) {
    if (InterlockedCompareExchange(&g_live, 0, 0) != 0 &&
        InterlockedCompareExchange(&g_has_pending, 0, 0) != 0 &&
        drawable != NULL && drawable[0] == 3) {
        bool recorded = false;
        ULONGLONG now = GetTickCount64();
        InterlockedIncrement64(&g_stat_paint_calls);

        AcquireSRWLockExclusive(&g_lock);
        if ((now - g_pending_tick) > 4000ULL) {
            g_pending_count = 0;
            InterlockedExchange(&g_has_pending, 0);
        } else {
            int match = -1;
            for (uint32_t i = 0; i < g_pending_count; i++) {
                if (g_pending[i].drawable == (void*)drawable) {
                    match = (int)i;
                    break;
                }
            }
            if (match >= 0) {
                float b[4];
                memcpy(b, drawable + 0x28, sizeof(b));
                if (isfinite(b[0]) && isfinite(b[1]) &&
                    isfinite(b[2]) && isfinite(b[3]) &&
                    b[2] > 12.0f && b[3] > 12.0f &&
                    b[2] < 1200.0f && b[3] < 1200.0f) {
                    const PendingTile* pt = &g_pending[match];
                    uint32_t write_idx = 0;
                    for (uint32_t k = 0; k < g_tiles_count; k++) {
                        if ((now - g_tiles[k].last_seen_ms) <= 15000ULL) {
                            if (write_idx != k) g_tiles[write_idx] = g_tiles[k];
                            write_idx++;
                        }
                    }
                    g_tiles_count = write_idx;

                    int existing = -1;
                    for (uint32_t k = 0; k < g_tiles_count; k++) {
                        if (strcmp(g_tiles[k].url, pt->url) == 0 ||
                            (fabsf(g_tiles[k].x - b[0]) < 4.0f &&
                             fabsf(g_tiles[k].y - b[1]) < 4.0f &&
                             fabsf(g_tiles[k].w - b[2]) < 4.0f &&
                             fabsf(g_tiles[k].h - b[3]) < 4.0f)) {
                            existing = (int)k;
                            break;
                        }
                    }
                    if (existing >= 0) {
                        memcpy(g_tiles[existing].url, pt->url, sizeof(g_tiles[existing].url));
                        g_tiles[existing].index = pt->index;
                        g_tiles[existing].x = b[0];
                        g_tiles[existing].y = b[1];
                        g_tiles[existing].w = b[2];
                        g_tiles[existing].h = b[3];
                        g_tiles[existing].last_seen_ms = now;
                    } else if (g_tiles_count < MAX_TILES) {
                        TileRect* tr = &g_tiles[g_tiles_count++];
                        memcpy(tr->url, pt->url, sizeof(tr->url));
                        tr->index = pt->index;
                        tr->x = b[0];
                        tr->y = b[1];
                        tr->w = b[2];
                        tr->h = b[3];
                        tr->last_seen_ms = now;
                    }
                    g_tiles_gen = pt->gen;
                    g_last_tile_tick = now;
                    recorded = true;
                    InterlockedIncrement64(&g_stat_paint_hits);
                }
            }
        }
        ReleaseSRWLockExclusive(&g_lock);

        if (recorded) {
            HWND hwnd = find_discord_hwnd();
            if (hwnd) ensure_window_subclass(hwnd);
        }
    }
    return g_orig_div_paint(sret, drawable, window, cx);
}

static HRESULT compile_hlsl(DfgD3DCompileFn compile_fn, const char* src, const char* target,
                            ID3DBlob** out_blob, ID3DBlob** out_err) {
    if (!compile_fn || !src || !target || !out_blob) return E_INVALIDARG;
    return compile_fn(src, strlen(src), "drag_favorite_gifs.hlsl", NULL, NULL, "main", target,
                      (1u << 11), 0, out_blob, out_err);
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
    DfgD3DCompileFn compile_fn = d3dc ? (DfgD3DCompileFn)(void*)GetProcAddress(d3dc, "D3DCompile") : NULL;
    if (!compile_fn) {
        g_d3d_failed = 1;
        sb_log(0, "drag-favorite-gifs: D3DCompile unavailable");
        return 0;
    }

    ID3DBlob* vs_blob = NULL;
    ID3DBlob* ps_blob = NULL;
    ID3DBlob* err_blob = NULL;
    if (FAILED(compile_hlsl(compile_fn, k_vs_src, "vs_4_0", &vs_blob, &err_blob)) || !vs_blob) {
        g_d3d_failed = 1;
        sb_log(0, "drag-favorite-gifs: VS compile failed");
        if (err_blob) err_blob->lpVtbl->Release(err_blob);
        return 0;
    }
    if (err_blob) { err_blob->lpVtbl->Release(err_blob); err_blob = NULL; }

    if (FAILED(compile_hlsl(compile_fn, k_ps_src, "ps_4_0", &ps_blob, &err_blob)) || !ps_blob) {
        g_d3d_failed = 1;
        sb_log(0, "drag-favorite-gifs: PS compile failed");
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
    cbd.ByteWidth = sizeof(DragCB);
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

static void draw_drag_overlay(uintptr_t renderer) {
    bool active = false;
    bool need_cap = false;
    bool has_prev = false;
    bool has_dst = false;
    int dst_after = 0;
    TileRect src_r, dst_r;
    float cap_r[4] = {0};
    LONG cur_x = 0, cur_y = 0;
    float grab_rx = 0.5f, grab_ry = 0.5f;

    AcquireSRWLockShared(&g_lock);
    active = g_dragging;
    need_cap = g_need_capture_tex;
    has_prev = g_preview_captured;
    has_dst = g_dst_valid;
    dst_after = g_dst_after;
    src_r = g_src_tile;
    dst_r = g_dst_tile;
    grab_rx = g_grab_rx;
    grab_ry = g_grab_ry;
    memcpy(cap_r, g_cap_src_phys, sizeof(cap_r));
    cur_x = g_cur_x;
    cur_y = g_cur_y;
    ReleaseSRWLockShared(&g_lock);

    if (!active || renderer == 0) return;

    HWND hwnd = find_discord_hwnd();
    if (!hwnd || !IsWindow(hwnd)) return;
    RECT rc;
    if (!GetClientRect(hwnd, &rc)) return;
    LONG win_w = rc.right - rc.left;
    LONG win_h = rc.bottom - rc.top;
    if (win_w <= 0 || win_h <= 0) return;

    float dpi = get_dpi_scale(hwnd);
    POINT pt;
    if (GetCursorPos(&pt) && ScreenToClient(hwnd, &pt)) {
        cur_x = pt.x;
        cur_y = pt.y;
        AcquireSRWLockShared(&g_lock);
        if (g_dragging) {
            TileRect fresh_dst;
            int fresh_aft = 0;
            if (hit_test_tile_locked((float)cur_x / dpi, (float)cur_y / dpi, true, &fresh_dst, &fresh_aft)) {
                dst_r = fresh_dst;
                dst_after = adjust_adjacent_after_locked(&src_r, &fresh_dst, fresh_aft);
                has_dst = true;
            } else {
                has_dst = false;
            }
        }
        ReleaseSRWLockShared(&g_lock);
    }

    ID3D11DeviceContext* ctx = *(ID3D11DeviceContext**)(renderer + (uintptr_t)g_scan.renderer_ctx_off);
    ID3D11RenderTargetView* rtv = *(ID3D11RenderTargetView**)(renderer + (uintptr_t)g_scan.renderer_rtv_off);
    if (!ctx || !rtv) return;

    ID3D11Resource* res = NULL;
    ID3D11RenderTargetView_GetResource(rtv, &res);
    if (!res) return;
    ID3D11Texture2D* backbuf = NULL;
    HRESULT qi_hr = ID3D11Resource_QueryInterface(res, &kIID_ID3D11Texture2D, (void**)&backbuf);
    ID3D11Resource_Release(res);
    if (FAILED(qi_hr) || !backbuf) return;

    D3D11_TEXTURE2D_DESC bdesc;
    ID3D11Texture2D_GetDesc(backbuf, &bdesc);
    if (bdesc.Width < 200 || bdesc.Height < 200) {
        ID3D11Texture2D_Release(backbuf);
        return;
    }

    D3D11_RENDER_TARGET_VIEW_DESC rtv_desc;
    memset(&rtv_desc, 0, sizeof(rtv_desc));
    ID3D11RenderTargetView_GetDesc(rtv, &rtv_desc);
    DXGI_FORMAT sample_fmt = (rtv_desc.Format != DXGI_FORMAT_UNKNOWN) ? rtv_desc.Format : bdesc.Format;

    ID3D11Device* dev = NULL;
    ID3D11DeviceContext_GetDevice(ctx, &dev);
    if (!dev || !init_d3d_resources(dev) || !ensure_copy_tex(dev, bdesc.Width, bdesc.Height, sample_fmt)) {
        if (dev) ID3D11Device_Release(dev);
        ID3D11Texture2D_Release(backbuf);
        return;
    }

    float scale_x = (float)bdesc.Width / (float)win_w;
    float scale_y = (float)bdesc.Height / (float)win_h;
    float sx_log = dpi * scale_x;
    float sy_log = dpi * scale_y;

    if (need_cap) {
        if (bdesc.SampleDesc.Count > 1) {
            ID3D11DeviceContext_ResolveSubresource(ctx, (ID3D11Resource*)g_copy_tex, 0,
                                                   (ID3D11Resource*)backbuf, 0, sample_fmt);
        } else {
            ID3D11DeviceContext_CopyResource(ctx, (ID3D11Resource*)g_copy_tex, (ID3D11Resource*)backbuf);
        }
        float cx0 = src_r.x * sx_log;
        float cy0 = src_r.y * sy_log;
        float cw  = src_r.w * sx_log;
        float ch  = src_r.h * sy_log;
        AcquireSRWLockExclusive(&g_lock);
        g_cap_src_phys[0] = cx0;
        g_cap_src_phys[1] = cy0;
        g_cap_src_phys[2] = cw;
        g_cap_src_phys[3] = ch;
        g_need_capture_tex = false;
        g_preview_captured = true;
        memcpy(cap_r, g_cap_src_phys, sizeof(cap_r));
        has_prev = true;
        ReleaseSRWLockExclusive(&g_lock);
    }

    DragCB cb_data;
    memset(&cb_data, 0, sizeof(cb_data));
    cb_data.srcRect[0] = src_r.x * sx_log;
    cb_data.srcRect[1] = src_r.y * sy_log;
    cb_data.srcRect[2] = src_r.w * sx_log;
    cb_data.srcRect[3] = src_r.h * sy_log;

    if (has_dst && strcmp(src_r.url, dst_r.url) != 0) {
        float dx0 = dst_r.x * sx_log;
        float dy0 = dst_r.y * sy_log;
        float dw  = dst_r.w * sx_log;
        float dh  = dst_r.h * sy_log;
        cb_data.dstRect[0] = dx0;
        cb_data.dstRect[1] = dy0;
        cb_data.dstRect[2] = dw;
        cb_data.dstRect[3] = dh;

        float bar_w = 4.0f * scale_x * dpi;
        if (bar_w < 3.0f) bar_w = 3.0f;
        cb_data.barRect[0] = dst_after ? (dx0 + dw - bar_w * 0.5f) : (dx0 - bar_w * 0.5f);
        cb_data.barRect[1] = dy0;
        cb_data.barRect[2] = bar_w;
        cb_data.barRect[3] = dh;
    }

    float pw = src_r.w * sx_log * 0.85f;
    float ph = src_r.h * sy_log * 0.85f;
    float cur_px_x = (float)cur_x * scale_x;
    float cur_px_y = (float)cur_y * scale_y;
    if (has_prev && pw > 4.0f && ph > 4.0f) {
        cb_data.prevRect[0] = cur_px_x - pw * grab_rx;
        cb_data.prevRect[1] = cur_px_y - ph * grab_ry;
        cb_data.prevRect[2] = pw;
        cb_data.prevRect[3] = ph;
    }
    memcpy(cb_data.capSrcRect, cap_r, sizeof(cap_r));
    cb_data.screenW = (float)bdesc.Width;
    cb_data.screenH = (float)bdesc.Height;
    cb_data.hasPreview = has_prev ? 1.0f : 0.0f;
    cb_data.borderPx = 2.0f * dpi * scale_x;

    D3D11_MAPPED_SUBRESOURCE mapped;
    if (SUCCEEDED(ID3D11DeviceContext_Map(ctx, (ID3D11Resource*)g_cbuffer, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped))) {
        memcpy(mapped.pData, &cb_data, sizeof(cb_data));
        ID3D11DeviceContext_Unmap(ctx, (ID3D11Resource*)g_cbuffer, 0);
    }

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

    D3D11_VIEWPORT vp;
    memset(&vp, 0, sizeof(vp));
    vp.Width = (FLOAT)bdesc.Width;
    vp.Height = (FLOAT)bdesc.Height;
    vp.MaxDepth = 1.0f;

    D3D11_RECT full_sc = { 0, 0, (LONG)bdesc.Width, (LONG)bdesc.Height };
    FLOAT bf_zero[4] = {0.0f, 0.0f, 0.0f, 0.0f};

    ID3D11DeviceContext_OMSetRenderTargets(ctx, 1, &rtv, NULL);
    ID3D11DeviceContext_RSSetViewports(ctx, 1, &vp);
    ID3D11DeviceContext_RSSetScissorRects(ctx, 1, &full_sc);
    ID3D11DeviceContext_RSSetState(ctx, g_rast_state);
    ID3D11DeviceContext_OMSetDepthStencilState(ctx, g_depth_state, 0);
    ID3D11DeviceContext_OMSetBlendState(ctx, g_blend_state, bf_zero, 0xFFFFFFFFu);
    ID3D11DeviceContext_IASetInputLayout(ctx, NULL);
    ID3D11DeviceContext_IASetPrimitiveTopology(ctx, D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ID3D11DeviceContext_VSSetShader(ctx, g_vs, NULL, 0);
    ID3D11DeviceContext_GSSetShader(ctx, NULL, NULL, 0);
    ID3D11DeviceContext_PSSetShader(ctx, g_ps, NULL, 0);
    ID3D11DeviceContext_PSSetShaderResources(ctx, 0, 1, &g_copy_srv);
    ID3D11DeviceContext_PSSetSamplers(ctx, 0, 1, &g_samp_linear);
    ID3D11DeviceContext_PSSetConstantBuffers(ctx, 0, 1, &g_cbuffer);

    ID3D11DeviceContext_Draw(ctx, 3, 0);

    ID3D11DeviceContext_OMSetRenderTargets(ctx, 8, old_rtvs, old_dsv);
    for (int i = 0; i < 8; i++) if (old_rtvs[i]) ID3D11RenderTargetView_Release(old_rtvs[i]);
    if (old_dsv) ID3D11DepthStencilView_Release(old_dsv);

    ID3D11DeviceContext_RSSetViewports(ctx, old_num_vp, old_vps);
    ID3D11DeviceContext_RSSetScissorRects(ctx, old_num_sc, old_scs);

    ID3D11DeviceContext_VSSetShader(ctx, old_vs, old_vs_ci, old_vs_nci);
    if (old_vs) ID3D11VertexShader_Release(old_vs);
    for (UINT i = 0; i < old_vs_nci && i < 8; i++) if (old_vs_ci[i]) ID3D11ClassInstance_Release(old_vs_ci[i]);

    ID3D11DeviceContext_PSSetShader(ctx, old_ps, old_ps_ci, old_ps_nci);
    if (old_ps) ID3D11PixelShader_Release(old_ps);
    for (UINT i = 0; i < old_ps_nci && i < 8; i++) if (old_ps_ci[i]) ID3D11ClassInstance_Release(old_ps_ci[i]);

    ID3D11DeviceContext_GSSetShader(ctx, old_gs, old_gs_ci, old_gs_nci);
    if (old_gs) ID3D11GeometryShader_Release(old_gs);
    for (UINT i = 0; i < old_gs_nci && i < 8; i++) if (old_gs_ci[i]) ID3D11ClassInstance_Release(old_gs_ci[i]);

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
}

static void on_draw_cb(uintptr_t renderer, int32_t entering) {
    if (InterlockedCompareExchange(&g_live, 0, 0) == 0 || renderer == 0) return;

    AcquireSRWLockShared(&g_lock);
    bool drag_now = g_dragging;
    ReleaseSRWLockShared(&g_lock);

    if (entering != 0) {
        if (g_subclassed_hwnd == NULL) {
            HWND hwnd = find_discord_hwnd();
            if (hwnd) ensure_window_subclass(hwnd);
        }
        if (drag_now || InterlockedExchange(&g_dirty_clear, 0) != 0) {
            if (g_scan.renderer_damage_off != 0) {
                *(volatile uint32_t*)(renderer + (uintptr_t)g_scan.renderer_damage_off) = 0;
            }
        }
        return;
    }

    if (drag_now) {
        draw_drag_overlay(renderer);
        if (InterlockedCompareExchange(&g_keep_frames_ok, 0, 0) != 0 && g_api.present_again) {
            g_api.present_again(g_api.context, 1);
        }
    }
}

__declspec(dllexport) int32_t sunbird_native_init(const SunbirdApi* api) {
    if (!api || api->version < 1 || !api->hook || !api->observe_draw) return -1;
    g_api = *api;

    HMODULE h_exe = GetModuleHandleW(NULL);
    SbModule mod;
    if (!h_exe || !sb_mod_from_hmodule(h_exe, &mod)) {
        sb_log(0, "drag-favorite-gifs v2.0.1: PE parse failed");
        return -2;
    }

    char cbuf[512];
    size_t clen = 0;
    bool ok = false;
    char tag[24];
    if (sb_cache_get(&g_api, DFG_CACHE_KEY, cbuf, sizeof(cbuf), &clen) &&
        dfg_scan_from_json(cbuf, clen, &mod, &g_scan)) {
        ok = true;
        snprintf(tag, sizeof(tag), "hit");
    } else {
        SbLocators loc;
        if (!sb_loc_load_api(&g_api, &loc)) {
            sb_log(0, "drag-favorite-gifs v2.0.1: locators.json load failed");
            return -2;
        }
        DWORD t0 = GetTickCount();
        ok = dfg_scan_resolve(&mod, &loc, &g_scan);
        DWORD dt = GetTickCount() - t0;
        sb_loc_free(&loc);
        if (ok) {
            snprintf(tag, sizeof(tag), "%lums", (unsigned long)dt);
            if (dfg_scan_to_json(&g_scan, cbuf, sizeof(cbuf)) > 0) {
                sb_cache_put(&g_api, DFG_CACHE_KEY, cbuf);
            }
        } else {
            snprintf(tag, sizeof(tag), "fail");
        }
    }
    AcquireSRWLockExclusive(&g_lock);
    snprintf(g_cache_tag, sizeof(g_cache_tag), "%s", tag);
    ReleaseSRWLockExclusive(&g_lock);

    if (!ok) {
        sb_log(0, "drag-favorite-gifs v2.0.1: dynamic scan failed");
        return -3;
    }

    HMODULE u32 = GetModuleHandleW(L"user32.dll");
    if (u32) g_get_dpi_for_window = (GetDpiForWindowFn)(void*)GetProcAddress(u32, "GetDpiForWindow");

    void* orig = NULL;
    if (g_api.hook(g_api.context, (void*)((uint8_t*)mod.base + (uintptr_t)g_scan.render_gif_tile),
                   (void*)render_gif_tile_detour, &orig) != 0 || !orig) {
        sb_log(0, "drag-favorite-gifs v2.0.0: failed to hook render_gif_tile");
        return -4;
    }
    g_orig_render_gif_tile = (RenderGifTileFn)orig;

    orig = NULL;
    if (g_api.hook(g_api.context, (void*)((uint8_t*)mod.base + (uintptr_t)g_scan.div_paint),
                   (void*)div_paint_detour, &orig) != 0 || !orig) {
        sb_log(0, "drag-favorite-gifs v2.0.0: failed to hook Div::prepaint");
        return -4;
    }
    g_orig_div_paint = (DivPaintFn)orig;

    if (g_api.observe_draw(g_api.context, on_draw_cb) != 0) {
        sb_log(0, "drag-favorite-gifs v2.0.0: failed to register observe_draw");
        return -5;
    }
    InterlockedExchange(&g_obs_installed, 1);

    InterlockedExchange(&g_live, 1);
    char msg[160];
    snprintf(msg, sizeof(msg), "drag-favorite-gifs v2.0.1: ready (c=%s rgt=0x%08X dp=0x%08X rtv=0x%X)",
             tag, g_scan.render_gif_tile, g_scan.div_paint, g_scan.renderer_rtv_off);
    sb_log(2, msg);
    return 0;
}

__declspec(dllexport) void sunbird_native_unload(void) {
    InterlockedExchange(&g_live, 0);
    stop_keep_frames();
    if (g_subclassed_hwnd && IsWindow(g_subclassed_hwnd) && g_orig_wndproc) {
        LONG_PTR cur = GetWindowLongPtrW(g_subclassed_hwnd, GWLP_WNDPROC);
        if (cur == (LONG_PTR)dfg_wndproc) {
            SetWindowLongPtrW(g_subclassed_hwnd, GWLP_WNDPROC, (LONG_PTR)g_orig_wndproc);
        }
    }
    g_subclassed_hwnd = NULL;
    g_orig_wndproc = NULL;
    release_d3d_resources();
}

__declspec(dllexport) void dfg_set_config(const uint8_t* arg, size_t len, SunbirdReply reply, void* slot) {
    char buf[64];
    size_t n = len < sizeof(buf) - 1 ? len : sizeof(buf) - 1;
    if (arg && n > 0) memcpy(buf, arg, n);
    buf[n] = '\0';

    int en = 1, thr = 6;
    if (sscanf(buf, "%d,%d", &en, &thr) >= 2) {
        if (thr < 3) thr = 3;
        if (thr > 20) thr = 20;
        AcquireSRWLockExclusive(&g_lock);
        g_cfg_enabled = en ? 1 : 0;
        g_cfg_threshold_px = thr;
        if (!g_cfg_enabled) cancel_drag_locked();
        ReleaseSRWLockExclusive(&g_lock);
    }
    if (reply) reply(slot, (const uint8_t*)"ok", 2);
}

__declspec(dllexport) void dfg_set_favs(const uint8_t* arg, size_t len, SunbirdReply reply, void* slot) {
    AcquireSRWLockExclusive(&g_lock);
    memset(g_fav_set, 0, sizeof(g_fav_set));
    g_fav_count = 0;
    if (arg && len > 0) {
        const char* p = (const char*)arg;
        const char* end = p + len;
        while (p < end) {
            const char* nl = (const char*)memchr(p, '\n', (size_t)(end - p));
            const char* lend = nl ? nl : end;
            while (lend > p && (*(lend - 1) == '\r' || *(lend - 1) == ' ')) lend--;
            if (lend > p) {
                insert_fav_locked(p, (size_t)(lend - p));
            }
            p = nl ? (nl + 1) : end;
        }
    }
    ReleaseSRWLockExclusive(&g_lock);
    if (reply) reply(slot, (const uint8_t*)"ok", 2);
}

__declspec(dllexport) void dfg_poll_move(const uint8_t* arg, size_t len, SunbirdReply reply, void* slot) {
    (void)arg; (void)len;
    char out[1200];
    out[0] = '\0';
    AcquireSRWLockExclusive(&g_lock);
    if (g_pending_move[0] != '\0') {
        snprintf(out, sizeof(out), "%s", g_pending_move);
        g_pending_move[0] = '\0';
    }
    ReleaseSRWLockExclusive(&g_lock);
    if (reply) reply(slot, (const uint8_t*)out, strlen(out));
}

__declspec(dllexport) void dfg_status(const uint8_t* arg, size_t len, SunbirdReply reply, void* slot) {
    (void)arg; (void)len;
    AcquireSRWLockShared(&g_lock);
    int en = g_cfg_enabled;
    int thr = g_cfg_threshold_px;
    uint32_t favs = g_fav_count;
    uint32_t tiles = g_tiles_count;
    uint32_t gen = g_tiles_gen;
    int drag = g_dragging ? 1 : 0;
    int sub = (g_subclassed_hwnd != NULL && g_orig_wndproc != NULL) ? 1 : 0;
    float last_lx = g_last_md_lx;
    float last_ly = g_last_md_ly;
    float last_dpi = g_last_dpi;
    char t0_buf[64] = "";
    if (tiles > 0) {
        snprintf(t0_buf, sizeof(t0_buf), " t0=%.0f,%.0f %.0fx%.0f",
                 (double)g_tiles[0].x, (double)g_tiles[0].y,
                 (double)g_tiles[0].w, (double)g_tiles[0].h);
    }
    char tag[24];
    snprintf(tag, sizeof(tag), "%s", g_cache_tag);
    ReleaseSRWLockShared(&g_lock);

    char out[512];
    snprintf(out, sizeof(out),
             "v2.0.1 c=%s hooks=%d%d d3d=%d sub=%d en=%d thr=%dpx | favs=%u tiles=%u gen=%u%s | rc=%lld rp=%lld pc=%lld ph=%lld | md=%lld last=%.0f,%.0f dpi=%.2f arm=%lld drag=%d moves=%lld",
             tag,
             g_orig_render_gif_tile != NULL,
             g_orig_div_paint != NULL,
             (int)(g_d3d_failed == 0 && InterlockedCompareExchange(&g_obs_installed, 0, 0) != 0),
             sub, en, thr, favs, tiles, gen, t0_buf,
             (long long)InterlockedCompareExchange64(&g_stat_render_calls, 0, 0),
             (long long)InterlockedCompareExchange64(&g_stat_render_pending, 0, 0),
             (long long)InterlockedCompareExchange64(&g_stat_paint_calls, 0, 0),
             (long long)InterlockedCompareExchange64(&g_stat_paint_hits, 0, 0),
             (long long)InterlockedCompareExchange64(&g_stat_mdown, 0, 0),
             (double)last_lx, (double)last_ly, (double)last_dpi,
             (long long)InterlockedCompareExchange64(&g_stat_armed, 0, 0),
             drag,
             (long long)InterlockedCompareExchange64(&g_stat_moves, 0, 0));
    if (reply) reply(slot, (const uint8_t*)out, strlen(out));
}
