/*
 * hd_pc.h - "Original (GBA)" or "Modern" graphics, config.ini [graphics].
 *
 *   style = modern | original     (PEM_GFX overrides it)
 *   battle_sprites = 1            (modern: Black 2 / White 2 battle sprites)
 *
 * Original draws exactly what the cartridge draws. Modern only changes how
 * things look, never the game: every improvement falls back to the GBA
 * graphics when what it needs is missing (no Black 2 / White 2 ROM...).
 */
#ifndef PEM_HD_PC_H
#define PEM_HD_PC_H

#include <stdbool.h>

/* Reads the settings and prepares what they need (first launch: extracts
 * the battle sprites from the player's ROM). Call once before the game. */
void pc_hd_init(void);
bool pc_hd_modern(void);
bool pc_hd_battle_sprites(void);   /* modern + enabled + sprites available */

/* Game side (battle_hd_pc.c): hooks the renderer. */
void pc_battle_hd_install(void);
/* Game side (wide_pc.c): each frame, says whether the wide-screen sides
 * show the overworld and where the map is. */
void pc_wide_frame(void);
/* Game side (daynight_pc.c): day/night grading outdoors, each frame. */
void pc_daynight_frame(void);
/* Game side (text_hd_pc.c): high-resolution text, if enabled. */
void pc_text_hd_init(void);

#endif /* PEM_HD_PC_H */
