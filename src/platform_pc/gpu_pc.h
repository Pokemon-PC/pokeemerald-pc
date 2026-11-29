/*
 * gpu_pc.h - software GBA PPU: renders one scanline at a time from the I/O
 * registers, palettes, VRAM and OAM at their native addresses.
 *
 * Rendering line by line (instead of once per frame) lets H-Blank effects of
 * the game - scanline DMA, HBlank callbacks changing scroll/window/blend
 * registers - show exactly as on hardware.
 */
#ifndef PEM_GPU_PC_H
#define PEM_GPU_PC_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Latches the affine reference points (as at the start of VBlank). */
void pc_gpu_frame_start(void);
/* Renders line y (0..159) into pc_gpu_out_width() (240) pixels of 0xAARRGGBB. */
void pc_gpu_render_line(int y, uint32_t *out);
/* Convenience: frame_start + 160 lines into a 240x160 buffer. */
void pc_gpu_render_frame(uint32_t *out);

/* ---- replaced sprites ("modern" graphics) --------------------------------
 * An OAM entry whose tile number and palette bank match an override is drawn
 * from the override's picture instead of OBJ VRAM, keeping everything else
 * of the entry: position, affine matrix (scaling, rotation), flips, priority,
 * semi-transparency, OBJ window. The picture may be larger than the GBA
 * sprite: its anchor point is put at the given place relative to the GBA
 * sprite's centre (in sprite space, so it follows the affine matrix). */
typedef struct {
    uint16_t tile;              /* OAM attr2 tile number of the GBA sprite */
    uint8_t  palbank;
    const uint8_t *canvas;      /* cw x ch colour indices, 0 = transparent */
    int cw, ch;
    int ax, ay;                 /* anchor inside the canvas */
    int anchor_dx, anchor_dy;   /* anchor relative to the GBA sprite centre */
    int screen_dx, screen_dy;   /* added to the sprite's screen position */
    uint16_t pal[16];           /* BGR555 */
    int clip_y;                 /* nothing drawn from this screen line down */
} PcObjOverride;
void pc_gpu_set_obj_overrides(const PcObjOverride *list, int n);
/* ---- wide screen ---------------------------------------------------------
 * side extra columns on each side of the GBA's 240 (0 = GBA). Lines are then
 * pc_gpu_out_width() pixels; x = -side..239+side. Their content comes from
 * the game side: fn gives the tilemap entry and the pixel inside the tile
 * for BG bg at screen (x, y) outside 0..239, false = nothing there. When
 * the frame is not "wide active", the sides are black (pillarbox). */
typedef bool (*PcWideTileFn)(int bg, int x, int y, uint16_t *entry, int *px, int *py);
void pc_gpu_set_side(int side);
int pc_gpu_side(void);
int pc_gpu_out_width(void);
void pc_gpu_set_wide_source(PcWideTileFn fn);
void pc_gpu_set_wide_active(bool on);

/* High-resolution text: keep, for each pixel of the frame, the BG tile it
 * comes from (see gpu_pc.c s_src). Array of 160 lines, x = 0..239. */
void pc_gpu_track_sources(bool on);
const uint32_t *pc_gpu_sources(int *stride);

/* Day/night grading: channel = channel * mul / 256 + add (5-bit), for
 * every layer but BG0. Set each frame (on = false: none). */
void pc_gpu_set_tint(bool on, const uint16_t mul[3], const int16_t add[3]);
/* Same grading for an ARGB colour of a pixel from BG layer_bg (4 = OBJ). */
uint32_t pc_gpu_tint_argb(uint32_t argb, int layer_bg);

/* Called at the start of each frame (line 0), before anything is drawn. */
void pc_gpu_set_frame_callback(void (*fn)(void));

#ifdef __cplusplus
}
#endif

#endif /* PEM_GPU_PC_H */
