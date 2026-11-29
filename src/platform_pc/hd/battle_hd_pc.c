/*
 * battle_hd_pc.c - "modern" battle sprites: the Pokemon in battle are drawn
 * with the animated Black 2 / White 2 sprites (gen5_pc.c) instead of the
 * GBA pictures. Built with the game headers; changes nothing of the game:
 * at the start of each frame it looks at the battlers' sprites and tells
 * the renderer (gpu_pc.c) to draw their OAM entries from another picture.
 * Whatever the game does to a battler's sprite still shows: movement,
 * affine scaling/rotation, flicker, blending, palette effects (worked out
 * by comparing the sprite's live palette with its base palette).
 *
 * Kept on the GBA picture: Spinda (spots are drawn from the personality),
 * substitutes, species/forms missing from Black 2, anything outside the
 * battle screen.
 */
#include <stdlib.h>
#include <string.h>

#include "../gpu_pc.h"
#include "../hw_pc.h"
#include "../pc_hal.h"
#include "../platform_pc.h"
#include "gen5_pc.h"
#include "hd_pc.h"

#include "global.h"
#include "battle.h"
#include "battle_anim.h"
#include "battle_main.h"
#include "data.h"
#include "main.h"
#include "palette.h"
#include "pokemon.h"
#include "sprite.h"
#include "constants/species.h"

/* Canvas of one battler: ground point at (CX, CY). */
#define CW 176
#define CH 152
#define CX 88
#define CY 136

typedef struct {
    u8 spriteId;
    int entry;
    bool8 back, female, shiny;
    uint64_t start;
    uint8_t canvas[CW * CH];
    uint16_t pal[16];
} BattlerHd;

static BattlerHd s_hd[MAX_BATTLERS_COUNT];
static int s_rate = 2;         /* GBA frames per DS animation tick */
static int s_layout[4] = { 0, 0, 0, 0 };   /* opponent dx, dy, player dx, dy */
static bool s_inited;

static int env_int(const char *name, int def) {
    const char *v = getenv(name);
    return v && *v ? atoi(v) : def;
}

static void init_once(void) {
    if (s_inited) return;
    s_inited = true;
    s_rate = env_int("PEM_G5_RATE", pc_config_int("graphics", "battle_anim_rate", 2));
    if (s_rate < 1) s_rate = 1;
    s_layout[0] = env_int("PEM_G5_OPP_DX", 0);
    s_layout[1] = env_int("PEM_G5_OPP_DY", 6);
    s_layout[2] = env_int("PEM_G5_PLR_DX", 0);
    s_layout[3] = env_int("PEM_G5_PLR_DY", 8);
}

/* National dex number and DS form shown by a battler, or false. */
static bool shown_form(u8 battler, struct Pokemon *mon, int *national, int *form, u32 *personality, bool *shiny) {
    u16 species = GetMonData(mon, MON_DATA_SPECIES);
    u32 pers = GetMonData(mon, MON_DATA_PERSONALITY);
    u32 otId = GetMonData(mon, MON_DATA_OT_ID);
    if (gBattleSpritesDataPtr->battlerData[battler].transformSpecies != 0) {
        species = gBattleSpritesDataPtr->battlerData[battler].transformSpecies;
        pers = gTransformedPersonalities[battler];
    }
    if (species == SPECIES_NONE || species > NUM_SPECIES || species == SPECIES_EGG || species == SPECIES_SPINDA) {
        return false;
    }
    *national = SpeciesToNationalPokedexNum(species);
    *form = 0;
    if (species == SPECIES_UNOWN) *form = GET_UNOWN_LETTER(pers);
    else if (species == SPECIES_CASTFORM) *form = gBattleMonForms[battler] & 3;
    else if (species == SPECIES_DEOXYS) *form = 3;    /* Emerald shows the Speed Forme */
    *personality = pers;
    *shiny = IsShinyOtIdPersonality(otId, pers);
    return true;
}

/* Is this sprite showing a Pokemon picture (not a trainer)? */
static bool is_mon_sprite(const struct Sprite *s, u8 battler, u16 species) {
    if (GetBattlerSide(battler) == B_SIDE_PLAYER) return s->anims == gAnims_MonPic;
    return species <= NUM_SPECIES && s->anims == gMonFrontAnimsPtrTable[species];
}

/* Live palette = base palette blended toward something (fades, flashes,
 * tints): fitted per channel as live = a * base + b, then applied to the
 * HD palette. */
static void tint(const uint16_t *base, const volatile uint16_t *live, const uint16_t *hd, uint16_t *out) {
    bool same = true;
    for (int i = 1; i < 16; i++) {
        if ((base[i] & 0x7FFF) != (live[i] & 0x7FFF)) same = false;
    }
    if (same) {
        memcpy(out, hd, 16 * sizeof *out);
        return;
    }
    float a[3], b[3];
    for (int c = 0; c < 3; c++) {
        float sx = 0, sy = 0, sxx = 0, sxy = 0;
        int n = 15;
        for (int i = 1; i < 16; i++) {
            float x = (float)((base[i] >> (5 * c)) & 31), y = (float)((live[i] >> (5 * c)) & 31);
            sx += x;
            sy += y;
            sxx += x * x;
            sxy += x * y;
        }
        float var = sxx - sx * sx / n;
        if (var < 1.0f) {
            a[c] = 1.0f;
            b[c] = (sy - sx) / n;
        } else {
            a[c] = (sxy - sx * sy / n) / var;
            b[c] = (sy - a[c] * sx) / n;
        }
    }
    out[0] = 0;
    for (int i = 1; i < 16; i++) {
        uint16_t col = 0;
        for (int c = 0; c < 3; c++) {
            float v = a[c] * (float)((hd[i] >> (5 * c)) & 31) + b[c] + 0.5f;
            int iv = v < 0 ? 0 : v > 31 ? 31 : (int)v;
            col |= (uint16_t)(iv << (5 * c));
        }
        out[i] = col;
    }
}

static void frame(void) {
    PcObjOverride list[MAX_BATTLERS_COUNT];
    int n = 0;
    pc_wide_frame();
    pc_daynight_frame();
    if (!pc_hd_battle_sprites() || gMain.callback2 != BattleMainCB2 || gBattleSpritesDataPtr == NULL) {
        pc_gpu_set_obj_overrides(NULL, 0);
        return;
    }
    init_once();
    const volatile uint16_t *pal_ram = (const volatile uint16_t *)(uintptr_t)PC_PLTT_BASE;
    uint64_t now = pc_frame_count();
    for (u8 b = 0; b < gBattlersCount && b < MAX_BATTLERS_COUNT; b++) {
        BattlerHd *h = &s_hd[b];
        u8 id = gBattlerSpriteIds[b];
        if (id >= MAX_SPRITES) continue;
        struct Sprite *spr = &gSprites[id];
        if (!spr->inUse || gBattleSpritesDataPtr->battlerData[b].behindSubstitute) {
            h->entry = -1;
            continue;
        }
        bool back = GetBattlerSide(b) == B_SIDE_PLAYER;
        struct Pokemon *mon = back ? &gPlayerParty[gBattlerPartyIndexes[b]] : &gEnemyParty[gBattlerPartyIndexes[b]];
        u16 species = GetMonData(mon, MON_DATA_SPECIES);
        if (gBattleSpritesDataPtr->battlerData[b].transformSpecies != 0)
            species = gBattleSpritesDataPtr->battlerData[b].transformSpecies;
        int national, form;
        u32 pers;
        bool shiny;
        if (!is_mon_sprite(spr, b, species) || !shown_form(b, mon, &national, &form, &pers, &shiny)) {
            h->entry = -1;
            continue;
        }
        int entry = pc_g5_entry(national, form);
        if (entry < 0) {
            h->entry = -1;
            continue;
        }
        bool female = GetMonGender(mon) == MON_FEMALE;
        if (entry != h->entry || id != h->spriteId || back != h->back || female != h->female || shiny != h->shiny) {
            h->entry = entry;
            h->spriteId = id;
            h->back = back;
            h->female = female;
            h->shiny = shiny;
            h->start = now;
            pc_g5_palette(entry, shiny, h->pal);
        }
        uint32_t tick = (uint32_t)((now - h->start) / (uint64_t)s_rate);
        if (!pc_g5_render(entry, back, female, tick, h->canvas, CW, CH, CX, CY)) {
            h->entry = -1;
            continue;
        }
        PcObjOverride *o = &list[n++];
        memset(o, 0, sizeof *o);
        o->tile = spr->oam.tileNum;
        o->palbank = spr->oam.paletteNum;
        o->canvas = h->canvas;
        o->cw = CW;
        o->ch = CH;
        o->ax = CX;
        o->ay = CY;
        /* Ground point of the GBA picture: its feet are y_offset rows above
         * the bottom of the 64x64 frame; floating opponents are raised by
         * their elevation (the DS sprites are drawn floating already). */
        int yoff, elev = 0;
        if (back) {
            yoff = gMonBackPicCoords[species].y_offset;
        } else {
            yoff = gMonFrontPicCoords[species].y_offset;
            elev = species == SPECIES_CASTFORM ? 0 : gEnemyMonElevation[species];
        }
        o->anchor_dx = 0;
        o->anchor_dy = 32 - yoff + elev;
        o->screen_dx = back ? s_layout[2] : s_layout[0];
        o->screen_dy = back ? s_layout[3] : s_layout[1];
        /* Fainting opponent: the GBA slides it down and erases what goes below
         * its frame; do the same with the ground line. */
        o->clip_y = 0x7FFF;
        if (!back && spr->y2 >= 8) {
            int restCenter = spr->y + gSpriteCoordOffsetY;   /* centre without y2 */
            o->clip_y = restCenter + o->anchor_dy + o->screen_dy + 1;
        }
        uint16_t base[16];
        memcpy(base, &gPlttBufferUnfaded[0x100 + 16 * spr->oam.paletteNum], sizeof base);
        tint(base, pal_ram + 256 + spr->oam.paletteNum * 16, h->pal, o->pal);
    }
    pc_gpu_set_obj_overrides(list, n);
}

void pc_battle_hd_install(void) {
    pc_gpu_set_frame_callback(frame);
}
