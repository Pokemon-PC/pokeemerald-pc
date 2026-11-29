/*
 * hdpack_pc.c - HD packs: GBA tiles and sprites replaced by bigger pictures
 * ("modern" style). Format agreed with the modding platform (plateforme/,
 * docs/modding/15-packs-hd.md): the mod manager merges the active packs and
 * leaves ONE resolved index, read here:
 *
 *   <dir>/hd_index.tsv, dir = PEM_HD_DIR or [graphics] hd_dir (default
 *   "mods/hd" next to the game). One line per replacement, tab-separated:
 *     kind  hash  palette_hash  width  height  scale  file
 *   kind: tile (BG tile) or obj (whole sprite picture); hash: XXH64 (seed 0,
 *   16 lowercase hex digits) of the tile bytes as in VRAM (32 bytes 4bpp,
 *   64 bytes 8bpp) or of the sprite picture (tiles in 1D order); palette_hash:
 *   XXH64 of the 16 colours (32 bytes, BGR555 little endian, bit 15 = 0) or
 *   "*" for any palette; width/height: original size in GBA pixels; scale:
 *   1..8; file: PNG (RGBA), exactly width*scale x height*scale. '#' starts a
 *   comment; the first line for a key wins.
 *
 * Drawing: on the scaled frame (video_pc.c, 4x), each GBA pixel whose source
 * is a replaced tile or sprite (gpu_pc.c keeps the source of every pixel) is
 * redrawn from the HD picture; pixels under colour effects, affine sprites,
 * and transparent HD pixels keep the normal rendering.
 *
 * PEM_HD_DUMP=file: appends every (tile, palette) seen on screen, with the
 * raw tile bytes and colours, for building packs and tests:
 *   tile <TAB> hash <TAB> palette <TAB> 32 bytes hex <TAB> 16 colours (4 hex)
 *        (8bpp BG tiles: 64 bytes and the 256 BG colours; palette hash over 512 bytes)
 *   obj  <TAB> hash <TAB> palette <TAB> w <TAB> h <TAB> bytes hex (1D) <TAB> colours
 * (sprites: non-affine 4bpp ones, when they are the front pixel somewhere).
 * file names in the index: at most 199 bytes.
 */
#include "hdpack_pc.h"

#include "../gpu_pc.h"
#include "../hw_pc.h"
#include "../pc_hal.h"
#include "../platform_pc.h"

#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_STATIC
#define STBI_ONLY_PNG
#define STBI_NO_STDIO_WRITE
#include "../third_party/stb_image.h"

/* ------------------------------------------------------------------ XXH64 */

#define P1 0x9E3779B185EBCA87ull
#define P2 0xC2B2AE3D27D4EB4Full
#define P3 0x165667B19E3779F9ull
#define P4 0x85EBCA77C2B2AE63ull
#define P5 0x27D4EB2F165667C5ull

static inline uint64_t rotl(uint64_t x, int r) { return (x << r) | (x >> (64 - r)); }
static inline uint64_t rd64(const uint8_t *p) { uint64_t v; memcpy(&v, p, 8); return v; }   /* little endian hosts */
static inline uint32_t rd32le(const uint8_t *p) { uint32_t v; memcpy(&v, p, 4); return v; }
static inline uint64_t round1(uint64_t acc, uint64_t in) { return rotl(acc + in * P2, 31) * P1; }
static inline uint64_t merge(uint64_t acc, uint64_t v) { return (acc ^ round1(0, v)) * P1 + P4; }

uint64_t pc_xxh64(const void *data, size_t len, uint64_t seed) {
    const uint8_t *p = data, *end = p + len;
    uint64_t h;
    if (len >= 32) {
        uint64_t v1 = seed + P1 + P2, v2 = seed + P2, v3 = seed, v4 = seed - P1;
        const uint8_t *limit = end - 32;
        do {
            v1 = round1(v1, rd64(p)); p += 8;
            v2 = round1(v2, rd64(p)); p += 8;
            v3 = round1(v3, rd64(p)); p += 8;
            v4 = round1(v4, rd64(p)); p += 8;
        } while (p <= limit);
        h = rotl(v1, 1) + rotl(v2, 7) + rotl(v3, 12) + rotl(v4, 18);
        h = merge(h, v1);
        h = merge(h, v2);
        h = merge(h, v3);
        h = merge(h, v4);
    } else {
        h = seed + P5;
    }
    h += (uint64_t)len;
    while (p + 8 <= end) {
        h ^= round1(0, rd64(p));
        h = rotl(h, 27) * P1 + P4;
        p += 8;
    }
    if (p + 4 <= end) {
        h ^= (uint64_t)rd32le(p) * P1;
        h = rotl(h, 23) * P2 + P3;
        p += 4;
    }
    while (p < end) {
        h ^= (*p++) * P5;
        h = rotl(h, 11) * P1;
    }
    h ^= h >> 33;
    h *= P2;
    h ^= h >> 29;
    h *= P3;
    h ^= h >> 32;
    return h;
}

/* ------------------------------------------------------------------ index */

typedef struct {
    uint64_t hash, pal;      /* pal: 0 with any_pal = "*" */
    bool any_pal, obj;
    int w, h, scale;
    char file[200];
    uint32_t *rgba;          /* loaded on first use; NULL + failed = skip */
    bool failed;
} Entry;

static Entry *s_entries;
static int s_count;
static int *s_table;          /* open addressing on hash ^ pal, -1 = empty */
static int s_table_n;
static char s_dir[1024];
static bool s_on;
static FILE *s_dump;
static uint32_t s_frame;

static uint64_t key_of(uint64_t hash, uint64_t pal, bool any, bool obj) {
    return hash ^ (any ? 0x5bd1e9955bd1e995ull : pal * 0x9E3779B97F4A7C15ull) ^ (obj ? 0xA5A5A5A5A5A5A5A5ull : 0);
}

static const Entry *find(uint64_t hash, uint64_t pal, bool obj) {
    if (!s_table_n) return NULL;
    for (int pass = 0; pass < 2; pass++) {
        bool any = pass == 1;
        uint64_t k = key_of(hash, pal, any, obj);
        for (int i = (int)(k % (uint64_t)s_table_n);; i = (i + 1) % s_table_n) {
            int e = s_table[i];
            if (e < 0) break;
            const Entry *x = &s_entries[e];
            if (x->hash == hash && x->obj == obj && x->any_pal == any && (any || x->pal == pal)) return x;
        }
    }
    return NULL;
}

static bool load_index(void) {
    char path[1200];
    snprintf(path, sizeof path, "%s/hd_index.tsv", s_dir);
    FILE *f = fopen(path, "rb");
    if (f == NULL) return false;
    char line[512];
    int cap = 0;
    while (fgets(line, sizeof line, f)) {
        if (line[0] == '#' || line[0] == '\n' || line[0] == '\r') continue;
        char kind[16], hs[32], ps[32], file[256];
        int w, h, sc;
        if (sscanf(line, "%15s\t%31s\t%31s\t%d\t%d\t%d\t%255[^\t\r\n]", kind, hs, ps, &w, &h, &sc, file) != 7) {
            pc_warn("hd: bad line in %s: %s", path, line);
            continue;
        }
        bool obj = strcmp(kind, "obj") == 0;
        if (!obj && strcmp(kind, "tile") != 0) continue;   /* "pal" and future kinds: not yet */
        if (sc < 1 || sc > 8 || w <= 0 || h <= 0 || w > 64 || h > 64) continue;
        if (s_count == cap) {
            cap = cap ? cap * 2 : 256;
            s_entries = realloc(s_entries, sizeof *s_entries * (size_t)cap);
        }
        Entry *e = &s_entries[s_count];
        memset(e, 0, sizeof *e);
        e->hash = strtoull(hs, NULL, 16);
        e->any_pal = strcmp(ps, "*") == 0;
        e->pal = e->any_pal ? 0 : strtoull(ps, NULL, 16);
        e->obj = obj;
        e->w = w;
        e->h = h;
        e->scale = sc;
        snprintf(e->file, sizeof e->file, "%s", file);
        if (find(e->hash, e->pal, obj) && !e->any_pal) continue;   /* first line wins */
        s_count++;
        /* (re)build the table at 50% load */
        if (s_count * 2 > s_table_n) {
            free(s_table);
            s_table_n = s_count * 4 + 64;
            s_table = malloc(sizeof *s_table * (size_t)s_table_n);
            for (int i = 0; i < s_table_n; i++) s_table[i] = -1;
            for (int j = 0; j < s_count; j++) {
                uint64_t k = key_of(s_entries[j].hash, s_entries[j].pal, s_entries[j].any_pal, s_entries[j].obj);
                int i = (int)(k % (uint64_t)s_table_n);
                while (s_table[i] >= 0) i = (i + 1) % s_table_n;
                s_table[i] = j;
            }
        } else {
            uint64_t k = key_of(e->hash, e->pal, e->any_pal, obj);
            int i = (int)(k % (uint64_t)s_table_n);
            while (s_table[i] >= 0) i = (i + 1) % s_table_n;
            s_table[i] = s_count - 1;
        }
    }
    fclose(f);
    pc_log("hd: %d replacements in %s", s_count, path);
    return s_count > 0;
}

static const uint32_t *picture(Entry *e) {
    if (e->rgba || e->failed) return e->rgba;
    char path[1500];
    snprintf(path, sizeof path, "%s/%s", s_dir, e->file);
    int w, h, n;
    unsigned char *px = stbi_load(path, &w, &h, &n, 4);
    if (px == NULL || w != e->w * e->scale || h != e->h * e->scale) {
        pc_warn("hd: %s: %s (expected %dx%d)", path, px ? "wrong size" : "cannot read", e->w * e->scale,
                e->h * e->scale);
        stbi_image_free(px);
        e->failed = true;
        return NULL;
    }
    e->rgba = malloc((size_t)w * h * 4);
    for (int i = 0; i < w * h; i++) {   /* RGBA bytes -> 0xAARRGGBB */
        const unsigned char *q = px + i * 4;
        e->rgba[i] = (uint32_t)q[3] << 24 | (uint32_t)q[0] << 16 | (uint32_t)q[1] << 8 | q[2];
    }
    stbi_image_free(px);
    return e->rgba;
}

/* -------------------------------------------------------------- per frame */

static const uint8_t *const VRAM = (const uint8_t *)(uintptr_t)PC_VRAM_BASE;
static const uint16_t *const PALRAM = (const uint16_t *)(uintptr_t)PC_PLTT_BASE;
static const uint16_t *const OAM = (const uint16_t *)(uintptr_t)PC_OAM_BASE;

/* n colours (16, or 256 for 8bpp BG tiles) from PALRAM[first]. */
static uint64_t pal_hash_n(int first, int n) {
    uint16_t c[256];
    for (int i = 0; i < n; i++) c[i] = PALRAM[first + i] & 0x7FFF;
    return pc_xxh64(c, (size_t)n * 2, 0);
}
static uint64_t pal_hash(int first) { return pal_hash_n(first, 16); }

/* BG palettes, hashed once per frame: 16 banks of 16, and all 256. */
static uint32_t s_pal_frame;
static uint64_t s_bg_pal16[16], s_bg_pal256;
static void bg_pals(void);

/* Per-frame caches. */
typedef struct { uint32_t frame; uint32_t addr; int len; uint64_t hash; } TileHash;
static TileHash s_tile_cache[4096];
typedef struct { uint32_t frame; const Entry *e; bool none; } ObjCache;
static ObjCache s_obj_cache[128];

static uint64_t tile_hash(uint32_t addr, int len) {
    TileHash *t = &s_tile_cache[(addr / 32) & 4095];
    if (t->frame != s_frame || t->addr != addr || t->len != len) {
        t->frame = s_frame;
        t->addr = addr;
        t->len = len;
        t->hash = pc_xxh64(VRAM + addr, (size_t)len, 0);
    }
    return t->hash;
}

/* true the first time (hash, palette) is seen. */
static bool dump_first(uint64_t th, uint64_t ph) {
    enum { SEEN = 1 << 16 };
    static uint64_t seen[SEEN];
    static int used;
    uint64_t k = (th ^ (ph * 31)) | 1;
    unsigned i = (unsigned)(k % SEEN);
    while (seen[i] && seen[i] != k) i = (i + 1) % SEEN;
    if (seen[i] == k || used >= SEEN / 2) return false;   /* known, or enough */
    seen[i] = k;
    used++;
    return true;
}

static void bg_pals(void) {
    if (s_pal_frame == s_frame) return;
    s_pal_frame = s_frame;
    for (int b = 0; b < 16; b++) s_bg_pal16[b] = pal_hash(b * 16);
    s_bg_pal256 = pal_hash_n(0, 256);
}

/* 4bpp: 32 bytes and 16 colours; 8bpp: 64 bytes and 256 colours. */
static void dump_tile(uint64_t th, uint64_t ph, uint32_t addr, int pal_first, bool bpp8) {
    if (!dump_first(th, ph)) return;
    fprintf(s_dump, "tile\t%016llx\t%016llx\t", (unsigned long long)th, (unsigned long long)ph);
    for (int b = 0; b < (bpp8 ? 64 : 32); b++) fprintf(s_dump, "%02x", VRAM[addr + b]);
    fputc('\t', s_dump);
    for (int c = 0; c < (bpp8 ? 256 : 16); c++) fprintf(s_dump, "%04x", PALRAM[pal_first + c] & 0x7FFF);
    fputc('\n', s_dump);
}

static const uint8_t kObjSize[3][4][2] = {
    { { 8, 8 }, { 16, 16 }, { 32, 32 }, { 64, 64 } },
    { { 16, 8 }, { 32, 8 }, { 32, 16 }, { 64, 32 } },
    { { 8, 16 }, { 8, 32 }, { 16, 32 }, { 32, 64 } },
};

static const Entry *obj_entry(int n, int *w, int *h, bool *hf, bool *vf) {
    uint16_t a0 = OAM[n * 4], a1 = OAM[n * 4 + 1], a2 = OAM[n * 4 + 2];
    int shape = a0 >> 14, sz = a1 >> 14;
    if (shape == 3) return NULL;
    *w = kObjSize[shape][sz][0];
    *h = kObjSize[shape][sz][1];
    *hf = (a1 >> 12) & 1;
    *vf = (a1 >> 13) & 1;
    ObjCache *c = &s_obj_cache[n];
    if (c->frame == s_frame) return c->none ? NULL : c->e;
    c->frame = s_frame;
    c->none = true;
    /* Sprite picture in 1D tile order (2D mapping: rows of 32 tiles). */
    static uint8_t buf[64 * 64 / 2];
    bool map1d = (*(const uint16_t *)(uintptr_t)PC_IO_BASE >> 6) & 1;
    int tw = *w / 8, th = *h / 8, tile = a2 & 0x3FF, k = 0;
    for (int ty = 0; ty < th; ty++) {
        for (int tx = 0; tx < tw; tx++, k++) {
            int t = map1d ? tile + k : tile + ty * 32 + tx;
            memcpy(buf + k * 32, VRAM + 0x10000 + (uint32_t)(t & 0x3FF) * 32, 32);
        }
    }
    uint64_t hh = pc_xxh64(buf, (size_t)(tw * th * 32), 0);
    uint64_t ph = pal_hash(256 + (a2 >> 12) * 16);
    if (s_dump && dump_first(hh ^ 0x0B1ull, ph)) {
        /* obj <TAB> hash <TAB> palette <TAB> w <TAB> h <TAB> bytes (1D) <TAB> colours */
        fprintf(s_dump, "obj\t%016llx\t%016llx\t%d\t%d\t", (unsigned long long)hh, (unsigned long long)ph, *w, *h);
        for (int b = 0; b < tw * th * 32; b++) fprintf(s_dump, "%02x", buf[b]);
        fputc('\t', s_dump);
        for (int c2 = 0; c2 < 16; c2++) fprintf(s_dump, "%04x", PALRAM[256 + (a2 >> 12) * 16 + c2] & 0x7FFF);
        fputc('\n', s_dump);
    }
    const Entry *e = find(hh, ph, true);
    if (e && e->w == *w && e->h == *h) {
        c->e = e;
        c->none = false;
    }
    return c->none ? NULL : c->e;
}

static void hd_pass(const uint32_t *argb, int w, int h, uint32_t *out, int scale) {
    (void)argb;
    s_frame++;
    int stride;
    const uint32_t *src = pc_gpu_sources(&stride);
    int side = pc_gpu_side(), ow = w * scale;
    uint16_t dispcnt = *(const uint16_t *)(uintptr_t)PC_IO_BASE;
    for (int y = 0; y < h && y < 160; y++) {
        for (int x = 0; x < 240; x++) {
            uint32_t s = src[y * stride + x];
            if (!(s & 0x80000000u) || !(s & (1u << 24))) continue;
            const Entry *e;
            int u, v, tw, th;   /* pixel in the picture, picture size */
            bool hf, vf;
            if (s & 0x40000000u) {           /* sprite */
                int n = s & 0x7F;
                e = obj_entry(n, &tw, &th, &hf, &vf);
                if (e == NULL) continue;
                u = (s >> 8) & 63;
                v = (s >> 14) & 63;
            } else if (s & 0x20000000u) {     /* affine BG tile: 8bpp, no flips */
                int bg = (s >> 22) & 3;
                uint16_t cnt = *(const uint16_t *)(uintptr_t)(PC_IO_BASE + 0x08 + bg * 2);
                uint32_t addr = ((cnt >> 2) & 3) * 0x4000u + (s & 0xFFu) * 64u;
                if (addr + 64 > 0x10000) continue;
                uint64_t th64 = tile_hash(addr, 64);
                bg_pals();
                if (s_dump) dump_tile(th64, s_bg_pal256, addr, 0, true);
                e = find(th64, s_bg_pal256, false);
                if (e == NULL) continue;
                tw = th = 8;
                hf = vf = false;
                u = (s >> 16) & 7;
                v = (s >> 19) & 7;
            } else {                          /* BG tile */
                int bg = (s >> 22) & 3;
                uint16_t ent = (uint16_t)s;
                uint16_t cnt = *(const uint16_t *)(uintptr_t)(PC_IO_BASE + 0x08 + bg * 2);
                bool bpp8 = (cnt >> 7) & 1;
                int len = bpp8 ? 64 : 32;
                uint32_t addr = ((cnt >> 2) & 3) * 0x4000u + (ent & 0x3FFu) * (uint32_t)len;
                if (addr + (uint32_t)len > 0x10000) continue;
                uint64_t th64 = tile_hash(addr, len);
                bg_pals();
                int pal_first = bpp8 ? 0 : (ent >> 12) * 16;
                uint64_t ph = bpp8 ? s_bg_pal256 : s_bg_pal16[ent >> 12];
                if (s_dump) dump_tile(th64, ph, addr, pal_first, bpp8);
                e = find(th64, ph, false);
                if (e == NULL) continue;
                tw = th = 8;
                hf = (ent >> 10) & 1;
                vf = (ent >> 11) & 1;
                int px = (s >> 16) & 7, py = (s >> 19) & 7;
                u = hf ? 7 - px : px;
                v = vf ? 7 - py : py;
            }
            int layer = (s & 0x40000000u) ? 4 : (int)((s >> 22) & 3);
            const uint32_t *pic = picture((Entry *)e);
            if (pic == NULL) continue;
            int sc = e->scale, pw = tw * sc;
            for (int j = 0; j < scale; j++) {
                uint32_t *o = out + (size_t)(y * scale + j) * ow + (size_t)(x + side) * scale;
                int jj = vf ? scale - 1 - j : j;
                int hy = (v * scale + jj) * sc / scale;
                for (int i = 0; i < scale; i++) {
                    int ii = hf ? scale - 1 - i : i;
                    int hx = (u * scale + ii) * sc / scale;
                    uint32_t c = pic[hy * pw + hx];
                    if ((c >> 24) >= 128) o[i] = pc_gpu_tint_argb(c | 0xFF000000u, layer);
                }
            }
        }
    }
    (void)dispcnt;
    if (s_dump) fflush(s_dump);
}

/* ------------------------------------------------------------------- setup */

bool pc_hdpack_init(void) {
    const char *d = getenv("PEM_HD_DIR");
    if (d == NULL || !*d) d = pc_config_get("graphics", "hd_dir", "mods/hd");
    if (d[0] == '/' || d[0] == '\\' || (d[0] && d[1] == ':')) {
        snprintf(s_dir, sizeof s_dir, "%s", d);
    } else {
        char *base = SDL_GetBasePath();
        snprintf(s_dir, sizeof s_dir, "%s%s", base ? base : "", d);
        SDL_free(base);
    }
    const char *dump = getenv("PEM_HD_DUMP");
    if (dump && *dump) s_dump = fopen(dump, "ab");
    s_on = load_index() || s_dump;
    if (s_on) pc_gpu_track_sources(true);
    return s_on;
}

bool pc_hdpack_active(void) { return s_on; }

void pc_hdpack_pass(const uint32_t *argb, int w, int h, uint32_t *out, int scale) {
    if (s_on && scale > 1) hd_pass(argb, w, h, out, scale);
}
