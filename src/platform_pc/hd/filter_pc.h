/*
 * filter_pc.h - smoothing filters for the finished frame (config.ini
 * [video] filter = none | smooth | scale2x | xbr; "modern" style only).
 */
#ifndef PEM_FILTER_PC_H
#define PEM_FILTER_PC_H

#include <stdbool.h>
#include <stdint.h>

typedef enum {
    PC_FILTER_NONE,      /* sharp pixels (nearest) */
    PC_FILTER_LINEAR,    /* bilinear scaling by the GPU */
    PC_FILTER_SCALE2X,   /* EPX / Scale2x, twice: 4x */
    PC_FILTER_XBR,       /* xBR (Hyllian), twice: 4x */
} PcFilter;

PcFilter pc_filter_from_name(const char *name);
/* Size factor of the filter output (1 or 4). */
int pc_filter_scale(PcFilter f);
/* src: w x h ARGB; dst: (w*scale) x (h*scale); scale = pc_filter_scale(f),
 * or 4 for PC_FILTER_NONE/LINEAR (sharp pixels made bigger). */
void pc_filter_apply(PcFilter f, const uint32_t *src, int w, int h, uint32_t *dst, int scale);

#endif /* PEM_FILTER_PC_H */
