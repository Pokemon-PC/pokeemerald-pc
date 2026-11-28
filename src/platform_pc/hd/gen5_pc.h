/*
 * gen5_pc.h - animated Pokemon battle sprites of Black 2 / White 2, taken
 * from the player's own ROM (archive a/0/0/4) at first launch and kept in
 * the local data folder (pc_data/gen5/pokegra.bin), never shipped.
 *
 * Each sprite is drawn the way the DS draws it: a sheet of body parts,
 * cells (groups of DS OAM pieces), cell animations (frames of index,
 * rotation, scale, translation), multi-cells placing up to ~20 animated
 * cells, and a multi-cell animation choosing which multi-cell to show.
 * The origin of a multi-cell is the Pokemon's ground point (under its feet,
 * or under it for those that float).
 */
#ifndef PEM_GEN5_PC_H
#define PEM_GEN5_PC_H

#include <stdbool.h>
#include <stdint.h>

/* Loads pc_data/gen5/pokegra.bin, extracting it first from a Black 2 /
 * White 2 ROM (next to the game, in the working folder or in rom_dir) when
 * missing. false if no sprites are available (the game then keeps the GBA
 * sprites). Safe to call more than once. */
bool pc_g5_init(void);
bool pc_g5_available(void);

/* Entry of the archive for a national dex number and a form (0 = base);
 * -1 if the archive has no sprite for it. Forms follow the DS order (Unown
 * 1..27 = B..Z, !, ?; Castform 1..3 = sun, rain, snow; Deoxys 1..3 =
 * attack, defense, speed). */
int pc_g5_entry(int national, int form);
bool pc_g5_has_female(int entry, bool back);

/* 16 colours, BGR555 (index 0 = transparent). */
void pc_g5_palette(int entry, bool shiny, uint16_t out[16]);

/* Draws the sprite at time tick (DS animation ticks) into canvas (cw x ch
 * colour indices, cleared first) with the ground point at (ox, oy). */
bool pc_g5_render(int entry, bool back, bool female, uint32_t tick,
                  uint8_t *canvas, int cw, int ch, int ox, int oy);

/* Bounding box of the opaque pixels of the first frame, relative to the
 * ground point (for placing the sprite). */
bool pc_g5_bounds(int entry, bool back, int *x0, int *y0, int *x1, int *y1);

#endif /* PEM_GEN5_PC_H */
