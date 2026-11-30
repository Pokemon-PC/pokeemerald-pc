/*
 * gl_pc.c - OpenGL 2.1 presentation (see gl_pc.h). Functions are loaded
 * through SDL_GL_GetProcAddress (no link-time OpenGL dependency). The frame
 * is drawn into a framebuffer object the size of the window, then blitted
 * to the window: the FBO also gives screenshots of what the player sees.
 *
 * "sharp" is the sharp-bilinear method (Themaister, public domain): inside
 * each source pixel the colour is flat, only a band of one output pixel at
 * its border is interpolated, so pixels stay crisp and evenly sized at any
 * non-integer scale.
 */
#include "gl_pc.h"

#include "../platform_pc.h"

#include <SDL.h>
#include <stdlib.h>
#include <string.h>

/* ---- the GL subset we use ---------------------------------------------- */
typedef unsigned int GLenum, GLuint, GLbitfield;
typedef int GLint, GLsizei;
typedef float GLfloat;
typedef char GLchar;
typedef unsigned char GLboolean;
#define GL_TEXTURE_2D 0x0DE1
#define GL_TEXTURE_MIN_FILTER 0x2801
#define GL_TEXTURE_MAG_FILTER 0x2800
#define GL_TEXTURE_WRAP_S 0x2802
#define GL_TEXTURE_WRAP_T 0x2803
#define GL_CLAMP_TO_EDGE 0x812F
#define GL_LINEAR 0x2601
#define GL_NEAREST 0x2600
#define GL_RGBA 0x1908
#define GL_BGRA 0x80E1
#define GL_UNSIGNED_BYTE 0x1401
#define GL_UNSIGNED_INT_8_8_8_8_REV 0x8367
#define GL_COLOR_BUFFER_BIT 0x4000
#define GL_TRIANGLE_STRIP 0x0005
#define GL_FLOAT 0x1406
#define GL_FRAGMENT_SHADER 0x8B30
#define GL_VERTEX_SHADER 0x8B31
#define GL_COMPILE_STATUS 0x8B81
#define GL_LINK_STATUS 0x8B82
#define GL_FRAMEBUFFER 0x8D40
#define GL_READ_FRAMEBUFFER 0x8CA8
#define GL_DRAW_FRAMEBUFFER 0x8CA9
#define GL_COLOR_ATTACHMENT0 0x8CE0
#define GL_FRAMEBUFFER_COMPLETE 0x8CD5
#define GL_TEXTURE0 0x84C0

#define GL_FUNCS(X) \
    X(void, Viewport, (GLint, GLint, GLsizei, GLsizei)) \
    X(void, ClearColor, (GLfloat, GLfloat, GLfloat, GLfloat)) \
    X(void, Clear, (GLbitfield)) \
    X(void, GenTextures, (GLsizei, GLuint *)) \
    X(void, DeleteTextures, (GLsizei, const GLuint *)) \
    X(void, BindTexture, (GLenum, GLuint)) \
    X(void, TexParameteri, (GLenum, GLenum, GLint)) \
    X(void, TexImage2D, (GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, const void *)) \
    X(void, TexSubImage2D, (GLenum, GLint, GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, const void *)) \
    X(void, DrawArrays, (GLenum, GLint, GLsizei)) \
    X(void, ReadPixels, (GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, void *)) \
    X(void, ActiveTexture, (GLenum)) \
    X(GLuint, CreateShader, (GLenum)) \
    X(void, ShaderSource, (GLuint, GLsizei, const GLchar *const *, const GLint *)) \
    X(void, CompileShader, (GLuint)) \
    X(void, GetShaderiv, (GLuint, GLenum, GLint *)) \
    X(void, GetShaderInfoLog, (GLuint, GLsizei, GLsizei *, GLchar *)) \
    X(GLuint, CreateProgram, (void)) \
    X(void, AttachShader, (GLuint, GLuint)) \
    X(void, BindAttribLocation, (GLuint, GLuint, const GLchar *)) \
    X(void, LinkProgram, (GLuint)) \
    X(void, GetProgramiv, (GLuint, GLenum, GLint *)) \
    X(void, UseProgram, (GLuint)) \
    X(GLint, GetUniformLocation, (GLuint, const GLchar *)) \
    X(void, Uniform1i, (GLint, GLint)) \
    X(void, Uniform2f, (GLint, GLfloat, GLfloat)) \
    X(void, EnableVertexAttribArray, (GLuint)) \
    X(void, VertexAttribPointer, (GLuint, GLint, GLenum, GLboolean, GLsizei, const void *)) \
    X(void, GenFramebuffers, (GLsizei, GLuint *)) \
    X(void, DeleteFramebuffers, (GLsizei, const GLuint *)) \
    X(void, BindFramebuffer, (GLenum, GLuint)) \
    X(void, FramebufferTexture2D, (GLenum, GLenum, GLenum, GLuint, GLint)) \
    X(GLenum, CheckFramebufferStatus, (GLenum)) \
    X(void, BlitFramebuffer, (GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLbitfield, GLenum))

#ifdef _WIN32
#define GLAPIENTRY __stdcall
#else
#define GLAPIENTRY
#endif
#define DECL(ret, name, args) static ret (GLAPIENTRY *gl##name) args;
GL_FUNCS(DECL)

static SDL_GLContext s_ctx;
static SDL_Window *s_win;
static GLuint s_prog, s_tex, s_fbo, s_fbo_tex;
static int s_tex_w, s_tex_h, s_fbo_w, s_fbo_h;
static GLint s_u_tex, s_u_tex_size, s_u_out_size, s_u_grid;
static uint32_t *s_last;
static int s_last_w, s_last_h;
static bool s_want_last;

/* ---- shaders ------------------------------------------------------------ */

static const char kVert[] =
    "#version 120\n"
    "attribute vec2 pos;\n"
    "varying vec2 uv;\n"
    "void main() { uv = vec2(pos.x * 0.5 + 0.5, 0.5 - pos.y * 0.5); gl_Position = vec4(pos, 0.0, 1.0); }\n";

static const char kHead[] =
    "#version 120\n"
    "uniform sampler2D tex;\n"
    "uniform vec2 tex_size;\n"   /* texture size in texels */
    "uniform vec2 out_size;\n"   /* output size in pixels */
    "uniform vec2 grid;\n"       /* GBA pixel grid (240 x 160...) */
    "varying vec2 uv;\n";

static const char kSharp[] =
    "void main() {\n"
    "  vec2 texel = uv * tex_size;\n"
    "  vec2 scale = max(floor(out_size / tex_size), vec2(1.0));\n"
    "  vec2 range = 0.5 - 0.5 / scale;\n"
    "  vec2 d = fract(texel) - 0.5;\n"
    "  vec2 f = (d - clamp(d, -range, range)) * scale + 0.5;\n"
    "  gl_FragColor = texture2D(tex, (floor(texel) + f) / tex_size);\n"
    "}\n";

static const char kLcd[] =
    "void main() {\n"
    "  vec2 p = uv * grid;\n"
    "  vec3 c = texture2D(tex, uv).rgb;\n"
    "  vec2 cell = fract(p);\n"
    "  vec2 px = grid / out_size;\n"   /* one output pixel, in grid cells */
    "  vec2 edge = smoothstep(vec2(0.0), px * 1.5, cell) * smoothstep(vec2(0.0), px * 1.5, 1.0 - cell);\n"
    "  float g = mix(0.72, 1.0, edge.x * edge.y);\n"
    "  c = pow(c, vec3(1.08)) * 0.97 + 0.02;\n"   /* GBA LCD: a little softer */
    "  gl_FragColor = vec4(c * g, 1.0);\n"
    "}\n";

static const char kCrt[] =
    "void main() {\n"
    "  vec2 p = uv * grid;\n"
    "  vec3 c = texture2D(tex, (floor(p) + 0.5) / grid).rgb;\n"
    "  float y = fract(p.y) - 0.5;\n"
    "  float scan = exp(-y * y * 10.0);\n"
    "  float m = mod(floor(uv.x * out_size.x), 3.0);\n"
    "  vec3 mask = m < 1.0 ? vec3(1.0, 0.82, 0.82) : m < 2.0 ? vec3(0.82, 1.0, 0.82) : vec3(0.82, 0.82, 1.0);\n"
    "  gl_FragColor = vec4(c * mask * mix(0.55, 1.15, scan), 1.0);\n"
    "}\n";

static const char kPlain[] =
    "void main() { gl_FragColor = texture2D(tex, uv); }\n";

static GLuint compile(GLenum type, const char *a, const char *b) {
    GLuint sh = glCreateShader(type);
    const GLchar *src[2] = { a, b ? b : "" };
    glShaderSource(sh, 2, src, NULL);
    glCompileShader(sh);
    GLint ok = 0;
    glGetShaderiv(sh, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[1024];
        glGetShaderInfoLog(sh, sizeof log, NULL, log);
        pc_warn("gl: shader: %s", log);
        return 0;
    }
    return sh;
}

/* ---- setup -------------------------------------------------------------- */

static bool s_linear;

bool pc_gl_init(SDL_Window *win, const char *shader, bool vsync) {
    s_win = win;
    s_ctx = SDL_GL_CreateContext(win);
    if (s_ctx == NULL) {
        pc_warn("gl: no OpenGL context: %s", SDL_GetError());
        return false;
    }
    SDL_GL_MakeCurrent(win, s_ctx);
    bool ok = true;
#define LOAD(ret, name, args) \
    gl##name = (ret (GLAPIENTRY *) args)SDL_GL_GetProcAddress("gl" #name); \
    if (gl##name == NULL) { pc_warn("gl: missing gl" #name); ok = false; }
    GL_FUNCS(LOAD)
    if (!ok) {
        pc_gl_shutdown();
        return false;
    }
    const char *body = kSharp;
    s_linear = true;
    if (shader && strcmp(shader, "lcd") == 0) body = kLcd, s_linear = false;
    else if (shader && strcmp(shader, "crt") == 0) body = kCrt, s_linear = false;
    else if (shader && strcmp(shader, "smooth") == 0) body = kPlain, s_linear = true;
    else if (shader && strcmp(shader, "nearest") == 0) body = kPlain, s_linear = false;
    GLuint vs = compile(GL_VERTEX_SHADER, kVert, NULL), fs = compile(GL_FRAGMENT_SHADER, kHead, body);
    if (!vs || !fs) {
        pc_gl_shutdown();
        return false;
    }
    s_prog = glCreateProgram();
    glAttachShader(s_prog, vs);
    glAttachShader(s_prog, fs);
    glBindAttribLocation(s_prog, 0, "pos");
    glLinkProgram(s_prog);
    GLint linked = 0;
    glGetProgramiv(s_prog, GL_LINK_STATUS, &linked);
    if (!linked) {
        pc_warn("gl: program does not link");
        pc_gl_shutdown();
        return false;
    }
    s_u_tex = glGetUniformLocation(s_prog, "tex");
    s_u_tex_size = glGetUniformLocation(s_prog, "tex_size");
    s_u_out_size = glGetUniformLocation(s_prog, "out_size");
    s_u_grid = glGetUniformLocation(s_prog, "grid");
    glGenTextures(1, &s_tex);
    glGenFramebuffers(1, &s_fbo);
    glGenTextures(1, &s_fbo_tex);
    SDL_GL_SetSwapInterval(vsync ? 1 : 0);
    const char *o = getenv("PEM_SHOT_OUTPUT");
    s_want_last = o && *o && *o != '0';
    pc_log("video: OpenGL, shader %s", shader && *shader ? shader : "sharp");
    return true;
}

void pc_gl_shutdown(void) {
    if (s_ctx) SDL_GL_DeleteContext(s_ctx);
    s_ctx = NULL;
    free(s_last);
    s_last = NULL;
}

/* ---- drawing ------------------------------------------------------------ */

void pc_gl_present(const uint32_t *argb, int tex_w, int tex_h, int grid_w, int grid_h, int repeat) {
    if (s_ctx == NULL) return;
    int ww, wh;
    SDL_GL_GetDrawableSize(s_win, &ww, &wh);
    if (ww < 1 || wh < 1) return;
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, s_tex);
    if (tex_w != s_tex_w || tex_h != s_tex_h) {
        s_tex_w = tex_w;
        s_tex_h = tex_h;
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, tex_w, tex_h, 0, GL_BGRA, GL_UNSIGNED_INT_8_8_8_8_REV, argb);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, s_linear ? GL_LINEAR : GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, s_linear ? GL_LINEAR : GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    } else {
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, tex_w, tex_h, GL_BGRA, GL_UNSIGNED_INT_8_8_8_8_REV, argb);
    }
    /* Window-sized FBO. */
    if (ww != s_fbo_w || wh != s_fbo_h) {
        s_fbo_w = ww;
        s_fbo_h = wh;
        glBindTexture(GL_TEXTURE_2D, s_fbo_tex);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, ww, wh, 0, GL_BGRA, GL_UNSIGNED_BYTE, NULL);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glBindFramebuffer(GL_FRAMEBUFFER, s_fbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, s_fbo_tex, 0);
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) pc_warn("gl: framebuffer incomplete");
        glBindTexture(GL_TEXTURE_2D, s_tex);
    }
    /* Letterbox: keep the grid's aspect ratio. */
    float aspect = (float)grid_w / (float)grid_h;
    int vw = ww, vh = (int)(ww / aspect + 0.5f);
    if (vh > wh) {
        vh = wh;
        vw = (int)(wh * aspect + 0.5f);
    }
    int vx = (ww - vw) / 2, vy = (wh - vh) / 2;
    glBindFramebuffer(GL_FRAMEBUFFER, s_fbo);
    glViewport(0, 0, ww, wh);
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    glViewport(vx, vy, vw, vh);
    glUseProgram(s_prog);
    glUniform1i(s_u_tex, 0);
    glUniform2f(s_u_tex_size, (float)tex_w, (float)tex_h);
    glUniform2f(s_u_out_size, (float)vw, (float)vh);
    glUniform2f(s_u_grid, (float)grid_w, (float)grid_h);
    static const GLfloat quad[] = { -1, -1, 1, -1, -1, 1, 1, 1 };
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, 0, 0, quad);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    if (s_want_last) {
        if (s_last_w != ww || s_last_h != wh) {
            free(s_last);
            s_last = malloc((size_t)ww * wh * 4);
            s_last_w = ww;
            s_last_h = wh;
        }
        if (s_last) {
            glReadPixels(0, 0, ww, wh, GL_BGRA, GL_UNSIGNED_INT_8_8_8_8_REV, s_last);
            /* GL rows go bottom-up. */
            for (int y = 0; y < wh / 2; y++) {
                uint32_t *a = s_last + (size_t)y * ww, *b = s_last + (size_t)(wh - 1 - y) * ww;
                for (int x = 0; x < ww; x++) {
                    uint32_t t = a[x];
                    a[x] = b[x];
                    b[x] = t;
                }
            }
        }
    }
    glBindFramebuffer(GL_READ_FRAMEBUFFER, s_fbo);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
    for (int k = 0; k < (repeat < 1 ? 1 : repeat); k++) {
        glBlitFramebuffer(0, 0, ww, wh, 0, 0, ww, wh, GL_COLOR_BUFFER_BIT, GL_NEAREST);
        SDL_GL_SwapWindow(s_win);
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

const uint32_t *pc_gl_last(int *w, int *h) {
    *w = s_last_w;
    *h = s_last_h;
    return s_last;
}
