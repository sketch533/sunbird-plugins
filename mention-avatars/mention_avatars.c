#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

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

typedef struct __attribute__((aligned(8))) { uint8_t b[0xA8]; } RawPill;
typedef struct __attribute__((aligned(8))) { uint8_t b[0x98]; } RawInlineIcon;
typedef struct __attribute__((aligned(8))) {
    uint64_t cap;
    const char* ptr;
    size_t len;
} RawRustString;

typedef void* (*AttachMentionIconsFn)(RawPill* sret, RawPill* pill_in, const uint8_t* block,
                                      uint64_t byte_start, uint64_t byte_end,
                                      const void* ctx, const uint8_t* style);
typedef void* (*InsertInlineIconFn)(RawPill* sret, RawPill* pill_in, RawInlineIcon* icon);
typedef void* (*BuildImgIconFn)(uint8_t* out_20, RawRustString* url_owned, uint8_t kind, float scaled_px);
typedef void* (*CloneStringFn)(RawRustString* out, const RawRustString* src);
typedef void* (*StrToSharedFn)(uint8_t* out_18, const char* ptr, size_t len);
typedef uint8_t (*IsCompactFn)(void);
typedef float (*GetScaleFn)(const void* cell);

#define ATTACH_MENTION_ICONS_RVA 0x10AC327CULL
#define INSERT_INLINE_ICON_RVA   0x10FC7987ULL
#define BUILD_IMG_ICON_RVA       0x10AC2277ULL
#define CLONE_STRING_RVA         0x0A7B9BF0ULL
#define STR_TO_SHARED_RVA        0x0A7BA007ULL
#define IS_COMPACT_RVA           0x0D5C2203ULL
#define GET_SCALE_RVA            0x0AC258E0ULL
#define SCALE_A_RVA              0x1813A218ULL
#define SCALE_B_RVA              0x1813A210ULL

#define USER_CAP   16384u
#define USER_MASK  (USER_CAP - 1u)
#define GUSER_CAP  8192u
#define GUSER_MASK (GUSER_CAP - 1u)
#define ROLE_CAP   4096u
#define ROLE_MASK  (ROLE_CAP - 1u)

typedef struct {
    uint64_t uid;
    uint8_t state;   /* 0 = empty, 1 = has hash, 2 = default_discrim */
    uint8_t def_idx; /* 0..5 */
    char hash[48];
} UserEntry;

typedef struct {
    uint64_t gid;
    uint64_t uid;
    uint8_t state;   /* 0 = empty, 1 = occupied */
    char hash[48];
} GuildUserEntry;

typedef struct {
    uint64_t rid;
    uint8_t state;   /* 0 = empty, 1 = occupied */
    char hash[48];
} RoleEntry;

static SunbirdApi g_api;
static SRWLOCK g_lock = SRWLOCK_INIT;
static volatile LONG g_live = 0;

static AttachMentionIconsFn g_orig_attach_mention_icons = NULL;
static InsertInlineIconFn g_insert_inline_icon = NULL;
static BuildImgIconFn g_build_img_icon = NULL;
static CloneStringFn g_clone_string = NULL;
static StrToSharedFn g_str_to_shared = NULL;
static IsCompactFn g_is_compact = NULL;
static GetScaleFn g_get_scale = NULL;
static const void* g_scale_a = NULL;
static const void* g_scale_b = NULL;

static UserEntry g_users[USER_CAP];
static GuildUserEntry g_guild_users[GUSER_CAP];
static RoleEntry g_roles[ROLE_CAP];

static uint32_t g_cnt_users = 0;
static uint32_t g_cnt_gusers = 0;
static uint32_t g_cnt_roles = 0;

static int g_cfg_enabled = 1;
static int g_cfg_role_icons = 1;
static int g_cfg_default_role_icon = 1;
static uint64_t g_cur_guild_id = 0;

static volatile LONG64 g_stat_calls = 0;
static volatile LONG64 g_stat_user_hits = 0;
static volatile LONG64 g_stat_role_hits = 0;
static volatile LONG64 g_stat_attached_user = 0;
static volatile LONG64 g_stat_attached_role = 0;

static void sb_log(uint32_t level, const char* msg) {
    if (g_api.log && msg) {
        g_api.log(g_api.context, level, (const uint8_t*)msg, strlen(msg));
    }
}

static inline uint64_t mix64(uint64_t x) {
    x ^= x >> 33;
    x *= 0xff51afd7ed558ccdULL;
    x ^= x >> 33;
    x *= 0xc4ceb9fe1a85ec53ULL;
    x ^= x >> 33;
    return x;
}

static inline void copy_hash(char dst[48], const char* src, size_t n) {
    if (!src || n == 0) {
        dst[0] = '\0';
        return;
    }
    if (n >= 48) n = 47;
    memcpy(dst, src, n);
    dst[n] = '\0';
}

static void upsert_user(uint64_t uid, const char* hash, size_t hlen, uint8_t def_idx) {
    if (uid == 0) return;
    uint32_t pos = (uint32_t)(mix64(uid) & USER_MASK);
    for (uint32_t step = 0; step < USER_CAP; step++) {
        UserEntry* e = &g_users[pos];
        if (e->state == 0 || e->uid == uid) {
            if (e->state == 0) {
                e->uid = uid;
                g_cnt_users++;
            }
            if (hash && hlen > 0) {
                e->state = 1;
                copy_hash(e->hash, hash, hlen);
            } else {
                e->state = 2;
                e->def_idx = def_idx % 6;
                e->hash[0] = '\0';
            }
            return;
        }
        pos = (pos + 1u) & USER_MASK;
    }
}

static const UserEntry* find_user(uint64_t uid) {
    if (uid == 0) return NULL;
    uint32_t pos = (uint32_t)(mix64(uid) & USER_MASK);
    for (uint32_t step = 0; step < USER_CAP; step++) {
        const UserEntry* e = &g_users[pos];
        if (e->state == 0) return NULL;
        if (e->uid == uid) return e;
        pos = (pos + 1u) & USER_MASK;
    }
    return NULL;
}

static void upsert_guild_user(uint64_t gid, uint64_t uid, const char* hash, size_t hlen) {
    if (gid == 0 || uid == 0) return;
    uint64_t key = mix64(gid) ^ mix64(uid * 0x9e3779b97f4a7c15ULL);
    uint32_t pos = (uint32_t)(key & GUSER_MASK);
    for (uint32_t step = 0; step < GUSER_CAP; step++) {
        GuildUserEntry* e = &g_guild_users[pos];
        if (e->state == 0 || (e->gid == gid && e->uid == uid)) {
            if (e->state == 0) {
                e->gid = gid;
                e->uid = uid;
                e->state = 1;
                g_cnt_gusers++;
            }
            copy_hash(e->hash, hash, hlen);
            return;
        }
        pos = (pos + 1u) & GUSER_MASK;
    }
}

static const GuildUserEntry* find_guild_user(uint64_t gid, uint64_t uid) {
    if (gid == 0 || uid == 0) return NULL;
    uint64_t key = mix64(gid) ^ mix64(uid * 0x9e3779b97f4a7c15ULL);
    uint32_t pos = (uint32_t)(key & GUSER_MASK);
    for (uint32_t step = 0; step < GUSER_CAP; step++) {
        const GuildUserEntry* e = &g_guild_users[pos];
        if (e->state == 0) return NULL;
        if (e->gid == gid && e->uid == uid) return e;
        pos = (pos + 1u) & GUSER_MASK;
    }
    return NULL;
}

static void upsert_role(uint64_t rid, const char* hash, size_t hlen) {
    if (rid == 0) return;
    uint32_t pos = (uint32_t)(mix64(rid) & ROLE_MASK);
    for (uint32_t step = 0; step < ROLE_CAP; step++) {
        RoleEntry* e = &g_roles[pos];
        if (e->state == 0 || e->rid == rid) {
            if (e->state == 0) {
                e->rid = rid;
                e->state = 1;
                g_cnt_roles++;
            }
            copy_hash(e->hash, hash, hlen);
            return;
        }
        pos = (pos + 1u) & ROLE_MASK;
    }
}

static const RoleEntry* find_role(uint64_t rid) {
    if (rid == 0) return NULL;
    uint32_t pos = (uint32_t)(mix64(rid) & ROLE_MASK);
    for (uint32_t step = 0; step < ROLE_CAP; step++) {
        const RoleEntry* e = &g_roles[pos];
        if (e->state == 0) return NULL;
        if (e->rid == rid) return e;
        pos = (pos + 1u) & ROLE_MASK;
    }
    return NULL;
}

static float compute_icon_scale(float font_px) {
    uint8_t compact = g_is_compact();
    float s = font_px * g_get_scale(g_scale_a);
    if (!compact) s *= g_get_scale(g_scale_b);
    return s;
}

static void build_image_inline_icon(RawInlineIcon* icon, const char* url, float size_px,
                                    float margin_r, float margin_l, float y_shift,
                                    float radius, const char* static_id) {
    memset(icon, 0, sizeof(*icon));
    size_t url_len = strlen(url);
    float scaled_px = compute_icon_scale(size_px);

    RawRustString view = { 0ULL, url, url_len };
    RawRustString s1;
    memset(&s1, 0, sizeof(s1));
    g_clone_string(&s1, &view);

    g_build_img_icon(icon->b + 0x00, &s1, 6, scaled_px);
    g_str_to_shared(icon->b + 0x20, url, url_len);

    icon->b[0x38] = 0xFF;
    icon->b[0x50] = 0x18;
    const char* id_ptr = static_id;
    size_t id_len = strlen(static_id);
    memcpy(icon->b + 0x58, &id_ptr, sizeof(id_ptr));
    memcpy(icon->b + 0x60, &id_len, sizeof(id_len));

    uint64_t zero64 = 0;
    uint32_t zero32 = 0;
    memcpy(icon->b + 0x68, &zero64, sizeof(zero64));
    memcpy(icon->b + 0x70, &zero32, sizeof(zero32));

    memcpy(icon->b + 0x84, &size_px, sizeof(float));
    memcpy(icon->b + 0x88, &margin_r, sizeof(float));
    memcpy(icon->b + 0x8C, &margin_l, sizeof(float));
    memcpy(icon->b + 0x90, &y_shift, sizeof(float));
    memcpy(icon->b + 0x94, &radius, sizeof(float));
}

static void build_svg_inline_icon(RawInlineIcon* icon, const char* svg_path, float size_px,
                                  float margin_r, float margin_l, const char* static_id) {
    memset(icon, 0, sizeof(*icon));
    uint64_t svg_tag = 5;
    memcpy(icon->b + 0x00, &svg_tag, sizeof(svg_tag));
    icon->b[0x08] = 0x18;
    const char* p_ptr = svg_path;
    size_t p_len = strlen(svg_path);
    memcpy(icon->b + 0x10, &p_ptr, sizeof(p_ptr));
    memcpy(icon->b + 0x18, &p_len, sizeof(p_len));

    icon->b[0x38] = 0xFF;
    icon->b[0x50] = 0x18;
    const char* id_ptr = static_id;
    size_t id_len = strlen(static_id);
    memcpy(icon->b + 0x58, &id_ptr, sizeof(id_ptr));
    memcpy(icon->b + 0x60, &id_len, sizeof(id_len));

    uint64_t zero64 = 0;
    uint32_t zero32 = 0;
    float zero_f = 0.0f;
    memcpy(icon->b + 0x68, &zero64, sizeof(zero64));
    memcpy(icon->b + 0x70, &zero32, sizeof(zero32));

    memcpy(icon->b + 0x84, &size_px, sizeof(float));
    memcpy(icon->b + 0x88, &margin_r, sizeof(float));
    memcpy(icon->b + 0x8C, &margin_l, sizeof(float));
    memcpy(icon->b + 0x90, &zero_f, sizeof(float));
    memcpy(icon->b + 0x94, &zero_f, sizeof(float));
}

static void* attach_mention_icons_detour(RawPill* sret, RawPill* pill_in, const uint8_t* block,
                                         uint64_t byte_start, uint64_t byte_end,
                                         const void* ctx, const uint8_t* style) {
    void* ret = g_orig_attach_mention_icons(sret, pill_in, block, byte_start, byte_end, ctx, style);
    if (InterlockedCompareExchange(&g_live, 0, 0) == 0 || !sret || !block || !style) {
        return ret;
    }

    InterlockedIncrement64(&g_stat_calls);

    int en = 0, ri = 0, dri = 0;
    uint64_t cur_gid = 0;
    AcquireSRWLockShared(&g_lock);
    en = g_cfg_enabled;
    ri = g_cfg_role_icons;
    dri = g_cfg_default_role_icon;
    cur_gid = g_cur_guild_id;
    ReleaseSRWLockShared(&g_lock);

    if (!en) return ret;

    const uint8_t* spans_ptr = *(const uint8_t* const*)(block + 0x38);
    uint64_t spans_len = *(const uint64_t*)(block + 0x40);
    if ((uintptr_t)spans_ptr < 0x10000ULL || spans_len == 0 || spans_len > 2048ULL) {
        return ret;
    }

    const uint8_t* matched = NULL;
    for (uint64_t i = 0; i < spans_len; i++) {
        const uint8_t* sp = spans_ptr + i * 0x50ULL;
        uint64_t s0 = *(const uint64_t*)(sp + 0x00);
        uint64_t s1 = *(const uint64_t*)(sp + 0x08);
        if (s0 == byte_start && byte_end <= s1) {
            matched = sp;
            break;
        }
    }
    if (!matched) return ret;

    float font_px = *(const float*)(style + 0x10);
    if (!isfinite(font_px) || font_px < 8.0f || font_px > 64.0f) {
        font_px = 16.0f;
    }

    uint64_t tag = *(const uint64_t*)(matched + 0x10);
    if (tag == 6ULL) {
        uint64_t uid = *(const uint64_t*)(matched + 0x18);
        if (uid == 0) return ret;
        InterlockedIncrement64(&g_stat_user_hits);

        char url[256];
        url[0] = '\0';

        AcquireSRWLockShared(&g_lock);
        const GuildUserEntry* gu = cur_gid ? find_guild_user(cur_gid, uid) : NULL;
        if (gu && gu->hash[0] != '\0') {
            snprintf(url, sizeof(url),
                     "https://cdn.discordapp.com/guilds/%llu/users/%llu/avatars/%s.png?size=32",
                     (unsigned long long)cur_gid, (unsigned long long)uid, gu->hash);
        } else {
            const UserEntry* u = find_user(uid);
            if (u && u->state == 1 && u->hash[0] != '\0') {
                snprintf(url, sizeof(url),
                         "https://cdn.discordapp.com/avatars/%llu/%s.png?size=32",
                         (unsigned long long)uid, u->hash);
            } else if (u && u->state == 2) {
                snprintf(url, sizeof(url),
                         "https://cdn.discordapp.com/embed/avatars/%u.png",
                         (unsigned)u->def_idx);
            } else {
                snprintf(url, sizeof(url),
                         "https://cdn.discordapp.com/embed/avatars/%u.png",
                         (unsigned)((uid >> 22) % 6ULL));
            }
        }
        ReleaseSRWLockShared(&g_lock);

        if (url[0] != '\0') {
            RawInlineIcon icon;
            build_image_inline_icon(&icon, url, font_px, 4.0f, 1.0f, 3.2f, 9999.0f, "mention-avatar");
            RawPill tmp = *sret;
            g_insert_inline_icon(sret, &tmp, &icon);
            InterlockedIncrement64(&g_stat_attached_user);
        }
    } else if (tag == 7ULL && ri) {
        uint64_t has_role = *(const uint64_t*)(matched + 0x18);
        if (has_role == 1ULL) {
            uint64_t rid = *(const uint64_t*)(matched + 0x20);
            if (rid == 0) return ret;
            InterlockedIncrement64(&g_stat_role_hits);

            char rhash[48];
            rhash[0] = '\0';
            AcquireSRWLockShared(&g_lock);
            const RoleEntry* r = find_role(rid);
            if (r && r->hash[0] != '\0') {
                snprintf(rhash, sizeof(rhash), "%s", r->hash);
            }
            ReleaseSRWLockShared(&g_lock);

            if (rhash[0] != '\0') {
                char url[256];
                snprintf(url, sizeof(url),
                         "https://cdn.discordapp.com/role-icons/%llu/%s.png?size=32",
                         (unsigned long long)rid, rhash);
                RawInlineIcon icon;
                build_image_inline_icon(&icon, url, font_px, 3.0f, 1.0f, 3.2f, 4.0f, "mention-role-icon");
                RawPill tmp = *sret;
                g_insert_inline_icon(sret, &tmp, &icon);
                InterlockedIncrement64(&g_stat_attached_role);
            } else if (dri) {
                RawInlineIcon icon;
                build_svg_inline_icon(&icon, "icons/Group.svg", font_px * 0.9f, 4.0f, 1.0f, "mention-role-icon");
                RawPill tmp = *sret;
                g_insert_inline_icon(sret, &tmp, &icon);
                InterlockedIncrement64(&g_stat_attached_role);
            }
        }
    }

    return ret;
}

static bool resolve_and_verify(void) {
    uintptr_t mod = (uintptr_t)GetModuleHandleW(NULL);
    if (!mod) return false;
    IMAGE_DOS_HEADER* dos = (IMAGE_DOS_HEADER*)mod;
    IMAGE_NT_HEADERS64* nt = (IMAGE_NT_HEADERS64*)(mod + dos->e_lfanew);
    uintptr_t img_end = mod + nt->OptionalHeader.SizeOfImage;

    static const uint8_t sig_attach[16]  = { 0x55,0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x56,0x57,0x53,0x48,0x81,0xEC,0x88 };
    static const uint8_t sig_insert[16]  = { 0x55,0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x56,0x57,0x53,0x48,0x81,0xEC,0xD8 };
    static const uint8_t sig_build[16]   = { 0x55,0x56,0x57,0x53,0x48,0x81,0xEC,0xC8,0x00,0x00,0x00,0x48,0x8D,0xAC,0x24,0x80 };
    static const uint8_t sig_clone[16]   = { 0x55,0x41,0x56,0x56,0x57,0x53,0x48,0x83,0xEC,0x20,0x48,0x8D,0x6C,0x24,0x20,0x48 };
    static const uint8_t sig_shared[16]  = { 0x41,0x57,0x41,0x56,0x56,0x57,0x53,0x48,0x83,0xEC,0x40,0x4C,0x89,0xC7,0x48,0x89 };
    static const uint8_t sig_compact[16] = { 0x48,0x8D,0x0D,0x66,0xB9,0x47,0x0A,0xE9,0xFC,0x36,0x66,0xFD,0x56,0x57,0x48,0x81 };
    static const uint8_t sig_scale[16]   = { 0x48,0x83,0xEC,0x28,0x48,0x8B,0x01,0x31,0xC9,0xFF,0x15,0x89,0x15,0x89,0x0E,0x48 };

    struct {
        uintptr_t rva;
        const uint8_t* sig;
        void** out;
    } checks[7] = {
        { (uintptr_t)ATTACH_MENTION_ICONS_RVA, sig_attach,  (void**)&g_orig_attach_mention_icons },
        { (uintptr_t)INSERT_INLINE_ICON_RVA,   sig_insert,  (void**)&g_insert_inline_icon },
        { (uintptr_t)BUILD_IMG_ICON_RVA,       sig_build,   (void**)&g_build_img_icon },
        { (uintptr_t)CLONE_STRING_RVA,         sig_clone,   (void**)&g_clone_string },
        { (uintptr_t)STR_TO_SHARED_RVA,        sig_shared,  (void**)&g_str_to_shared },
        { (uintptr_t)IS_COMPACT_RVA,           sig_compact, (void**)&g_is_compact },
        { (uintptr_t)GET_SCALE_RVA,            sig_scale,   (void**)&g_get_scale },
    };

    for (int i = 0; i < 7; i++) {
        uintptr_t addr = mod + checks[i].rva;
        if (addr < mod || addr + 16 >= img_end) return false;
        if (memcmp((const void*)addr, checks[i].sig, 16) != 0) return false;
        *checks[i].out = (void*)addr;
    }

    uintptr_t sa = mod + (uintptr_t)SCALE_A_RVA;
    uintptr_t sb = mod + (uintptr_t)SCALE_B_RVA;
    if (sa < mod || sa + 8 >= img_end || sb < mod || sb + 8 >= img_end) return false;
    g_scale_a = (const void*)sa;
    g_scale_b = (const void*)sb;
    return true;
}

__declspec(dllexport) int32_t sunbird_native_init(const SunbirdApi* api) {
    if (!api || api->version < 1 || !api->hook) return -1;
    g_api = *api;

    if (!resolve_and_verify()) {
        sb_log(0, "mention-avatars: binary signature mismatch (Discord updated?)");
        return -3;
    }

    void* orig = NULL;
    void* target = (void*)g_orig_attach_mention_icons;
    if (g_api.hook(g_api.context, target, (void*)attach_mention_icons_detour, &orig) != 0 || !orig) {
        sb_log(0, "mention-avatars: failed to hook attach_mention_icons");
        return -4;
    }
    g_orig_attach_mention_icons = (AttachMentionIconsFn)orig;

    InterlockedExchange(&g_live, 1);
    sb_log(2, "mention-avatars v1.0.1: ready (MentionAvatars native hook)");
    return 0;
}

__declspec(dllexport) void sunbird_native_unload(void) {
    InterlockedExchange(&g_live, 0);
}

__declspec(dllexport) void ma_set_config(const uint8_t* arg, size_t len, SunbirdReply reply, void* slot) {
    char buf[64];
    size_t n = len < sizeof(buf) - 1 ? len : sizeof(buf) - 1;
    if (arg && n > 0) memcpy(buf, arg, n);
    buf[n] = '\0';

    int en = 1, ri = 1, dri = 1;
    if (sscanf(buf, "%d,%d,%d", &en, &ri, &dri) >= 3) {
        AcquireSRWLockExclusive(&g_lock);
        g_cfg_enabled = en ? 1 : 0;
        g_cfg_role_icons = ri ? 1 : 0;
        g_cfg_default_role_icon = dri ? 1 : 0;
        ReleaseSRWLockExclusive(&g_lock);
        if (g_api.redraw) g_api.redraw(g_api.context);
    }
    if (reply) reply(slot, (const uint8_t*)"ok", 2);
}

__declspec(dllexport) void ma_set_guild(const uint8_t* arg, size_t len, SunbirdReply reply, void* slot) {
    char buf[64];
    size_t n = len < sizeof(buf) - 1 ? len : sizeof(buf) - 1;
    if (arg && n > 0) memcpy(buf, arg, n);
    buf[n] = '\0';

    uint64_t gid = strtoull(buf, NULL, 10);
    bool changed = false;
    AcquireSRWLockExclusive(&g_lock);
    if (gid != g_cur_guild_id) {
        g_cur_guild_id = gid;
        changed = true;
    }
    ReleaseSRWLockExclusive(&g_lock);
    if (changed && g_api.redraw) g_api.redraw(g_api.context);
    if (reply) reply(slot, (const uint8_t*)"ok", 2);
}

__declspec(dllexport) void ma_put_users(const uint8_t* arg, size_t len, SunbirdReply reply, void* slot) {
    if (arg && len > 0) {
        const char* p = (const char*)arg;
        const char* end = p + len;
        AcquireSRWLockExclusive(&g_lock);
        while (p < end) {
            const char* nl = (const char*)memchr(p, '\n', (size_t)(end - p));
            const char* lend = nl ? nl : end;
            if (lend > p) {
                const char* t1 = (const char*)memchr(p, '\t', (size_t)(lend - p));
                if (t1) {
                    const char* t2 = (const char*)memchr(t1 + 1, '\t', (size_t)(lend - (t1 + 1)));
                    char uid_buf[32];
                    size_t ulen = (size_t)(t1 - p);
                    if (ulen > 0 && ulen < sizeof(uid_buf)) {
                        memcpy(uid_buf, p, ulen);
                        uid_buf[ulen] = '\0';
                        uint64_t uid = strtoull(uid_buf, NULL, 10);
                        const char* hash_p = t1 + 1;
                        size_t hlen = t2 ? (size_t)(t2 - hash_p) : (size_t)(lend - hash_p);
                        uint8_t def_idx = 0;
                        if (t2 && t2 + 1 < lend) {
                            def_idx = (uint8_t)(strtoul(t2 + 1, NULL, 10) % 6ULL);
                        } else {
                            def_idx = (uint8_t)((uid >> 22) % 6ULL);
                        }
                        upsert_user(uid, hash_p, hlen, def_idx);
                    }
                }
            }
            p = nl ? (nl + 1) : end;
        }
        ReleaseSRWLockExclusive(&g_lock);
    }
    if (reply) reply(slot, (const uint8_t*)"ok", 2);
}

__declspec(dllexport) void ma_put_guild_avatars(const uint8_t* arg, size_t len, SunbirdReply reply, void* slot) {
    if (arg && len > 0) {
        const char* p = (const char*)arg;
        const char* end = p + len;
        AcquireSRWLockExclusive(&g_lock);
        while (p < end) {
            const char* nl = (const char*)memchr(p, '\n', (size_t)(end - p));
            const char* lend = nl ? nl : end;
            if (lend > p) {
                const char* t1 = (const char*)memchr(p, '\t', (size_t)(lend - p));
                if (t1) {
                    const char* t2 = (const char*)memchr(t1 + 1, '\t', (size_t)(lend - (t1 + 1)));
                    if (t2) {
                        char gid_buf[32], uid_buf[32];
                        size_t glen = (size_t)(t1 - p);
                        size_t ulen = (size_t)(t2 - (t1 + 1));
                        if (glen > 0 && glen < sizeof(gid_buf) && ulen > 0 && ulen < sizeof(uid_buf)) {
                            memcpy(gid_buf, p, glen); gid_buf[glen] = '\0';
                            memcpy(uid_buf, t1 + 1, ulen); uid_buf[ulen] = '\0';
                            uint64_t gid = strtoull(gid_buf, NULL, 10);
                            uint64_t uid = strtoull(uid_buf, NULL, 10);
                            const char* hash_p = t2 + 1;
                            size_t hlen = (size_t)(lend - hash_p);
                            upsert_guild_user(gid, uid, hash_p, hlen);
                        }
                    }
                }
            }
            p = nl ? (nl + 1) : end;
        }
        ReleaseSRWLockExclusive(&g_lock);
    }
    if (reply) reply(slot, (const uint8_t*)"ok", 2);
}

__declspec(dllexport) void ma_put_roles(const uint8_t* arg, size_t len, SunbirdReply reply, void* slot) {
    if (arg && len > 0) {
        const char* p = (const char*)arg;
        const char* end = p + len;
        AcquireSRWLockExclusive(&g_lock);
        while (p < end) {
            const char* nl = (const char*)memchr(p, '\n', (size_t)(end - p));
            const char* lend = nl ? nl : end;
            if (lend > p) {
                const char* t1 = (const char*)memchr(p, '\t', (size_t)(lend - p));
                if (t1) {
                    char rid_buf[32];
                    size_t rlen = (size_t)(t1 - p);
                    if (rlen > 0 && rlen < sizeof(rid_buf)) {
                        memcpy(rid_buf, p, rlen);
                        rid_buf[rlen] = '\0';
                        uint64_t rid = strtoull(rid_buf, NULL, 10);
                        const char* hash_p = t1 + 1;
                        size_t hlen = (size_t)(lend - hash_p);
                        upsert_role(rid, hash_p, hlen);
                    }
                }
            }
            p = nl ? (nl + 1) : end;
        }
        ReleaseSRWLockExclusive(&g_lock);
    }
    if (reply) reply(slot, (const uint8_t*)"ok", 2);
}

__declspec(dllexport) void ma_redraw(const uint8_t* arg, size_t len, SunbirdReply reply, void* slot) {
    (void)arg; (void)len;
    if (g_api.redraw) g_api.redraw(g_api.context);
    if (reply) reply(slot, (const uint8_t*)"ok", 2);
}

__declspec(dllexport) void ma_status(const uint8_t* arg, size_t len, SunbirdReply reply, void* slot) {
    (void)arg; (void)len;
    AcquireSRWLockShared(&g_lock);
    int en = g_cfg_enabled;
    int ri = g_cfg_role_icons;
    int dri = g_cfg_default_role_icon;
    uint64_t gid = g_cur_guild_id;
    uint32_t cu = g_cnt_users, cg = g_cnt_gusers, cr = g_cnt_roles;
    ReleaseSRWLockShared(&g_lock);

    char out[256];
    snprintf(out, sizeof(out),
             "v1.0.1 hook=%d en=%d ri=%d dri=%d | guild=%llu cache=u:%u/g:%u/r:%u | hits=u:%lld/r:%lld att=u:%lld/r:%lld calls=%lld",
             g_orig_attach_mention_icons != NULL,
             en, ri, dri,
             (unsigned long long)gid,
             cu, cg, cr,
             (long long)InterlockedCompareExchange64(&g_stat_user_hits, 0, 0),
             (long long)InterlockedCompareExchange64(&g_stat_role_hits, 0, 0),
             (long long)InterlockedCompareExchange64(&g_stat_attached_user, 0, 0),
             (long long)InterlockedCompareExchange64(&g_stat_attached_role, 0, 0),
             (long long)InterlockedCompareExchange64(&g_stat_calls, 0, 0));
    if (reply) reply(slot, (const uint8_t*)out, strlen(out));
}
