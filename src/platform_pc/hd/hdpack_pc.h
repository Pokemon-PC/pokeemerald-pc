/* hdpack_pc.h - HD packs (see hdpack_pc.c for the index format). */
#ifndef PEM_HDPACK_PC_H
#define PEM_HDPACK_PC_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* XXH64 (the fingerprint shared with the modding platform). */
uint64_t pc_xxh64(const void *data, size_t len, uint64_t seed);

/* Loads <hd_dir>/hd_index.tsv; true if there is anything to replace (or a
 * dump was asked for). Needs config.ini; call before pc_video_init. */
bool pc_hdpack_init(void);
bool pc_hdpack_active(void);
/* Pass on the scaled frame (video_pc.c), before the text pass. */
void pc_hdpack_pass(const uint32_t *argb, int w, int h, uint32_t *out, int scale);

#endif /* PEM_HDPACK_PC_H */
