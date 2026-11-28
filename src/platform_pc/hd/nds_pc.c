/*
 * nds_pc.c - DS cartridge file system, NARC and LZ10/LZ11 (see nds_pc.h).
 * Formats: header 0x40 FNT offset/size, 0x48 FAT offset/size; FAT = pairs of
 * (start, end); FNT = directory table then name lists (GBATEK "DS Cartridge
 * NitroROM and NitroARC File Systems").
 */
#include "nds_pc.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
#include <windows.h>
#else
#include <dirent.h>
#endif

static uint16_t rd16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }
static uint32_t rd32(const uint8_t *p) { return (uint32_t)(p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24); }

static bool code_in(const char *code, const char *codes) {
    if (codes == NULL) {
        return true;
    }
    for (const char *p = codes; *p;) {
        size_t n = strcspn(p, ",");
        if (n > 0 && n <= 4 && strncmp(p, code, n) == 0) {
            return true;
        }
        p += n;
        if (*p == ',') p++;
    }
    return false;
}

bool pc_nds_open(PcNdsRom *rom, const char *path, const char *codes) {
    memset(rom, 0, sizeof *rom);
    FILE *f = fopen(path, "rb");
    if (f == NULL) {
        return false;
    }
    uint8_t h[0x50];
    if (fread(h, 1, sizeof h, f) != sizeof h) {
        fclose(f);
        return false;
    }
    memcpy(rom->code, h + 0x0C, 4);
    rom->code[4] = '\0';
    rom->fnt = rd32(h + 0x40);
    rom->fnt_size = rd32(h + 0x44);
    rom->fat = rd32(h + 0x48);
    rom->fat_size = rd32(h + 0x4C);
    /* A plausible DS header: unit code 0..3 at 0x12, tables inside 1 GiB. */
    if (h[0x12] > 3 || rom->fnt == 0 || rom->fat == 0 || rom->fnt_size > (16u << 20) ||
        rom->fat_size > (16u << 20) || !code_in(rom->code, codes)) {
        fclose(f);
        return false;
    }
    rom->f = f;
    return true;
}

void pc_nds_close(PcNdsRom *rom) {
    if (rom->f) {
        fclose((FILE *)rom->f);
    }
    rom->f = NULL;
}

static uint8_t *read_at(FILE *f, uint32_t off, uint32_t len) {
    uint8_t *p = malloc(len ? len : 1);
    if (p == NULL) {
        return NULL;
    }
    if (fseek(f, (long)off, SEEK_SET) != 0 || fread(p, 1, len, f) != len) {
        free(p);
        return NULL;
    }
    return p;
}

/* File id of path in the FNT, or -1. */
static int lookup(const uint8_t *fnt, uint32_t fnt_size, const char *path) {
    uint32_t dir = 0;   /* directory index (id 0xF000 + dir) */
    const char *p = path;
    for (;;) {
        size_t seg = strcspn(p, "/");
        bool last = p[seg] == '\0';
        if ((dir + 1) * 8 > fnt_size) return -1;
        uint32_t sub = rd32(fnt + dir * 8);
        int fid = rd16(fnt + dir * 8 + 4);
        uint32_t q = sub;
        bool found = false;
        while (q < fnt_size) {
            uint8_t l = fnt[q++];
            if (l == 0) break;
            size_t n = l & 0x7F;
            bool isdir = (l & 0x80) != 0;
            if (q + n > fnt_size) return -1;
            bool match = n == seg && memcmp(fnt + q, p, n) == 0;
            q += (uint32_t)n;
            if (isdir) {
                uint16_t id = rd16(fnt + q);
                q += 2;
                if (match && !last) {
                    dir = id & 0xFFF;
                    found = true;
                    break;
                }
            } else {
                if (match && last) return fid;
                fid++;
            }
        }
        if (!found) return -1;
        p += seg + 1;
    }
}

uint8_t *pc_nds_read(PcNdsRom *rom, const char *path, size_t *len) {
    FILE *f = (FILE *)rom->f;
    uint8_t *fnt = read_at(f, rom->fnt, rom->fnt_size);
    if (fnt == NULL) return NULL;
    int id = lookup(fnt, rom->fnt_size, path);
    free(fnt);
    if (id < 0 || (uint32_t)(id + 1) * 8 > rom->fat_size) return NULL;
    uint8_t e[8];
    if (fseek(f, (long)(rom->fat + (uint32_t)id * 8), SEEK_SET) != 0 || fread(e, 1, 8, f) != 8) return NULL;
    uint32_t a = rd32(e), b = rd32(e + 4);
    if (b < a || b - a > (256u << 20)) return NULL;
    *len = b - a;
    return read_at(f, a, b - a);
}

static bool is_nds_name(const char *n) {
    size_t l = strlen(n);
    return l > 4 && (strcmp(n + l - 4, ".nds") == 0 || strcmp(n + l - 4, ".NDS") == 0);
}

bool pc_nds_find_in_dir(const char *dir, const char *codes, char *path, size_t n) {
    PcNdsRom rom;
#if defined(_WIN32)
    char pattern[1100];
    snprintf(pattern, sizeof pattern, "%s\\*.nds", dir);
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(pattern, &fd);
    if (h == INVALID_HANDLE_VALUE) return false;
    bool ok = false;
    do {
        snprintf(path, n, "%s\\%s", dir, fd.cFileName);
        if (is_nds_name(fd.cFileName) && pc_nds_open(&rom, path, codes)) {
            pc_nds_close(&rom);
            ok = true;
        }
    } while (!ok && FindNextFileA(h, &fd));
    FindClose(h);
    return ok;
#else
    DIR *d = opendir(dir);
    if (d == NULL) return false;
    bool ok = false;
    struct dirent *e;
    while (!ok && (e = readdir(d)) != NULL) {
        if (!is_nds_name(e->d_name)) continue;
        snprintf(path, n, "%s/%s", dir, e->d_name);
        if (pc_nds_open(&rom, path, codes)) {
            pc_nds_close(&rom);
            ok = true;
        }
    }
    closedir(d);
    return ok;
#endif
}

/* NARC: header (0x10, size at 0x0C) then BTAF (count at +8, pairs from +12),
 * BTNF, GMIF (data from +8). */
static bool narc_layout(const uint8_t *b, size_t len, uint32_t *btaf, uint32_t *gmif) {
    if (len < 0x10 || memcmp(b, "NARC", 4) != 0) return false;
    uint32_t o = rd16(b + 0x0C);
    if (o + 12 > len || memcmp(b + o, "BTAF", 4) != 0) return false;
    *btaf = o;
    o += rd32(b + o + 4);
    if (o + 8 > len || memcmp(b + o, "BTNF", 4) != 0) return false;
    o += rd32(b + o + 4);
    if (o + 8 > len || memcmp(b + o, "GMIF", 4) != 0) return false;
    *gmif = o + 8;
    return true;
}

int pc_narc_count(const uint8_t *narc, size_t len) {
    uint32_t btaf, gmif;
    if (!narc_layout(narc, len, &btaf, &gmif)) return -1;
    return rd16(narc + btaf + 8);
}

const uint8_t *pc_narc_member(const uint8_t *narc, size_t len, int i, size_t *mlen) {
    uint32_t btaf, gmif;
    *mlen = 0;
    if (!narc_layout(narc, len, &btaf, &gmif) || i < 0 || i >= rd16(narc + btaf + 8)) return NULL;
    uint32_t a = rd32(narc + btaf + 12 + (uint32_t)i * 8), e = rd32(narc + btaf + 16 + (uint32_t)i * 8);
    if (e < a || gmif + e > len) return NULL;
    *mlen = e - a;
    return narc + gmif + a;
}

uint8_t *pc_lz_decompress(const uint8_t *s, size_t len, size_t *out_len) {
    if (len < 4 || (s[0] != 0x10 && s[0] != 0x11)) {
        uint8_t *c = malloc(len ? len : 1);
        if (c) memcpy(c, s, len);
        *out_len = len;
        return c;
    }
    int type = s[0];
    size_t n = s[1] | s[2] << 8 | (size_t)s[3] << 16, p = 4, o = 0;
    uint8_t *out = malloc(n ? n : 1);
    if (out == NULL) return NULL;
    while (o < n && p < len) {
        uint8_t flags = s[p++];
        for (int k = 0; k < 8 && o < n; k++) {
            if (!(flags & (0x80 >> k))) {
                if (p >= len) goto bad;
                out[o++] = s[p++];
                continue;
            }
            size_t cnt, dist;
            if (type == 0x10) {
                if (p + 2 > len) goto bad;
                cnt = (size_t)(s[p] >> 4) + 3;
                dist = (size_t)(((s[p] & 0xF) << 8) | s[p + 1]) + 1;
                p += 2;
            } else {
                int ind = s[p] >> 4;
                if (ind == 0) {
                    if (p + 3 > len) goto bad;
                    cnt = (size_t)(((s[p] & 0xF) << 4) | (s[p + 1] >> 4)) + 0x11;
                    dist = (size_t)(((s[p + 1] & 0xF) << 8) | s[p + 2]) + 1;
                    p += 3;
                } else if (ind == 1) {
                    if (p + 4 > len) goto bad;
                    cnt = (size_t)(((s[p] & 0xF) << 12) | (s[p + 1] << 4) | (s[p + 2] >> 4)) + 0x111;
                    dist = (size_t)(((s[p + 2] & 0xF) << 8) | s[p + 3]) + 1;
                    p += 4;
                } else {
                    if (p + 2 > len) goto bad;
                    cnt = (size_t)ind + 1;
                    dist = (size_t)(((s[p] & 0xF) << 8) | s[p + 1]) + 1;
                    p += 2;
                }
            }
            if (dist > o) goto bad;
            for (size_t c = 0; c < cnt && o < n; c++, o++) out[o] = out[o - dist];
        }
    }
    if (o != n) goto bad;
    *out_len = n;
    return out;
bad:
    free(out);
    return NULL;
}
