/*
 * text_hd_pc.c - high-resolution text ("modern" style, config.ini
 * [graphics] hd_text = 1): letters printed by the game are drawn again at
 * the output resolution with a TrueType font (stb_truetype).
 *
 * How it stays exact: RenderText() (text.c, under PLATFORM_PC) reports each
 * glyph it copies into a window: window, position, size, character, font
 * and colour indices, plus a checksum of the window pixels it produced.
 * When a frame is shown, each pixel whose front layer is a tile of that
 * window (gpu_pc.c keeps where every pixel comes from) is replaced by the
 * TTF letter, as long as the window still holds exactly those pixels; if
 * the game changed them (cleared, overwritten, menus...), the GBA pixels
 * show, as do symbols with no Unicode equivalent and pixels under a colour
 * effect (fades, blending). Text scrolled by ScrollWindow() moves with it.
 *
 * Font: config.ini [graphics] hd_text_font = a .ttf/.otf of the player;
 * default: the system's UI font (Segoe UI on Windows, DejaVu Sans on Linux,
 * Helvetica on macOS). No font is shipped.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#include "../third_party/stb_truetype.h"

#include "../gpu_pc.h"
#include "../pc_hal.h"
#include "../platform_pc.h"
#include "hd_pc.h"

#include "global.h"
#include "text.h"
#include "window.h"

extern const uint16_t pc_text_unicode[256];

#define MAX_GLYPHS 160   /* per window */

typedef struct {
    u8 x, y, w, h;
    u8 ch, font;
    u8 fg, bg, sh;
    u32 sum;             /* checksum of the window pixels of the glyph */
    u32 checked;         /* frame of the last check; ok = result */
    bool8 ok;
} Glyph;

typedef struct {
    Glyph g[MAX_GLYPHS];
    int n;
    u8 *tiles;           /* window tileData the glyphs belong to */
} WinGlyphs;

static WinGlyphs s_win[WINDOWS_MAX];
static bool s_on;
static stbtt_fontinfo s_font;
static unsigned char *s_font_data;
static u32 s_frame;

/* ----------------------------------------------------------- window pixels */

static inline u8 win_pixel(const struct Window *w, int x, int y) {
    int tw = w->window.width;
    const u8 *t = w->tileData + ((y >> 3) * tw + (x >> 3)) * 32 + (y & 7) * 4 + ((x & 7) >> 1);
    return (*t >> ((x & 1) * 4)) & 15;
}

static u32 glyph_sum(const struct Window *w, int x, int y, int gw, int gh) {
    u32 s = 2166136261u;
    int W = w->window.width * 8, H = w->window.height * 8;
    for (int j = y; j < y + gh && j < H; j++) {
        for (int i = x; i < x + gw && i < W; i++) s = (s ^ win_pixel(w, i, j)) * 16777619u;
    }
    return s;
}

/* text.c, after CopyGlyphToWindow() */
void PcTextGlyphDrawn(u8 windowId, u8 x, u8 y, u8 w, u8 h, u16 ch, u8 font, u8 fg, u8 bg, u8 sh) {
    if (!s_on || windowId >= WINDOWS_MAX || ch > 0xFF) return;
    struct Window *win = &gWindows[windowId];
    if (win->tileData == NULL || w == 0 || h == 0) return;
    WinGlyphs *wg = &s_win[windowId];
    if (wg->tiles != win->tileData) {
        wg->tiles = win->tileData;
        wg->n = 0;
    }
    /* A glyph drawn where another one was replaces it. */
    for (int i = 0; i < wg->n; i++) {
        Glyph *o = &wg->g[i];
        if (x < o->x + o->w && o->x < x + w && y < o->y + o->h && o->y < y + h) {
            wg->g[i] = wg->g[--wg->n];
            i--;
        }
    }
    if (wg->n == MAX_GLYPHS) {
        memmove(wg->g, wg->g + 1, sizeof wg->g[0] * (MAX_GLYPHS - 1));
        wg->n--;
    }
    Glyph *g = &wg->g[wg->n++];
    g->x = x; g->y = y; g->w = w; g->h = h;
    g->ch = (u8)ch; g->font = font;
    g->fg = fg; g->bg = bg; g->sh = sh;
    g->sum = glyph_sum(win, x, y, w, h);
    g->checked = 0;
}

/* window.c ScrollWindow(): text moved up (direction 0) or down. */
void PcTextWindowScrolled(u8 windowId, u8 direction, u8 distance) {
    if (!s_on || windowId >= WINDOWS_MAX) return;
    WinGlyphs *wg = &s_win[windowId];
    for (int i = 0; i < wg->n; i++) {
        Glyph *g = &wg->g[i];
        int ny = direction == 0 ? g->y - distance : g->y + distance;
        if (ny < 0 || ny > 255) {
            wg->g[i] = wg->g[--wg->n];
            i--;
            continue;
        }
        g->y = (u8)ny;
        g->checked = 0;   /* recomputed: the rows that left the window are gone */
    }
}

/* ------------------------------------------------------------ TTF glyphs */

typedef struct {
    u8 ch, font, w, h;
    int scale;
    u8 *cov;             /* (w*scale) x (h*scale) coverage, 0..255 */
    bool8 empty;
} Cached;

#define CACHE 512
static Cached s_cache[CACHE];

/* Size and baseline of each GBA font, in GBA pixels. */
static void font_metrics(int font, float *px, float *base) {
    switch (font) {
    case FONT_SMALL:
    case FONT_SMALL_NARROW:
        *px = 13.0f; *base = 10.5f; break;
    case FONT_NARROW:
        *px = 14.0f; *base = 11.5f; break;
    case FONT_NORMAL:
        *px = 15.5f; *base = 12.0f; break;
    default:
        *px = 14.5f; *base = 11.5f; break;
    }
}

static const Cached *glyph(u8 ch, u8 font, u8 w, u8 h, int scale) {
    unsigned k = ((unsigned)ch * 31u + font * 7u + w * 3u + h + (unsigned)scale * 131u) % CACHE;
    Cached *c = &s_cache[k];
    if (c->cov && c->ch == ch && c->font == font && c->w == w && c->h == h && c->scale == scale) return c;
    free(c->cov);
    memset(c, 0, sizeof *c);
    c->ch = ch; c->font = font; c->w = w; c->h = h; c->scale = scale;
    int W = w * scale, H = h * scale;
    c->cov = calloc((size_t)W * H, 1);
    c->empty = TRUE;
    int cp = pc_text_unicode[ch];
    if (cp == 0 || c->cov == NULL || stbtt_FindGlyphIndex(&s_font, cp) == 0) return c;
    float px, base;
    font_metrics(font, &px, &base);
    float sc = stbtt_ScaleForPixelHeight(&s_font, px * scale);
    /* Pen at the left of the GBA cell; letters wider than the cell (its
     * advance, minus the shadow column) are narrowed to fit. */
    int adv, lsb;
    stbtt_GetCodepointHMetrics(&s_font, cp, &adv, &lsb);
    float avail = (float)((w - 1) * scale), sx = sc;
    if (adv * sc > avail && adv > 0) sx = avail / (float)adv;
    int x0, y0, x1, y1;
    stbtt_GetCodepointBitmapBox(&s_font, cp, sx, sc, &x0, &y0, &x1, &y1);
    int bw = x1 - x0, bh = y1 - y0;
    if (bw <= 0 || bh <= 0) {
        c->empty = FALSE;   /* a space: background only */
        return c;
    }
    unsigned char *bmp = calloc((size_t)bw * bh, 1);
    if (bmp == NULL) return c;
    stbtt_MakeCodepointBitmap(&s_font, bmp, bw, bh, bw, sx, sc, cp);
    int ox = x0 < 0 ? 0 : x0, oy = (int)(base * scale) + y0;
    for (int y = 0; y < bh; y++) {
        for (int x = 0; x < bw; x++) {
            int X = ox + x, Y = oy + y;
            if (X >= 0 && Y >= 0 && X < W && Y < H) c->cov[Y * W + X] = bmp[y * bw + x];
        }
    }
    free(bmp);
    c->empty = FALSE;
    return c;
}

/* -------------------------------------------------------------- the pass */

static inline u32 lerp(u32 a, u32 b, int t) {
    u32 o = 0xFF000000u;
    for (int s = 0; s < 24; s += 8) {
        int x = (int)((a >> s) & 255), y = (int)((b >> s) & 255);
        o |= (u32)(x + (y - x) * t / 255) << s;
    }
    return o;
}

static inline u32 argb555(u16 c) {
    u32 r = c & 31, g = (c >> 5) & 31, b = (c >> 10) & 31;
    return 0xFF000000u | ((r << 3) | (r >> 2)) << 16 | ((g << 3) | (g >> 2)) << 8 | ((b << 3) | (b >> 2));
}

static void hires_pass(const uint32_t *argb, int w, int h, uint32_t *out, int scale) {
    (void)argb;
    s_frame++;
    int stride;
    const uint32_t *src = pc_gpu_sources(&stride);
    int side = pc_gpu_side();
    const volatile u16 *pal = (const volatile u16 *)(uintptr_t)0x05000000u;
    int ow = w * scale;
    for (int y = 0; y < h && y < 160; y++) {
        for (int x = 0; x < 240; x++) {
            uint32_t s = src[y * stride + x];
            if (!(s & 0x80000000u) || !(s & (1u << 24)) || (s & 0x60000000u)) continue;
            int bg = (s >> 22) & 3;
            u16 e = (u16)s;
            int tile = e & 0x3FF, px = (s >> 16) & 7, py = (s >> 19) & 7;
            if (e & 0x400) px = 7 - px;     /* back to tile space */
            if (e & 0x800) py = 7 - py;
            /* Which window owns this tile? */
            int wid = -1;
            for (int i = 0; i < WINDOWS_MAX; i++) {
                const struct Window *win = &gWindows[i];
                if (win->tileData == NULL || win->window.bg != bg || s_win[i].n == 0) continue;
                int n = win->window.width * win->window.height;
                if (tile >= win->window.baseBlock && tile < win->window.baseBlock + n) {
                    wid = i;
                    break;
                }
            }
            if (wid < 0) continue;
            const struct Window *win = &gWindows[wid];
            int k = tile - win->window.baseBlock;
            int wx = (k % win->window.width) * 8 + px, wy = (k / win->window.width) * 8 + py;
            WinGlyphs *wg = &s_win[wid];
            if (wg->tiles != win->tileData) {
                wg->n = 0;
                continue;
            }
            Glyph *g = NULL;
            for (int i = wg->n - 1; i >= 0; i--) {
                Glyph *c = &wg->g[i];
                if (wx >= c->x && wx < c->x + c->w && wy >= c->y && wy < c->y + c->h) {
                    g = c;
                    break;
                }
            }
            if (g == NULL) continue;
            if (g->checked != s_frame) {
                g->checked = s_frame;
                g->ok = glyph_sum(win, g->x, g->y, g->w, g->h) == g->sum;
            }
            if (!g->ok) continue;
            const Cached *c = glyph(g->ch, g->font, g->w, g->h, scale);
            if (c->empty) continue;
            /* Colours as shown (the palette of the tile, no effect active). */
            int bank = (e >> 12) * 16;
            u32 cbg = argb555(pal[bank + g->bg]), cfg = argb555(pal[bank + g->fg]), csh = argb555(pal[bank + g->sh]);
            if (g->bg == 0) continue;   /* transparent background: what is behind is not known here */
            int gx = (wx - g->x) * scale, gy = (wy - g->y) * scale;
            int W = g->w * scale, sh = scale * 2 / 3;
            for (int j = 0; j < scale; j++) {
                uint32_t *o = out + (size_t)(y * scale + j) * ow + (size_t)(x + side) * scale;
                int Y = gy + j;
                for (int i = 0; i < scale; i++) {
                    int X = gx + i;
                    int a = c->cov[Y * W + X];
                    int sa = (X >= sh && Y >= sh) ? c->cov[(Y - sh) * W + X - sh] : 0;
                    u32 col = cbg;
                    if (g->sh != g->bg) col = lerp(col, csh, sa);
                    o[i] = lerp(col, cfg, a);
                }
            }
        }
    }
}

/* ------------------------------------------------------------------ setup */

static bool load_font(void) {
    const char *path = getenv("PEM_TEXT_FONT");
    if (path == NULL || !*path) path = pc_config_get("graphics", "hd_text_font", NULL);
    static const char *const kDefaults[] = {
#if defined(_WIN32)
        "C:\\Windows\\Fonts\\segoeui.ttf", "C:\\Windows\\Fonts\\arial.ttf",
#elif defined(__APPLE__)
        "/System/Library/Fonts/Helvetica.ttc", "/Library/Fonts/Arial.ttf",
#else
        "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf", "/usr/share/fonts/TTF/DejaVuSans.ttf",
#endif
    };
    const char *tries[4] = { path };
    int n = path && *path ? 1 : 0;
    for (unsigned i = 0; i < sizeof kDefaults / sizeof kDefaults[0]; i++) tries[n++] = kDefaults[i];
    for (int i = 0; i < n; i++) {
        FILE *f = fopen(tries[i], "rb");
        if (f == NULL) continue;
        fseek(f, 0, SEEK_END);
        long size = ftell(f);
        fseek(f, 0, SEEK_SET);
        unsigned char *d = size > 0 ? malloc((size_t)size) : NULL;
        bool ok = d && fread(d, 1, (size_t)size, f) == (size_t)size;
        fclose(f);
        if (ok && stbtt_InitFont(&s_font, d, stbtt_GetFontOffsetForIndex(d, 0))) {
            s_font_data = d;
            pc_log("text: high-resolution text with %s", tries[i]);
            return true;
        }
        free(d);
    }
    pc_log("text: no TrueType font found, GBA text");
    return false;
}

void pc_text_hd_init(void) {
    const char *e = getenv("PEM_HD_TEXT");
    int on = (e && *e) ? atoi(e) : pc_config_int("graphics", "hd_text", 1);
    if (!pc_hd_modern() || !on || !load_font()) return;
    s_on = true;
    pc_gpu_track_sources(true);
    pc_video_set_hires_pass(hires_pass);
}
