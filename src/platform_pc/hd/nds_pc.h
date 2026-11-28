/*
 * nds_pc.h - reading files out of the player's own Nintendo DS ROM:
 * the cartridge file system (FNT/FAT), NARC archives and LZ10/LZ11.
 *
 * Used by the "modern" graphics to take the Black 2 / White 2 battle sprites
 * from the player's ROM at first launch. Nothing of the DS game is shipped.
 */
#ifndef PEM_NDS_PC_H
#define PEM_NDS_PC_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct {
    void *f;              /* FILE * */
    char code[5];         /* game code from the header, e.g. "IREO" */
    uint32_t fnt, fnt_size, fat, fat_size;
} PcNdsRom;

/* Opens path if it is a DS ROM whose game code starts with one of codes (a
 * list of codes or prefixes, "IRE,IRDO"); NULL codes = any DS ROM. */
bool pc_nds_open(PcNdsRom *rom, const char *path, const char *codes);
void pc_nds_close(PcNdsRom *rom);
/* Reads a file of the ROM by its path ("a/0/0/4"). malloc'd, NULL if absent. */
uint8_t *pc_nds_read(PcNdsRom *rom, const char *path, size_t *len);

/* Searches dir for a DS ROM (*.nds) with one of codes; fills path. */
bool pc_nds_find_in_dir(const char *dir, const char *codes, char *path, size_t n);

/* NARC: number of members and the bounds of member i inside narc. */
int pc_narc_count(const uint8_t *narc, size_t len);
const uint8_t *pc_narc_member(const uint8_t *narc, size_t len, int i, size_t *mlen);

/* LZ10/LZ11 (first byte 0x10/0x11): malloc'd output. Anything else is
 * copied as is. */
uint8_t *pc_lz_decompress(const uint8_t *src, size_t len, size_t *out_len);

#endif /* PEM_NDS_PC_H */
