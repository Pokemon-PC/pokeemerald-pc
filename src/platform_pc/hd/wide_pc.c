/*
 * wide_pc.c - wide screen (16:9) in the overworld, game side.
 *
 * The overworld BG tilemaps only hold the map around the GBA's 240x160 view.
 * The extra columns on each side (gpu_pc.c) are drawn straight from the map:
 * for a screen pixel, find the metatile there (same position rules as
 * field_camera.c: the view's top-left metatile gSaveBlock1Ptr->pos sits at
 * tilemap tile (xTileOffset, yTileOffset), scrolled by BG1HOFS/VOFS), then
 * the tile of the layer, as DrawMetatile() would have put it. Other screens
 * (menus, battles...) keep 240 columns between black bars.
 */
#include <stdlib.h>
#include <string.h>

#include "../gpu_pc.h"
#include "hd_pc.h"

#include "global.h"
#include "fieldmap.h"
#include "main.h"
#include "overworld.h"

void PcGetFieldCameraTileOffset(u8 *x, u8 *y);

static struct {
    int dx, dy;      /* screen (0,0) -> pixel inside the view's metatile grid */
    s32 posX, posY;
    const struct MapLayout *layout;
} s_view;

static bool wide_tile(int bg, int x, int y, uint16_t *entry, int *px, int *py) {
    if (bg < 1 || bg > 3 || s_view.layout == NULL) return false;
    int gx = x + s_view.dx, gy = y + s_view.dy;
    int mx = gx >> 4, my = gy >> 4;      /* arithmetic shift: floor */
    s32 X = s_view.posX + mx, Y = s_view.posY + my;
    u16 id = MapGridGetMetatileIdAt(X, Y);
    if (id > NUM_METATILES_TOTAL) id = 0;
    const u16 *metatiles;
    if (id < NUM_METATILES_IN_PRIMARY) {
        metatiles = s_view.layout->primaryTileset->metatiles;
    } else {
        metatiles = s_view.layout->secondaryTileset->metatiles;
        id -= NUM_METATILES_IN_PRIMARY;
    }
    if (metatiles == NULL) return false;
    const u16 *tiles = metatiles + id * NUM_TILES_PER_METATILE;
    int ti = ((gy >> 3) & 1) * 2 + ((gx >> 3) & 1);
    u16 e = 0;
    switch (MapGridGetMetatileLayerTypeAt(X, Y)) {
    case METATILE_LAYER_TYPE_SPLIT:
        e = bg == 3 ? tiles[ti] : bg == 2 ? 0 : tiles[4 + ti];
        break;
    case METATILE_LAYER_TYPE_COVERED:
        e = bg == 3 ? tiles[ti] : bg == 2 ? tiles[4 + ti] : 0;
        break;
    default:   /* METATILE_LAYER_TYPE_NORMAL */
        e = bg == 3 ? 0x3014 : bg == 2 ? tiles[ti] : tiles[4 + ti];
        break;
    }
    *entry = e;
    *px = gx & 7;
    *py = gy & 7;
    return true;
}

void pc_wide_frame(void) {
    if (pc_gpu_side() == 0) return;
    bool on = gMain.callback2 == CB2_Overworld && gSaveBlock1Ptr != NULL && gMapHeader.mapLayout != NULL;
    if (on) {
        u8 tx, ty;
        PcGetFieldCameraTileOffset(&tx, &ty);
        int hofs = REG_BG1HOFS & 0x1FF, vofs = REG_BG1VOFS & 0x1FF;
        int dx = (hofs - 8 * tx) & 255, dy = (vofs - 8 * ty) & 255;
        s_view.dx = dx >= 128 ? dx - 256 : dx;
        s_view.dy = dy >= 128 ? dy - 256 : dy;
        s_view.posX = gSaveBlock1Ptr->pos.x;
        s_view.posY = gSaveBlock1Ptr->pos.y;
        s_view.layout = gMapHeader.mapLayout;
    }
    pc_gpu_set_wide_source(wide_tile);
    pc_gpu_set_wide_active(on);
}
