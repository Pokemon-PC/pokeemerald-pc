/*
 * filter_pc.c - smoothing filters for pixel art, applied to the finished
 * frame before it is shown (see filter_pc.h).
 *
 * xbr: the xBR algorithm ("scale by rules") by Hyllian, level 2, written
 * here from its published description: for each corner of each source
 * pixel, compare the colour distances along the two diagonals around it
 * (weighted 4x for the central pair); when an edge runs along the corner,
 * blend the corner (and for shallow/steep edges, its neighbour) toward the
 * colour across the edge. Applied twice for 4x.
 * scale2x: EPX/AdvMAME2x rules (no blending), applied twice for 4x.
 */
#include "filter_pc.h"

#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------- helpers */

static inline int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

/* Colours packed as YUV (8 bits each, U/V offset by 128), computed once
 * per source pixel; distance = 48|dY| + 7|dU| + 6|dV|. */
static inline uint32_t to_yuv(uint32_t c) {
    int r = (int)((c >> 16) & 255), g = (int)((c >> 8) & 255), b = (int)(c & 255);
    int y = (r * 299 + g * 587 + b * 114) / 1000;
    int u = (-r * 169 - g * 331 + b * 500) / 1000 + 128;
    int v = (r * 500 - g * 419 - b * 81) / 1000 + 128;
    return (uint32_t)(clampi(y, 0, 255) << 16 | clampi(u, 0, 255) << 8 | clampi(v, 0, 255));
}

static inline int ydist(uint32_t a, uint32_t b) {
    return 48 * abs((int)(a >> 16) - (int)(b >> 16)) + 7 * abs((int)((a >> 8) & 255) - (int)((b >> 8) & 255)) +
           6 * abs((int)(a & 255) - (int)(b & 255));
}

static inline bool ysame(uint32_t a, uint32_t b) { return ydist(a, b) < 155; }

/* dst + (src - dst) * k / 256, per channel. */
static inline uint32_t mix(uint32_t dst, uint32_t src, int k) {
    uint32_t out = 0xFF000000u;
    for (int s = 0; s < 24; s += 8) {
        int d = (int)((dst >> s) & 255), c = (int)((src >> s) & 255);
        out |= (uint32_t)clampi(d + (c - d) * k / 256, 0, 255) << s;
    }
    return out;
}

/* ------------------------------------------------------------------ xBR */

typedef struct { int x, y; } V2;

/* Neighbourhood around E, for the bottom-right corner; the other three
 * corners use the same rules on the neighbourhood rotated by 90 deg. */
static const V2 kOff[21] = {
    { -1, -1 }, { 0, -1 }, { 1, -1 },          /* A B C   0 1 2  */
    { -1, 0 },  { 0, 0 },  { 1, 0 },           /* D E F   3 4 5  */
    { -1, 1 },  { 0, 1 },  { 1, 1 },           /* G H I   6 7 8  */
    { -1, -2 }, { 0, -2 }, { 1, -2 },          /* A1 B1 C1 9..11 */
    { -2, -1 }, { -2, 0 }, { -2, 1 },          /* A0 D0 G0 12..14 */
    { 2, -1 },  { 2, 0 },  { 2, 1 },           /* C4 F4 I4 15..17 */
    { -1, 2 },  { 0, 2 },  { 1, 2 },           /* G5 H5 I5 18..20 */
};
static V2 s_rot[4][21];                        /* kOff rotated r times */
static int s_corner[4][3];                     /* out pixel (0..3): corner, left, up */

static void init_tables(void) {
    static bool done;
    if (done) return;
    done = true;
    for (int r = 0; r < 4; r++) {
        for (int k = 0; k < 21; k++) {
            int ox = kOff[k].x, oy = kOff[k].y;
            for (int q = 0; q < r; q++) { int t = ox; ox = -oy; oy = t; }
            s_rot[r][k].x = ox;
            s_rot[r][k].y = oy;
        }
        V2 v[3] = { { 1, 1 }, { -1, 1 }, { 1, -1 } };
        for (int j = 0; j < 3; j++) {
            for (int q = 0; q < r; q++) { int t = v[j].x; v[j].x = -v[j].y; v[j].y = t; }
            s_corner[r][j] = ((v[j].y + 1) / 2) * 2 + (v[j].x + 1) / 2;
        }
    }
}

/* 2x xBR of src (w x h) into dst (2w x 2h). */
static void xbr2x(const uint32_t *src, int w, int h, uint32_t *dst) {
    static uint32_t *yuv;
    static size_t yuv_n;
    init_tables();
    size_t n = (size_t)w * h;
    if (yuv_n < n) {
        free(yuv);
        yuv = malloc(n * 4);
        yuv_n = yuv ? n : 0;
        if (!yuv) return;
    }
    for (size_t i = 0; i < n; i++) yuv[i] = to_yuv(src[i]);
    const int W2 = w * 2;
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            uint32_t e = src[y * w + x];
            uint32_t *d = dst + (size_t)(y * 2) * W2 + x * 2;
            /* Flat area (E like its 4 neighbours): nothing to smooth. */
            uint32_t up = src[(y > 0 ? y - 1 : y) * w + x], dn = src[(y < h - 1 ? y + 1 : y) * w + x];
            uint32_t lf = src[y * w + (x > 0 ? x - 1 : x)], rt = src[y * w + (x < w - 1 ? x + 1 : x)];
            if (up == e && dn == e && lf == e && rt == e) {
                d[0] = d[1] = d[W2] = d[W2 + 1] = e;
                continue;
            }
            bool inner = x >= 2 && y >= 2 && x < w - 2 && y < h - 2;
            uint32_t out[4] = { e, e, e, e };
            for (int rot = 0; rot < 4; rot++) {
                uint32_t p[21], q[21];
                for (int k = 0; k < 21; k++) {
                    int sx = x + s_rot[rot][k].x, sy = y + s_rot[rot][k].y;
                    if (!inner) {
                        sx = clampi(sx, 0, w - 1);
                        sy = clampi(sy, 0, h - 1);
                    }
                    p[k] = src[sy * w + sx];
                    q[k] = yuv[sy * w + sx];
                }
                uint32_t E = p[4], F = p[5], H = p[7];
                if (E == H || E == F) continue;
                /* q: YUV of A B C D E F G H I ... */
                int we = ydist(q[4], q[2]) + ydist(q[4], q[6]) + ydist(q[8], q[19]) + ydist(q[8], q[16]) +
                         4 * ydist(q[7], q[5]);
                int wi = ydist(q[7], q[3]) + ydist(q[7], q[20]) + ydist(q[5], q[17]) + ydist(q[5], q[1]) +
                         4 * ydist(q[4], q[8]);
                if (we > wi) continue;
                uint32_t px = ydist(q[4], q[5]) <= ydist(q[4], q[7]) ? F : H;
                uint32_t *n3 = &out[s_corner[rot][0]], *n2 = &out[s_corner[rot][1]], *n1 = &out[s_corner[rot][2]];
                bool strong = we < wi && ((!ysame(q[5], q[1]) && !ysame(q[7], q[3])) ||
                                          (ysame(q[4], q[8]) && !ysame(q[5], q[17]) && !ysame(q[7], q[20])) ||
                                          ysame(q[4], q[6]) || ysame(q[4], q[2]));
                if (strong) {
                    int ke = ydist(q[5], q[6]), ki = ydist(q[7], q[2]);
                    bool left = 2 * ke <= ki && p[4] != p[6] && p[3] != p[6];
                    bool upw = ke >= 2 * ki && p[4] != p[2] && p[1] != p[2];
                    if (left && upw) {
                        *n3 = mix(*n3, px, 224);
                        *n2 = mix(*n2, px, 64);
                        *n1 = *n2;
                    } else if (left) {
                        *n3 = mix(*n3, px, 192);
                        *n2 = mix(*n2, px, 64);
                    } else if (upw) {
                        *n3 = mix(*n3, px, 192);
                        *n1 = mix(*n1, px, 64);
                    } else {
                        *n3 = mix(*n3, px, 128);
                    }
                } else {
                    *n3 = mix(*n3, px, 128);
                }
            }
            d[0] = out[0];
            d[1] = out[1];
            d[W2] = out[2];
            d[W2 + 1] = out[3];
        }
    }
}

/* -------------------------------------------------------------- Scale2x */

static void scale2x(const uint32_t *src, int w, int h, uint32_t *dst) {
    const int W2 = w * 2;
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            uint32_t B = src[(y > 0 ? y - 1 : y) * w + x], H = src[(y < h - 1 ? y + 1 : y) * w + x];
            uint32_t D = src[y * w + (x > 0 ? x - 1 : x)], F = src[y * w + (x < w - 1 ? x + 1 : x)];
            uint32_t E = src[y * w + x];
            uint32_t *d = dst + (size_t)(y * 2) * W2 + x * 2;
            if (B != H && D != F) {
                d[0] = D == B ? D : E;
                d[1] = B == F ? F : E;
                d[W2] = D == H ? D : E;
                d[W2 + 1] = H == F ? F : E;
            } else {
                d[0] = d[1] = d[W2] = d[W2 + 1] = E;
            }
        }
    }
}

/* ------------------------------------------------------------------ API */

PcFilter pc_filter_from_name(const char *name) {
    if (name == NULL) return PC_FILTER_NONE;
    if (strcmp(name, "xbr") == 0 || strcmp(name, "xbrz") == 0) return PC_FILTER_XBR;
    if (strcmp(name, "scale2x") == 0 || strcmp(name, "epx") == 0) return PC_FILTER_SCALE2X;
    if (strcmp(name, "smooth") == 0 || strcmp(name, "linear") == 0) return PC_FILTER_LINEAR;
    return PC_FILTER_NONE;
}

int pc_filter_scale(PcFilter f) {
    return (f == PC_FILTER_XBR || f == PC_FILTER_SCALE2X) ? 4 : 1;
}

void pc_filter_apply(PcFilter f, const uint32_t *src, int w, int h, uint32_t *dst, int scale) {
    static uint32_t *tmp;
    static size_t tmp_n;
    if (pc_filter_scale(f) == 1) {
        if (scale <= 1) {
            memcpy(dst, src, (size_t)w * h * 4);
            return;
        }
        for (int y = 0; y < h * scale; y++) {   /* sharp pixels, bigger */
            const uint32_t *s = src + (y / scale) * w;
            uint32_t *d = dst + (size_t)y * w * scale;
            for (int x = 0; x < w * scale; x++) d[x] = s[x / scale];
        }
        return;
    }
    size_t need = (size_t)w * h * 4;
    if (tmp_n < need) {
        free(tmp);
        tmp = malloc(need * 4);
        tmp_n = tmp ? need : 0;
        if (!tmp) return;
    }
    if (f == PC_FILTER_XBR) {
        xbr2x(src, w, h, tmp);
        xbr2x(tmp, w * 2, h * 2, dst);
    } else {
        scale2x(src, w, h, tmp);
        scale2x(tmp, w * 2, h * 2, dst);
    }
}
