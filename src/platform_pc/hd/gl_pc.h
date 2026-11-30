/*
 * gl_pc.h - OpenGL presentation ("modern" style, config.ini [video]
 * renderer = opengl): the finished frame is a texture drawn through a
 * fragment shader, then to the window. Shaders ([video] shader):
 *   sharp   pixels stay square and crisp at any window size (no uneven
 *           pixels), with only a 1-pixel soft edge (default)
 *   lcd     the GBA screen look: each pixel shows its grid, colours a bit
 *           softer
 *   crt     scanlines and a slight phosphor mask
 *   smooth  bilinear
 *   nearest plain big pixels
 * Falls back to the SDL renderer when OpenGL 2.1 cannot be started.
 */
#ifndef PEM_GL_PC_H
#define PEM_GL_PC_H

#include <stdbool.h>
#include <stdint.h>

typedef struct SDL_Window SDL_Window;

/* Creates the context on the calling thread. vsync: swap interval 1. */
bool pc_gl_init(SDL_Window *win, const char *shader, bool vsync);
/* argb: tex_w x tex_h (the scaled/filtered frame); grid_w x grid_h: the
 * GBA pixel grid it shows (240 or wide x 160). Draws, letterboxed, and
 * swaps `repeat` times. */
void pc_gl_present(const uint32_t *argb, int tex_w, int tex_h, int grid_w, int grid_h, int repeat);
/* The last presented picture (window size), for screenshots; NULL if none. */
const uint32_t *pc_gl_last(int *w, int *h);
void pc_gl_shutdown(void);

#endif /* PEM_GL_PC_H */
