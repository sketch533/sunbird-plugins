#ifndef SB_SCAN_H
#define SB_SCAN_H

#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef SUNBIRD_API_DEFINED
#define SUNBIRD_API_DEFINED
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
#endif

typedef struct SbSection {
    char name[9];
    uint32_t va;
    uint32_t vsize;
    uint32_t raw_ptr;
    uint32_t raw_size;
} SbSection;

typedef struct SbModule {
    const uint8_t* base;
    bool is_file;
    size_t file_size;
    uint64_t image_base;
    uint32_t size_of_image;
    uint32_t timestamp;
    uint32_t first_sec_va;
    SbSection text;
    SbSection rdata;
    SbSection pdata;
    SbSection secs[32];
    int nsecs;
    uint32_t pdata_count;
} SbModule;

typedef struct SbXref {
    uint32_t site_rva;
    uint32_t target_rva;
    uint32_t fn_beg;
    uint32_t fn_end;
} SbXref;

typedef struct SbCall {
    uint32_t site_rva;
    uint32_t target_rva;
} SbCall;

typedef struct SbLocators {
    char* buf;
    size_t len;
    uint64_t saved_base;
    size_t res_s;
    size_t res_e;
} SbLocators;

static inline bool sb_sec_has(const SbSection* s) {
    return s && s->va != 0 && s->vsize != 0;
}

static inline uint32_t sb_sec_scan_size(const SbModule* m, const SbSection* s) {
    if (!m || !s) return 0;
    if (!m->is_file) return s->vsize;
    return (s->vsize < s->raw_size) ? s->vsize : s->raw_size;
}

static inline const uint8_t* sb_rva_ptr(const SbModule* m, uint32_t rva, size_t need) {
    if (!m || !m->base) return NULL;
    if ((uint64_t)rva + (uint64_t)need > (uint64_t)m->size_of_image) return NULL;
    if (!m->is_file) {
        return m->base + rva;
    }
    for (int i = 0; i < m->nsecs; i++) {
        const SbSection* s = &m->secs[i];
        uint32_t span = (s->vsize > s->raw_size) ? s->vsize : s->raw_size;
        if (rva >= s->va && rva < s->va + span) {
            uint32_t off = rva - s->va;
            if ((uint64_t)off + (uint64_t)need > (uint64_t)s->raw_size) return NULL;
            uint64_t foff = (uint64_t)s->raw_ptr + (uint64_t)off;
            if (foff + (uint64_t)need > (uint64_t)m->file_size) return NULL;
            return m->base + foff;
        }
    }
    if ((uint64_t)rva + (uint64_t)need <= (uint64_t)m->file_size && rva < m->first_sec_va) {
        return m->base + rva;
    }
    return NULL;
}

static inline bool sb_in_sec(const SbModule* m, const SbSection* s, uint32_t rva) {
    uint32_t sz = sb_sec_scan_size(m, s);
    return sz > 0 && rva >= s->va && rva < s->va + sz;
}

static inline bool sb_in_text(const SbModule* m, uint32_t rva) {
    return sb_in_sec(m, &m->text, rva);
}

static inline bool sb_in_rdata(const SbModule* m, uint32_t rva) {
    return sb_in_sec(m, &m->rdata, rva);
}

static inline bool sb_read_u8(const SbModule* m, uint32_t rva, uint8_t* out) {
    const uint8_t* p = sb_rva_ptr(m, rva, 1);
    if (!p) return false;
    *out = *p;
    return true;
}

static inline bool sb_read_u32(const SbModule* m, uint32_t rva, uint32_t* out) {
    const uint8_t* p = sb_rva_ptr(m, rva, 4);
    if (!p) return false;
    memcpy(out, p, 4);
    return true;
}

static inline bool sb_read_i32(const SbModule* m, uint32_t rva, int32_t* out) {
    const uint8_t* p = sb_rva_ptr(m, rva, 4);
    if (!p) return false;
    memcpy(out, p, 4);
    return true;
}

static inline bool sb_read_u64(const SbModule* m, uint32_t rva, uint64_t* out) {
    const uint8_t* p = sb_rva_ptr(m, rva, 8);
    if (!p) return false;
    memcpy(out, p, 8);
    return true;
}

static inline uint32_t sb_calc_pdata_count(const SbModule* m) {
    uint32_t max_entries = sb_sec_scan_size(m, &m->pdata) / 12u;
    if (max_entries == 0) return 0;
    const uint8_t* tab = sb_rva_ptr(m, m->pdata.va, (size_t)max_entries * 12u);
    if (!tab) return 0;
    uint32_t count = 0;
    uint32_t prev_beg = 0;
    for (uint32_t i = 0; i < max_entries; i++) {
        uint32_t beg = 0, end = 0;
        memcpy(&beg, tab + (size_t)i * 12u, 4);
        memcpy(&end, tab + (size_t)i * 12u + 4u, 4);
        if (beg == 0 || end <= beg) break;
        if (count > 0 && beg < prev_beg) break;
        prev_beg = beg;
        count++;
    }
    return count;
}

static inline bool sb_parse_pe64(const uint8_t* base, bool is_file, size_t file_size, SbModule* out) {
    memset(out, 0, sizeof(*out));
    out->base = base;
    out->is_file = is_file;
    out->file_size = file_size;
    if (!base) return false;
    if (is_file && file_size < 0x100) return false;

    IMAGE_DOS_HEADER dos;
    memcpy(&dos, base, sizeof(dos));
    if (dos.e_magic != IMAGE_DOS_SIGNATURE) return false;
    if (dos.e_lfanew <= 0) return false;
    size_t nt_off = (size_t)dos.e_lfanew;
    if (is_file && nt_off + sizeof(IMAGE_NT_HEADERS64) > file_size) return false;

    IMAGE_NT_HEADERS64 nt;
    memcpy(&nt, base + nt_off, sizeof(nt));
    if (nt.Signature != IMAGE_NT_SIGNATURE) return false;
    if (nt.OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC) return false;

    out->image_base = (uint64_t)nt.OptionalHeader.ImageBase;
    out->size_of_image = (uint32_t)nt.OptionalHeader.SizeOfImage;
    out->timestamp = (uint32_t)nt.FileHeader.TimeDateStamp;

    int nsecs = (int)nt.FileHeader.NumberOfSections;
    if (nsecs <= 0) return false;
    if (nsecs > 32) nsecs = 32;
    size_t sec_off = nt_off + offsetof(IMAGE_NT_HEADERS64, OptionalHeader) + (size_t)nt.FileHeader.SizeOfOptionalHeader;
    if (is_file && sec_off + (size_t)nsecs * sizeof(IMAGE_SECTION_HEADER) > file_size) return false;

    for (int i = 0; i < nsecs; i++) {
        IMAGE_SECTION_HEADER sh;
        memcpy(&sh, base + sec_off + (size_t)i * sizeof(sh), sizeof(sh));
        SbSection* ds = &out->secs[i];
        memcpy(ds->name, sh.Name, 8);
        ds->name[8] = '\0';
        ds->va = (uint32_t)sh.VirtualAddress;
        ds->vsize = (uint32_t)sh.Misc.VirtualSize;
        ds->raw_ptr = (uint32_t)sh.PointerToRawData;
        ds->raw_size = (uint32_t)sh.SizeOfRawData;
        if (i == 0) out->first_sec_va = ds->va;
        if (strcmp(ds->name, ".text") == 0) {
            if (ds->vsize > out->text.vsize) out->text = *ds;
        } else if (strcmp(ds->name, ".rdata") == 0) {
            if (ds->vsize > out->rdata.vsize) out->rdata = *ds;
        } else if (strcmp(ds->name, ".pdata") == 0) {
            if (ds->vsize > out->pdata.vsize) out->pdata = *ds;
        }
    }
    if (nt.OptionalHeader.NumberOfRvaAndSizes > IMAGE_DIRECTORY_ENTRY_EXCEPTION) {
        uint32_t exc_va = (uint32_t)nt.OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXCEPTION].VirtualAddress;
        if (exc_va != 0) {
            for (int i = 0; i < nsecs; i++) {
                if (out->secs[i].va == exc_va && out->secs[i].vsize != 0) {
                    out->pdata = out->secs[i];
                    break;
                }
            }
        }
    }
    out->nsecs = nsecs;
    out->pdata_count = sb_calc_pdata_count(out);
    return sb_sec_has(&out->text) && sb_sec_has(&out->rdata);
}

static inline bool sb_mod_from_hmodule(HMODULE hm, SbModule* out) {
    if (!hm) return false;
    return sb_parse_pe64((const uint8_t*)hm, false, 0, out);
}

static inline bool sb_mod_from_file(const char* path_utf8, SbModule* out) {
    memset(out, 0, sizeof(*out));
    if (!path_utf8 || !path_utf8[0]) return false;
    wchar_t path_w[2048];
    if (MultiByteToWideChar(CP_UTF8, 0, path_utf8, -1, path_w, 2048) <= 0) return false;
    HANDLE hf = CreateFileW(path_w, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                            NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (hf == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER fsz;
    if (!GetFileSizeEx(hf, &fsz) || fsz.QuadPart <= 0 || fsz.QuadPart > 0x7FFFFFFFLL) {
        CloseHandle(hf);
        return false;
    }
    size_t total = (size_t)fsz.QuadPart;
    uint8_t* buf = (uint8_t*)malloc(total);
    if (!buf) {
        CloseHandle(hf);
        return false;
    }
    size_t pos = 0;
    while (pos < total) {
        size_t chunk = total - pos;
        if (chunk > 0x10000000u) chunk = 0x10000000u;
        DWORD rd = 0;
        if (!ReadFile(hf, buf + pos, (DWORD)chunk, &rd, NULL) || rd == 0) {
            free(buf);
            CloseHandle(hf);
            return false;
        }
        pos += (size_t)rd;
    }
    CloseHandle(hf);
    if (!sb_parse_pe64(buf, true, total, out)) {
        free(buf);
        memset(out, 0, sizeof(*out));
        return false;
    }
    return true;
}

static inline void sb_mod_free(SbModule* m) {
    if (!m) return;
    if (m->is_file && m->base) {
        free((void*)m->base);
    }
    memset(m, 0, sizeof(*m));
}

static inline uint32_t sb_follow_jmp(const SbModule* m, uint32_t rva) {
    uint32_t cur = rva;
    for (int hop = 0; hop < 4; hop++) {
        uint8_t op = 0;
        if (!sb_in_text(m, cur) || !sb_read_u8(m, cur, &op)) break;
        if (op != 0xE9) break;
        int32_t rel = 0;
        if (!sb_read_i32(m, cur + 1u, &rel)) break;
        uint32_t next = (uint32_t)((int64_t)cur + 5LL + (int64_t)rel);
        if (!sb_in_text(m, next)) break;
        cur = next;
    }
    return cur;
}

static inline bool sb_find_func(const SbModule* m, uint32_t rva, uint32_t* fn_beg, uint32_t* fn_end) {
    if (!m || m->pdata_count == 0) return false;
    const uint8_t* tab = sb_rva_ptr(m, m->pdata.va, (size_t)m->pdata_count * 12u);
    if (!tab) return false;
    uint32_t lo = 0, hi = m->pdata_count;
    while (lo < hi) {
        uint32_t mid = lo + (hi - lo) / 2u;
        uint32_t beg = 0, end = 0;
        memcpy(&beg, tab + (size_t)mid * 12u, 4);
        memcpy(&end, tab + (size_t)mid * 12u + 4u, 4);
        if (rva < beg) {
            hi = mid;
        } else if (rva >= end) {
            lo = mid + 1u;
        } else {
            if (fn_beg) *fn_beg = beg;
            if (fn_end) *fn_end = end;
            return true;
        }
    }
    return false;
}

static inline bool sb_read_vtable_rva(const SbModule* m, uint32_t vt_rva, int slot, uint32_t* out_rva) {
    if (!m || slot < 0 || !out_rva) return false;
    uint64_t q = 0;
    if (!sb_read_u64(m, vt_rva + (uint32_t)slot * 8u, &q)) return false;
    uint64_t reloc_base = m->is_file ? m->image_base : (uint64_t)(uintptr_t)m->base;
    if (q < reloc_base) return false;
    uint64_t rva = q - reloc_base;
    if (rva == 0 || rva >= (uint64_t)m->size_of_image) return false;
    *out_rva = (uint32_t)rva;
    return true;
}

static inline size_t sb_find_bytes_in_sec(const SbModule* m, const SbSection* sec,
                                          const uint8_t* needle, size_t nlen,
                                          uint32_t* out_rvas, size_t max_out) {
    if (!m || !sec || !needle || nlen == 0 || !out_rvas || max_out == 0) return 0;
    uint32_t sz = sb_sec_scan_size(m, sec);
    if (sz < nlen) return 0;
    const uint8_t* base = sb_rva_ptr(m, sec->va, sz);
    if (!base) return 0;
    size_t found = 0;
    const uint8_t* p = base;
    const uint8_t* end = base + sz - nlen + 1u;
    uint8_t first = needle[0];
    while (p < end && found < max_out) {
        const uint8_t* hit = (const uint8_t*)memchr(p, first, (size_t)(end - p));
        if (!hit) break;
        if (nlen == 1 || memcmp(hit, needle, nlen) == 0) {
            out_rvas[found++] = sec->va + (uint32_t)(hit - base);
        }
        p = hit + 1u;
    }
    return found;
}

static inline size_t sb_find_str_rdata(const SbModule* m, const char* s, uint32_t* out_rvas, size_t max_out) {
    if (!s) return 0;
    return sb_find_bytes_in_sec(m, &m->rdata, (const uint8_t*)s, strlen(s), out_rvas, max_out);
}

static inline size_t sb_find_lea_xrefs(const SbModule* m, const uint32_t* targets, size_t ntargets,
                                       SbXref* out, size_t max_out) {
    if (!m || !targets || ntargets == 0 || !out || max_out == 0) return 0;
    uint32_t sz = sb_sec_scan_size(m, &m->text);
    if (sz < 7u) return 0;
    const uint8_t* base = sb_rva_ptr(m, m->text.va, sz);
    if (!base) return 0;

    uint32_t min_t = targets[0], max_t = targets[0];
    for (size_t i = 1; i < ntargets; i++) {
        if (targets[i] < min_t) min_t = targets[i];
        if (targets[i] > max_t) max_t = targets[i];
    }

    size_t found = 0;
    const uint8_t* p = base + 1u;
    const uint8_t* end = base + sz - 5u;
    while (p < end && found < max_out) {
        const uint8_t* hit = (const uint8_t*)memchr(p, 0x8D, (size_t)(end - p));
        if (!hit) break;
        uint8_t rex = hit[-1];
        if ((rex == 0x48 || rex == 0x4C) && (hit[1] & 0xC7) == 0x05) {
            int32_t disp = 0;
            memcpy(&disp, hit + 2, 4);
            uint32_t site = m->text.va + (uint32_t)(hit - 1u - base);
            int64_t tgt64 = (int64_t)site + 7LL + (int64_t)disp;
            if (tgt64 >= (int64_t)min_t && tgt64 <= (int64_t)max_t) {
                uint32_t tgt = (uint32_t)tgt64;
                for (size_t i = 0; i < ntargets; i++) {
                    if (targets[i] == tgt) {
                        SbXref x;
                        x.site_rva = site;
                        x.target_rva = tgt;
                        x.fn_beg = 0;
                        x.fn_end = 0;
                        sb_find_func(m, site, &x.fn_beg, &x.fn_end);
                        out[found++] = x;
                        break;
                    }
                }
            }
        }
        p = hit + 1u;
    }
    return found;
}

static inline size_t sb_find_call_xrefs(const SbModule* m, const uint32_t* targets, size_t ntargets,
                                        SbXref* out, size_t max_out) {
    if (!m || !targets || ntargets == 0 || !out || max_out == 0) return 0;
    uint32_t sz = sb_sec_scan_size(m, &m->text);
    if (sz < 5u) return 0;
    const uint8_t* base = sb_rva_ptr(m, m->text.va, sz);
    if (!base) return 0;

    uint32_t min_t = targets[0], max_t = targets[0];
    for (size_t i = 1; i < ntargets; i++) {
        if (targets[i] < min_t) min_t = targets[i];
        if (targets[i] > max_t) max_t = targets[i];
    }

    size_t found = 0;
    const uint8_t* p = base;
    const uint8_t* end = base + sz - 4u;
    while (p < end && found < max_out) {
        const uint8_t* hit = (const uint8_t*)memchr(p, 0xE8, (size_t)(end - p));
        if (!hit) break;
        int32_t rel = 0;
        memcpy(&rel, hit + 1, 4);
        uint32_t site = m->text.va + (uint32_t)(hit - base);
        int64_t tgt64 = (int64_t)site + 5LL + (int64_t)rel;
        if (tgt64 >= (int64_t)min_t && tgt64 <= (int64_t)max_t) {
            uint32_t tgt = (uint32_t)tgt64;
            for (size_t i = 0; i < ntargets; i++) {
                if (targets[i] == tgt) {
                    SbXref x;
                    x.site_rva = site;
                    x.target_rva = tgt;
                    x.fn_beg = 0;
                    x.fn_end = 0;
                    sb_find_func(m, site, &x.fn_beg, &x.fn_end);
                    out[found++] = x;
                    break;
                }
            }
        }
        p = hit + 1u;
    }
    return found;
}

static inline bool sb_find_pattern(const SbModule* m, uint32_t beg, uint32_t end,
                                   const uint8_t* pat, const uint8_t* mask, size_t len,
                                   uint32_t* out_rva) {
    if (!m || !pat || len == 0 || end <= beg || (size_t)(end - beg) < len) return false;
    uint32_t span = end - beg;
    const uint8_t* base = sb_rva_ptr(m, beg, span);
    if (!base) return false;
    size_t limit = (size_t)span - len + 1u;
    if (!mask) {
        const uint8_t* p = base;
        const uint8_t* stop = base + limit;
        while (p < stop) {
            const uint8_t* hit = (const uint8_t*)memchr(p, pat[0], (size_t)(stop - p));
            if (!hit) return false;
            if (len == 1 || memcmp(hit, pat, len) == 0) {
                if (out_rva) *out_rva = beg + (uint32_t)(hit - base);
                return true;
            }
            p = hit + 1u;
        }
        return false;
    }
    for (size_t i = 0; i < limit; i++) {
        bool match = true;
        for (size_t j = 0; j < len; j++) {
            if (mask[j] && base[i + j] != pat[j]) {
                match = false;
                break;
            }
        }
        if (match) {
            if (out_rva) *out_rva = beg + (uint32_t)i;
            return true;
        }
    }
    return false;
}

static inline bool sb_find_pattern_last(const SbModule* m, uint32_t beg, uint32_t end,
                                        const uint8_t* pat, const uint8_t* mask, size_t len,
                                        uint32_t* out_rva) {
    if (!m || !pat || len == 0 || end <= beg || (size_t)(end - beg) < len) return false;
    uint32_t span = end - beg;
    const uint8_t* base = sb_rva_ptr(m, beg, span);
    if (!base) return false;
    size_t limit = (size_t)span - len + 1u;
    for (size_t ri = limit; ri > 0; ri--) {
        size_t i = ri - 1u;
        bool match = true;
        if (!mask) {
            if (base[i] != pat[0] || (len > 1 && memcmp(base + i, pat, len) != 0)) match = false;
        } else {
            for (size_t j = 0; j < len; j++) {
                if (mask[j] && base[i + j] != pat[j]) {
                    match = false;
                    break;
                }
            }
        }
        if (match) {
            if (out_rva) *out_rva = beg + (uint32_t)i;
            return true;
        }
    }
    return false;
}

static inline size_t sb_list_calls(const SbModule* m, uint32_t beg, uint32_t end,
                                   SbCall* out, size_t max_out, bool unique_targets) {
    if (!m || !out || max_out == 0 || end <= beg || (end - beg) < 5u) return 0;
    uint32_t span = end - beg;
    const uint8_t* base = sb_rva_ptr(m, beg, span);
    if (!base) return 0;
    size_t found = 0;
    for (uint32_t i = 0; i + 5u <= span && found < max_out; i++) {
        if (base[i] != 0xE8) continue;
        int32_t rel = 0;
        memcpy(&rel, base + i + 1u, 4);
        uint32_t site = beg + i;
        int64_t tgt64 = (int64_t)site + 5LL + (int64_t)rel;
        if (tgt64 <= 0 || tgt64 >= (int64_t)m->size_of_image) continue;
        uint32_t tgt = (uint32_t)tgt64;
        if (!sb_in_text(m, tgt)) continue;
        if (unique_targets) {
            bool dup = false;
            for (size_t k = 0; k < found; k++) {
                if (out[k].target_rva == tgt) { dup = true; break; }
            }
            if (dup) continue;
        }
        out[found].site_rva = site;
        out[found].target_rva = tgt;
        found++;
    }
    return found;
}

static inline bool sb_fn_calls(const SbModule* m, uint32_t beg, uint32_t end, uint32_t target_rva) {
    if (!m || end <= beg || (end - beg) < 5u || target_rva == 0) return false;
    uint32_t span = end - beg;
    const uint8_t* base = sb_rva_ptr(m, beg, span);
    if (!base) return false;
    const uint8_t* p = base;
    const uint8_t* stop = base + span - 4u;
    while (p < stop) {
        const uint8_t* hit = (const uint8_t*)memchr(p, 0xE8, (size_t)(stop - p));
        if (!hit) break;
        int32_t rel = 0;
        memcpy(&rel, hit + 1, 4);
        uint32_t site = beg + (uint32_t)(hit - base);
        int64_t tgt64 = (int64_t)site + 5LL + (int64_t)rel;
        if (tgt64 > 0 && tgt64 < (int64_t)m->size_of_image) {
            uint32_t tgt = (uint32_t)tgt64;
            if (tgt == target_rva) return true;
            if (sb_in_text(m, tgt) && sb_follow_jmp(m, tgt) == target_rva) return true;
        }
        p = hit + 1u;
    }
    return false;
}

static inline size_t sb_json_skip_ws(const char* s, size_t p, size_t end) {
    while (p < end && (s[p] == ' ' || s[p] == '\t' || s[p] == '\r' || s[p] == '\n')) p++;
    return p;
}

static inline size_t sb_json_skip_str(const char* s, size_t p, size_t end) {
    if (p >= end || s[p] != '"') return p;
    p++;
    while (p < end) {
        if (s[p] == '\\' && p + 1u < end) { p += 2u; continue; }
        if (s[p] == '"') return p + 1u;
        p++;
    }
    return end;
}

static inline size_t sb_json_skip_value(const char* s, size_t p, size_t end) {
    p = sb_json_skip_ws(s, p, end);
    if (p >= end) return end;
    if (s[p] == '"') return sb_json_skip_str(s, p, end);
    if (s[p] == '{' || s[p] == '[') {
        int d = 0;
        while (p < end) {
            if (s[p] == '"') { p = sb_json_skip_str(s, p, end); continue; }
            if (s[p] == '{' || s[p] == '[') d++;
            else if (s[p] == '}' || s[p] == ']') { d--; if (d == 0) return p + 1u; }
            p++;
        }
        return end;
    }
    while (p < end && s[p] != ',' && s[p] != '}' && s[p] != ']' &&
           s[p] != ' ' && s[p] != '\r' && s[p] != '\n' && s[p] != '\t') p++;
    return p;
}

static inline bool sb_json_find_field(const char* s, size_t obj_s, size_t obj_e,
                                      const char* key, size_t* vs, size_t* ve) {
    if (!s || !key || !vs || !ve) return false;
    size_t klen = strlen(key);
    size_t p = sb_json_skip_ws(s, obj_s, obj_e);
    if (p >= obj_e || s[p] != '{') return false;
    p++;
    while (p < obj_e) {
        p = sb_json_skip_ws(s, p, obj_e);
        if (p >= obj_e || s[p] == '}') return false;
        if (s[p] == ',') { p++; continue; }
        if (s[p] != '"') return false;
        size_t ks = p + 1u;
        size_t ke_q = sb_json_skip_str(s, p, obj_e);
        if (ke_q <= ks) return false;
        size_t ke = ke_q - 1u;
        p = sb_json_skip_ws(s, ke_q, obj_e);
        if (p >= obj_e || s[p] != ':') return false;
        p = sb_json_skip_ws(s, p + 1u, obj_e);
        size_t val_s = p;
        size_t val_e = sb_json_skip_value(s, p, obj_e);
        if (ke - ks == klen && memcmp(s + ks, key, klen) == 0) {
            *vs = val_s;
            *ve = val_e;
            return true;
        }
        p = val_e;
    }
    return false;
}

static inline bool sb_json_get_u64(const char* s, size_t os, size_t oe, const char* key, uint64_t* out) {
    size_t vs = 0, ve = 0;
    if (!sb_json_find_field(s, os, oe, key, &vs, &ve)) return false;
    if (vs >= ve || s[vs] < '0' || s[vs] > '9') return false;
    char tmp[32];
    size_t n = ve - vs;
    if (n >= sizeof(tmp)) return false;
    memcpy(tmp, s + vs, n);
    tmp[n] = '\0';
    *out = strtoull(tmp, NULL, 10);
    return true;
}

static inline bool sb_json_get_u64_arr(const char* s, size_t os, size_t oe, const char* key,
                                       size_t* out, int count) {
    size_t vs = 0, ve = 0;
    if (!sb_json_find_field(s, os, oe, key, &vs, &ve)) return false;
    if (vs >= ve || s[vs] != '[') return false;
    size_t p = vs + 1u;
    for (int i = 0; i < count; i++) {
        p = sb_json_skip_ws(s, p, ve);
        if (p >= ve || s[p] < '0' || s[p] > '9') return false;
        char* ep = NULL;
        out[i] = (size_t)strtoull(s + p, &ep, 10);
        p = (size_t)(ep - s);
        p = sb_json_skip_ws(s, p, ve);
        if (i + 1 < count) {
            if (p >= ve || s[p] != ',') return false;
            p++;
        }
    }
    return true;
}

typedef struct SbCacheSlot {
    char* buf;
    size_t cap;
    size_t len;
} SbCacheSlot;

static inline void sb_cache_reply_cb(void* slot, const uint8_t* bytes, size_t len) {
    SbCacheSlot* s = (SbCacheSlot*)slot;
    if (!s || !s->buf || s->cap == 0) return;
    size_t n = (len < s->cap - 1u) ? len : (s->cap - 1u);
    if (bytes && n > 0) memcpy(s->buf, bytes, n);
    s->buf[n] = '\0';
    s->len = n;
}

static inline bool sb_cache_get(const SunbirdApi* api, const char* name,
                                char* out_buf, size_t out_cap, size_t* out_len) {
    if (!api || !api->cached || !name || !out_buf || out_cap < 2u) return false;
    out_buf[0] = '\0';
    SbCacheSlot slot;
    slot.buf = out_buf;
    slot.cap = out_cap;
    slot.len = 0;
    if (api->cached(api->context, (const uint8_t*)name, strlen(name), sb_cache_reply_cb, &slot) != 0) {
        return false;
    }
    if (slot.len == 0) return false;
    if (out_len) *out_len = slot.len;
    return true;
}

static inline bool sb_cache_put(const SunbirdApi* api, const char* name, const char* json) {
    if (!api || !api->cache || !name || !json) return false;
    return api->cache(api->context, (const uint8_t*)name, strlen(name),
                      (const uint8_t*)json, strlen(json)) == 0;
}

static inline bool sb_loc_load_file(const char* path_utf8, SbLocators* out) {
    memset(out, 0, sizeof(*out));
    if (!path_utf8 || !path_utf8[0]) return false;
    wchar_t path_w[2100];
    if (MultiByteToWideChar(CP_UTF8, 0, path_utf8, -1, path_w, 2100) <= 0) return false;
    HANDLE hf = CreateFileW(path_w, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                            NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (hf == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER fsz;
    if (!GetFileSizeEx(hf, &fsz) || fsz.QuadPart <= 0 || fsz.QuadPart > 8 * 1024 * 1024) {
        CloseHandle(hf);
        return false;
    }
    size_t len = (size_t)fsz.QuadPart;
    char* buf = (char*)malloc(len + 1u);
    if (!buf) {
        CloseHandle(hf);
        return false;
    }
    DWORD rd = 0;
    bool ok = ReadFile(hf, buf, (DWORD)len, &rd, NULL) && rd == len;
    CloseHandle(hf);
    if (!ok) {
        free(buf);
        return false;
    }
    buf[len] = '\0';

    uint64_t saved_base = 0;
    if (!sb_json_get_u64(buf, 0, len, "base", &saved_base) || saved_base == 0) {
        free(buf);
        return false;
    }
    size_t res_s = 0, res_e = len;
    if (!sb_json_find_field(buf, 0, len, "results", &res_s, &res_e)) {
        res_s = 0;
        res_e = len;
    }
    out->buf = buf;
    out->len = len;
    out->saved_base = saved_base;
    out->res_s = res_s;
    out->res_e = res_e;
    return true;
}

static inline bool sb_loc_load_api(const SunbirdApi* api, SbLocators* out) {
    memset(out, 0, sizeof(*out));
    if (!api || !api->query) return false;
    char home[2048];
    home[0] = '\0';
    SbCacheSlot slot;
    slot.buf = home;
    slot.cap = sizeof(home);
    slot.len = 0;
    if (api->query(api->context, (const uint8_t*)"home", 4, sb_cache_reply_cb, &slot) != 0 || slot.len == 0) {
        return false;
    }
    char path_utf8[2100];
    snprintf(path_utf8, sizeof(path_utf8), "%s\\locators.json", home);
    return sb_loc_load_file(path_utf8, out);
}

static inline void sb_loc_free(SbLocators* loc) {
    if (!loc) return;
    if (loc->buf) free(loc->buf);
    memset(loc, 0, sizeof(*loc));
}

static inline bool sb_loc_get_ok(const SbLocators* loc, const char* entry_key, size_t* ok_s, size_t* ok_e) {
    if (!loc || !loc->buf || !entry_key || !ok_s || !ok_e) return false;
    size_t s1 = 0, e1 = 0;
    if (!sb_json_find_field(loc->buf, loc->res_s, loc->res_e, entry_key, &s1, &e1)) return false;
    return sb_json_find_field(loc->buf, s1, e1, "Ok", ok_s, ok_e);
}

static inline bool sb_loc_get_rva(const SbLocators* loc, const SbModule* mod,
                                  const char* entry_key, const char* field_key, uint32_t* out_rva) {
    if (!loc || !mod || !entry_key || !field_key || !out_rva) return false;
    size_t ok_s = 0, ok_e = 0;
    if (!sb_loc_get_ok(loc, entry_key, &ok_s, &ok_e)) return false;
    uint64_t val = 0;
    if (!sb_json_get_u64(loc->buf, ok_s, ok_e, field_key, &val)) return false;
    if (val < loc->saved_base) return false;
    uint64_t rva = (val - loc->saved_base) + (uint64_t)mod->first_sec_va;
    if (rva == 0 || rva >= (uint64_t)mod->size_of_image) return false;
    *out_rva = (uint32_t)rva;
    return true;
}

#endif
