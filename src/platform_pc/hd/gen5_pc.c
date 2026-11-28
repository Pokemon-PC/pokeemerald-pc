/*
 * gen5_pc.c - Black 2 / White 2 battle sprites (see gen5_pc.h).
 *
 * The DS archive a/0/0/4 has 20 files per entry: back then front, 9 files
 * each (static 96x96 picture, female static, parts sheet, female parts
 * sheet, NCER cells, NANR cell animations, NMCR multi-cells, NMAR
 * multi-cell animation, placement data), then the normal and shiny NCLR
 * palettes. Entries 1..649 are national dex numbers; alternate forms follow
 * (685 = Unown B ... 711 = Unown ?, 712-714 Castform, 715-717 Deoxys...).
 *
 * The local pack keeps every member decompressed:
 *   "PG5P" u32 version, u32 count, char code[4], u32 offset[count + 1], data
 */
#include "gen5_pc.h"

#include "nds_pc.h"
#include "../pc_hal.h"
#include "../platform_pc.h"

#include <SDL.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#if defined(_WIN32)
#include <direct.h>
#define MKDIR(p) _mkdir(p)
#else
#define MKDIR(p) mkdir(p, 0755)
#endif

#define PACK_VERSION 1
#define FILES_PER_ENTRY 20
/* Black 2 and White 2, every language. */
#define ROM_CODES "IRE,IRD"

static uint8_t *s_pack;
static uint32_t s_count;
static const uint32_t *s_offsets;
static bool s_tried, s_ok;

static uint16_t rd16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }
static int16_t rds16(const uint8_t *p) { return (int16_t)rd16(p); }
static uint32_t rd32(const uint8_t *p) { return (uint32_t)(p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24); }
static int32_t rds32(const uint8_t *p) { return (int32_t)rd32(p); }

/* ------------------------------------------------------------ data folder */

void pc_hd_data_dir(char *out, size_t n) {
    const char *d = getenv("PEM_DATA_DIR");
    if (d != NULL && *d) {
        snprintf(out, n, "%s", d);
    } else {
        char *base = SDL_GetBasePath();
        snprintf(out, n, "%spc_data", base != NULL ? base : "");
        SDL_free(base);
    }
    MKDIR(out);
}

static void pack_path(char *out, size_t n, bool make_dir) {
    char dir[1024];
    pc_hd_data_dir(dir, sizeof dir);
    char sub[1100];
    snprintf(sub, sizeof sub, "%s/gen5", dir);
    if (make_dir) MKDIR(sub);
    snprintf(out, n, "%s/pokegra.bin", sub);
}

/* ------------------------------------------------------------- extraction */

static bool find_rom(char *path, size_t n) {
    const char *forced = getenv("PEM_GEN5_ROM");
    if (forced == NULL || !*forced) forced = pc_config_get("graphics", "gen5_rom", NULL);
    if (forced != NULL && *forced) {
        PcNdsRom r;
        snprintf(path, n, "%s", forced);
        if (pc_nds_open(&r, path, ROM_CODES)) {
            pc_nds_close(&r);
            return true;
        }
        pc_warn("gen5: %s is not a Black 2 / White 2 ROM", forced);
        return false;
    }
    char *base = SDL_GetBasePath();
    bool ok = false;
    if (base != NULL) {
        size_t l = strlen(base);
        while (l > 1 && (base[l - 1] == '/' || base[l - 1] == '\\')) base[--l] = '\0';
        ok = pc_nds_find_in_dir(base, ROM_CODES, path, n);
        SDL_free(base);
    }
    if (!ok) ok = pc_nds_find_in_dir(".", ROM_CODES, path, n);
    if (!ok) {
        char dir[1024];
        pc_rom_dir(dir, sizeof dir);
        if (dir[0]) ok = pc_nds_find_in_dir(dir, ROM_CODES, path, n);
    }
    return ok;
}

static bool extract(const char *out_path) {
    char rom_path[1100];
    if (!find_rom(rom_path, sizeof rom_path)) {
        pc_log("gen5: no Black 2 / White 2 ROM found (next to the game or in rom_dir): GBA battle sprites");
        return false;
    }
    PcNdsRom rom;
    if (!pc_nds_open(&rom, rom_path, ROM_CODES)) return false;
    pc_log("gen5: extracting the battle sprites from %s (%s)", rom_path, rom.code);
    size_t len;
    uint8_t *narc = pc_nds_read(&rom, "a/0/0/4", &len);
    char code[4];
    memcpy(code, rom.code, 4);
    pc_nds_close(&rom);
    int count = narc ? pc_narc_count(narc, len) : -1;
    if (count < FILES_PER_ENTRY * 650) {
        pc_warn("gen5: a/0/0/4 missing or not the battle sprite archive");
        free(narc);
        return false;
    }
    uint8_t **parts = calloc((size_t)count, sizeof *parts);
    size_t *plen = calloc((size_t)count, sizeof *plen);
    size_t total = 0;
    bool ok = parts && plen;
    for (int i = 0; ok && i < count; i++) {
        size_t ml;
        const uint8_t *m = pc_narc_member(narc, len, i, &ml);
        if (m == NULL) { ok = false; break; }
        parts[i] = pc_lz_decompress(m, ml, &plen[i]);
        if (parts[i] == NULL) { ok = false; break; }
        total += (plen[i] + 3) & ~(size_t)3;
    }
    free(narc);
    char tmp[1200];
    snprintf(tmp, sizeof tmp, "%s.tmp", out_path);
    FILE *f = ok ? fopen(tmp, "wb") : NULL;
    if (f != NULL) {
        uint32_t hdr[3] = { 0, PACK_VERSION, (uint32_t)count };
        memcpy(hdr, "PG5P", 4);
        fwrite(hdr, 4, 3, f);
        fwrite(code, 1, 4, f);
        uint32_t off = 16 + 4u * (uint32_t)(count + 1);
        for (int i = 0; i <= count; i++) {
            fwrite(&off, 4, 1, f);
            if (i < count) off += (uint32_t)((plen[i] + 3) & ~(size_t)3);
        }
        static const uint8_t pad[4];
        for (int i = 0; i < count; i++) {
            fwrite(parts[i], 1, plen[i], f);
            fwrite(pad, 1, ((plen[i] + 3) & ~(size_t)3) - plen[i], f);
        }
        ok = fclose(f) == 0;
        remove(out_path);
        ok = ok && rename(tmp, out_path) == 0;
    } else {
        ok = false;
    }
    for (int i = 0; parts && i < count; i++) free(parts[i]);
    free(parts);
    free(plen);
    if (ok) {
        pc_log("gen5: %d files, %zu KiB written to %s", count, total / 1024, out_path);
    } else {
        pc_warn("gen5: could not write %s", out_path);
    }
    return ok;
}

static bool load_pack(const char *path) {
    FILE *f = fopen(path, "rb");
    if (f == NULL) return false;
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *p = size > 16 ? malloc((size_t)size) : NULL;
    bool ok = p && fread(p, 1, (size_t)size, f) == (size_t)size;
    fclose(f);
    if (ok) {
        uint32_t count = rd32(p + 8);
        ok = memcmp(p, "PG5P", 4) == 0 && rd32(p + 4) == PACK_VERSION && count > 0 &&
             16 + 4ull * (count + 1) <= (size_t)size && rd32(p + 16 + 4 * count) <= (size_t)size;
        if (ok) {
            s_pack = p;
            s_count = count;
            s_offsets = (const uint32_t *)(p + 16);
            return true;
        }
    }
    free(p);
    return false;
}

bool pc_g5_init(void) {
    if (s_tried) return s_ok;
    s_tried = true;
    char path[1200];
    pack_path(path, sizeof path, true);
    if (!load_pack(path)) {
        if (extract(path)) {
            s_ok = load_pack(path);
        }
    } else {
        s_ok = true;
    }
    if (s_ok) pc_log("gen5: %u battle sprite files loaded", s_count);
    return s_ok;
}

bool pc_g5_available(void) { return s_ok; }

static const uint8_t *member(uint32_t i, size_t *len) {
    if (i >= s_count) { *len = 0; return NULL; }
    *len = s_offsets[i + 1] - s_offsets[i];
    return s_pack + s_offsets[i];
}

/* A block of a Nitro file ("RAHC", "KBEC"...): pointer to its header. */
static const uint8_t *block(const uint8_t *f, size_t len, const char *magic, uint32_t *blen) {
    if (len < 16) return NULL;
    uint32_t o = rd16(f + 12), n = rd16(f + 14);
    for (uint32_t k = 0; k < n && o + 8 <= len; k++) {
        uint32_t sz = rd32(f + o + 4);
        if (memcmp(f + o, magic, 4) == 0) {
            if (blen) *blen = sz;
            return o + sz <= len ? f + o : NULL;
        }
        if (sz < 8) break;
        o += sz;
    }
    return NULL;
}

int pc_g5_entry(int national, int form) {
    if (!s_ok) return -1;
    int e = -1;
    if (form == 0) e = national;
    else if (national == 201 && form <= 27) e = 684 + form;   /* Unown */
    else if (national == 351 && form <= 3) e = 711 + form;    /* Castform */
    else if (national == 386 && form <= 3) e = 714 + form;    /* Deoxys */
    if (e <= 0 || (uint32_t)(e + 1) * FILES_PER_ENTRY > s_count) return -1;
    size_t l1, l2;
    member((uint32_t)e * FILES_PER_ENTRY + 2, &l1);
    member((uint32_t)e * FILES_PER_ENTRY + 11, &l2);
    return (l1 && l2) ? e : -1;
}

bool pc_g5_has_female(int entry, bool back) {
    size_t l;
    member((uint32_t)entry * FILES_PER_ENTRY + (back ? 0 : 9) + 3, &l);
    return l > 0;
}

void pc_g5_palette(int entry, bool shiny, uint16_t out[16]) {
    size_t len;
    const uint8_t *f = member((uint32_t)entry * FILES_PER_ENTRY + (shiny ? 19 : 18), &len);
    const uint8_t *b = f ? block(f, len, "TTLP", NULL) : NULL;
    memset(out, 0, 16 * sizeof out[0]);
    if (b == NULL) return;
    uint32_t dlen = rd32(b + 16), doff = rd32(b + 20);
    const uint8_t *d = b + 8 + doff;
    for (uint32_t i = 0; i < 16 && i * 2 + 1 < dlen && d + i * 2 + 2 <= f + len; i++) out[i] = rd16(d + i * 2) & 0x7FFF;
}

/* ----------------------------------------------------------- one sprite */

typedef struct {
    int entry;
    bool back, female;
    uint8_t *sheet;            /* sheet_w x sheet_h colour indices */
    int sheet_w, sheet_h;
    const uint8_t *cells;      /* KBEC data (block + 8) */
    uint32_t cells_len;
    const uint8_t *anims;      /* KNBA data of the NANR */
    const uint8_t *mcells;     /* KBCM data */
    const uint8_t *manims;     /* KNBA data of the NMAR */
    bool bounds_ok;
    int bx0, by0, bx1, by1;
    uint32_t last_use;
} G5Sprite;

#define CACHE 12
static G5Sprite s_cache[CACHE];
static uint32_t s_use;

static bool load_sprite(G5Sprite *s, int entry, bool back, bool female) {
    uint32_t base = (uint32_t)entry * FILES_PER_ENTRY + (back ? 0 : 9);
    size_t len;
    const uint8_t *f = member(base + (female ? 3 : 2), &len);
    const uint8_t *b = f ? block(f, len, "RAHC", NULL) : NULL;
    if (b == NULL) return false;
    int h = rd16(b + 8) * 8, w = rd16(b + 10) * 8;
    uint32_t bpp = rd32(b + 12), fmt = rd32(b + 20), dsize = rd32(b + 24), doff = rd32(b + 28);
    const uint8_t *d = b + 8 + doff;
    if (bpp != 3 || w <= 0 || h <= 0 || (size_t)w * h / 2 > dsize || d + dsize > f + len) return false;
    uint8_t *sheet = malloc((size_t)w * h);
    if (sheet == NULL) return false;
    for (int i = 0; i < w * h; i++) {
        uint8_t px = (d[i >> 1] >> ((i & 1) * 4)) & 15;
        int x, y;
        if (fmt == 1) {               /* linear (what the battle sprites use) */
            x = i % w;
            y = i / w;
        } else {                      /* tiled */
            int t = i / 64, k = i % 64;
            x = (t % (w / 8)) * 8 + k % 8;
            y = (t / (w / 8)) * 8 + k / 8;
        }
        sheet[y * w + x] = px;
    }
    const uint8_t *fc = member(base + 4, &len), *bc = fc ? block(fc, len, "KBEC", &s->cells_len) : NULL;
    const uint8_t *fa = member(base + 5, &len), *ba = fa ? block(fa, len, "KNBA", NULL) : NULL;
    const uint8_t *fm = member(base + 6, &len), *bm = fm ? block(fm, len, "KBCM", NULL) : NULL;
    const uint8_t *fn = member(base + 7, &len), *bn = fn ? block(fn, len, "KNBA", NULL) : NULL;
    if (!bc || !ba || !bm || !bn) {
        free(sheet);
        return false;
    }
    free(s->sheet);
    s->entry = entry;
    s->back = back;
    s->female = female;
    s->sheet = sheet;
    s->sheet_w = w;
    s->sheet_h = h;
    s->cells = bc + 8;
    s->anims = ba + 8;
    s->mcells = bm + 8;
    s->manims = bn + 8;
    s->bounds_ok = false;
    return true;
}

static G5Sprite *get_sprite(int entry, bool back, bool female) {
    if (!s_ok || entry < 0) return NULL;
    if (female && !pc_g5_has_female(entry, back)) female = false;
    G5Sprite *victim = &s_cache[0];
    for (int i = 0; i < CACHE; i++) {
        G5Sprite *s = &s_cache[i];
        if (s->sheet && s->entry == entry && s->back == back && s->female == female) {
            s->last_use = ++s_use;
            return s;
        }
        if (!s->sheet || s->last_use < victim->last_use) victim = s;
    }
    if (!load_sprite(victim, entry, back, female)) return NULL;
    victim->last_use = ++s_use;
    return victim;
}

/* Frame of a sequence (NANR/NMAR KNBA data) at time t: returns the address
 * of its element data and the time spent in it. */
typedef struct {
    const uint8_t *elem;
    int type;          /* 0 index, 1 index+SRT, 2 index+T */
    uint32_t local;    /* ticks since the frame started */
} SeqFrame;

static bool seq_frame(const uint8_t *knba, int seq, uint32_t t, SeqFrame *out) {
    int nseq = rd16(knba);
    if (seq < 0 || seq >= nseq) return false;
    uint32_t so = rd32(knba + 4), fo = rd32(knba + 8), dofs = rd32(knba + 12);
    const uint8_t *e = knba + so + (uint32_t)seq * 16;
    int n = rd16(e), loop = rd16(e + 2), type = rd16(e + 4);
    uint32_t mode = rd32(e + 8), fofs = rd32(e + 12);
    if (n <= 0) return false;
    const uint8_t *fr = knba + fo + fofs;
    uint32_t total = 0, before_loop = 0;
    for (int i = 0; i < n; i++) {
        if (i == loop) before_loop = total;
        total += rd16(fr + i * 8 + 4);
    }
    /* Play order: forward (1, 2) or forward then back (3, 4); 2 and 4 loop. */
    int order[512], m = 0;
    for (int i = 0; i < n && m < 512; i++) order[m++] = i;
    if (mode == 3 || mode == 4) {
        for (int i = n - 2; i >= 1 && m < 512; i--) order[m++] = i;
        total = 0;
        for (int k = 0; k < m; k++) total += rd16(fr + order[k] * 8 + 4);
        before_loop = 0;
    }
    if (total == 0) {
        t = 0;
    } else if (t >= total) {
        if (mode == 2 || mode == 4) {
            uint32_t span = total - before_loop;
            t = span ? before_loop + (t - total) % span : total - 1;
        } else {
            t = total - 1;
        }
    }
    int k = 0;
    uint32_t start = 0;
    for (; k < m - 1; k++) {
        uint32_t dur = rd16(fr + order[k] * 8 + 4);
        if (t < start + dur) break;
        start += dur;
    }
    const uint8_t *f = fr + order[k] * 8;
    out->elem = knba + dofs + rd32(f);
    out->type = type;
    out->local = t - start;
    return true;
}

static const uint8_t kObjSize[3][4][2] = {
    { { 8, 8 }, { 16, 16 }, { 32, 32 }, { 64, 64 } },
    { { 16, 8 }, { 32, 8 }, { 32, 16 }, { 64, 32 } },
    { { 8, 16 }, { 8, 32 }, { 16, 32 }, { 32, 64 } },
};

/* Draws cell `cell` with its origin at (cx, cy) on the canvas, transformed
 * by rotation `rot` (65536 = full turn) and scale (sx, sy) in 4096ths. */
static void draw_cell(const G5Sprite *s, int cell, double cx, double cy, uint16_t rot, int32_t sx, int32_t sy,
                      uint8_t *canvas, int cw, int ch) {
    const uint8_t *c = s->cells;
    int ncells = rd16(c);
    if (cell < 0 || cell >= ncells) return;
    int attr = rd16(c + 2);
    uint32_t off = rd32(c + 4);
    int esz = attr == 1 ? 16 : 8;
    const uint8_t *e = c + off + (uint32_t)cell * (uint32_t)esz;
    int noam = rd16(e);
    const uint8_t *oams = c + off + (uint32_t)ncells * (uint32_t)esz + rd32(e + 4);
    double ang = rot * (2.0 * M_PI / 65536.0);
    double cs = cos(ang), sn = sin(ang);
    double fx = sx ? sx / 4096.0 : 1.0, fy = sy ? sy / 4096.0 : 1.0;
    bool identity = rot == 0 && sx == 4096 && sy == 4096;
    int stride = s->sheet_w / 8;
    /* First OAM is in front: draw from the last one. */
    for (int k = noam - 1; k >= 0; k--) {
        const uint8_t *o = oams + k * 6;
        uint16_t a0 = rd16(o), a1 = rd16(o + 2), a2 = rd16(o + 4);
        int shape = a0 >> 14, size = a1 >> 14;
        if (shape == 3) continue;
        int w = kObjSize[shape][size][0], h = kObjSize[shape][size][1];
        int y = a0 & 0xFF;
        if (y >= 128) y -= 256;
        int x = a1 & 0x1FF;
        if (x >= 256) x -= 512;
        bool aff = (a0 >> 8) & 1;
        if (aff && ((a0 >> 9) & 1)) {   /* double-size box: picture in its middle */
            x += w / 2;
            y += h / 2;
        }
        bool hf = !aff && ((a1 >> 12) & 1), vf = !aff && ((a1 >> 13) & 1);
        int tile = a2 & 0x3FF;
        int tx0 = (tile % stride) * 8, ty0 = (tile / stride) * 8;
        /* Destination bounding box of the transformed rectangle. */
        double xs[4] = { x, x + w, x, x + w }, ys[4] = { y, y, y + h, y + h };
        double minx = 1e9, miny = 1e9, maxx = -1e9, maxy = -1e9;
        for (int q = 0; q < 4; q++) {
            double px = xs[q] * fx, py = ys[q] * fy;
            double dx = cs * px - sn * py + cx, dy = sn * px + cs * py + cy;
            if (dx < minx) minx = dx;
            if (dx > maxx) maxx = dx;
            if (dy < miny) miny = dy;
            if (dy > maxy) maxy = dy;
        }
        int x0 = (int)floor(minx) - 1, x1 = (int)ceil(maxx) + 1, y0 = (int)floor(miny) - 1, y1 = (int)ceil(maxy) + 1;
        if (x0 < 0) x0 = 0;
        if (y0 < 0) y0 = 0;
        if (x1 > cw) x1 = cw;
        if (y1 > ch) y1 = ch;
        for (int py = y0; py < y1; py++) {
            for (int px = x0; px < x1; px++) {
                int u, v;
                if (identity) {
                    u = (int)floor(px - cx) - x;
                    v = (int)floor(py - cy) - y;
                } else {
                    double dx = px + 0.5 - cx, dy = py + 0.5 - cy;
                    double lx = (cs * dx + sn * dy) / fx, ly = (-sn * dx + cs * dy) / fy;
                    u = (int)floor(lx - x);
                    v = (int)floor(ly - y);
                }
                if (u < 0 || v < 0 || u >= w || v >= h) continue;
                if (hf) u = w - 1 - u;
                if (vf) v = h - 1 - v;
                int sxp = tx0 + u, syp = ty0 + v;
                if (sxp >= s->sheet_w || syp >= s->sheet_h) continue;
                uint8_t ci = s->sheet[syp * s->sheet_w + sxp];
                if (ci) canvas[py * cw + px] = ci;
            }
        }
    }
}

static bool render_sprite(G5Sprite *s, uint32_t tick, uint8_t *canvas, int cw, int ch, int ox, int oy) {
    memset(canvas, 0, (size_t)cw * ch);
    SeqFrame mf;
    if (!seq_frame(s->manims, 0, tick, &mf)) return false;
    int mc = rd16(mf.elem);
    const uint8_t *m = s->mcells;
    int nmc = rd16(m);
    if (mc >= nmc) return false;
    uint32_t o1 = rd32(m + 4), o2 = rd32(m + 8);
    const uint8_t *me = m + o1 + (uint32_t)mc * 8;
    int nnodes = rd16(me);
    const uint8_t *nodes = m + o2 + rd32(me + 4);
    /* The first node is in front (as the first OAM of a cell): draw from
     * the last one. Checked against the ROM's static pictures. */
    for (int i = nnodes - 1; i >= 0; i--) {
        const uint8_t *nd = nodes + i * 8;
        int seq = rd16(nd), nx = rds16(nd + 2), ny = rds16(nd + 4);
        SeqFrame cf;
        if (!seq_frame(s->anims, seq, mf.local, &cf)) continue;
        int cell = rd16(cf.elem);
        uint16_t rot = 0;
        int32_t sx = 4096, sy = 4096;
        int tx = 0, ty = 0;
        if (cf.type == 1) {
            rot = rd16(cf.elem + 2);
            sx = rds32(cf.elem + 4);
            sy = rds32(cf.elem + 8);
            tx = rds16(cf.elem + 12);
            ty = rds16(cf.elem + 14);
        } else if (cf.type == 2) {
            tx = rds16(cf.elem + 4);
            ty = rds16(cf.elem + 6);
        }
        draw_cell(s, cell, ox + nx + tx, oy + ny + ty, rot, sx, sy, canvas, cw, ch);
    }
    return true;
}

bool pc_g5_render(int entry, bool back, bool female, uint32_t tick, uint8_t *canvas, int cw, int ch, int ox, int oy) {
    G5Sprite *s = get_sprite(entry, back, female);
    return s != NULL && render_sprite(s, tick, canvas, cw, ch, ox, oy);
}

bool pc_g5_bounds(int entry, bool back, int *x0, int *y0, int *x1, int *y1) {
    G5Sprite *s = get_sprite(entry, back, false);
    if (s == NULL) return false;
    if (!s->bounds_ok) {
        enum { CW = 192, CH = 192, OX = 96, OY = 160 };
        static uint8_t canvas[CW * CH];
        if (!render_sprite(s, 0, canvas, CW, CH, OX, OY)) return false;
        int a = CW, b = CH, c = -1, d = -1;
        for (int y = 0; y < CH; y++) {
            for (int x = 0; x < CW; x++) {
                if (!canvas[y * CW + x]) continue;
                if (x < a) a = x;
                if (x > c) c = x;
                if (y < b) b = y;
                if (y > d) d = y;
            }
        }
        if (c < 0) a = b = c = d = 0;
        s->bx0 = a - OX;
        s->by0 = b - OY;
        s->bx1 = c - OX;
        s->by1 = d - OY;
        s->bounds_ok = true;
    }
    *x0 = s->bx0;
    *y0 = s->by0;
    *x1 = s->bx1;
    *y1 = s->by1;
    return true;
}
