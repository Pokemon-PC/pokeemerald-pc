/*
 * video_pc.c - SDL window, keyboard and gamepad.
 *
 * Default keys (same as mGBA): arrows, X = A, Z = B, A = L, S = R,
 * Enter = Start, Backspace = Select. F11 or Alt+Enter = fullscreen.
 * Any SDL game controller works too (Nintendo layout).
 * PEM_HEADLESS=1: no window (tests). PEM_SCALE=n: window size.
 */
#include "pc_hal.h"

#include "hw_pc.h"
#include "platform_pc.h"
#include "gpu_pc.h"
#include "hd/filter_pc.h"
#include "hd/gl_pc.h"
#include "hd/hdpack_pc.h"

#include <SDL.h>
#include <stdlib.h>
#include <string.h>

enum {
    KEY_A = 0x001, KEY_B = 0x002, KEY_SELECT = 0x004, KEY_START = 0x008,
    KEY_RIGHT = 0x010, KEY_LEFT = 0x020, KEY_UP = 0x040, KEY_DOWN = 0x080,
    KEY_R = 0x100, KEY_L = 0x200,
};

/* Keyboard bindings, from the [keys] section of config.ini. */
static struct { SDL_Scancode code; uint16_t gba; } s_key_map[64];
static int s_key_count;

static void load_key_map(void) {
    static const struct { const char *name; uint16_t gba; const char *def; } kButtons[] = {
        { "A", KEY_A, "X" }, { "B", KEY_B, "Z" }, { "Start", KEY_START, "Return" },
        { "Select", KEY_SELECT, "Backspace" }, { "Up", KEY_UP, "Up" }, { "Down", KEY_DOWN, "Down" },
        { "Left", KEY_LEFT, "Left" }, { "Right", KEY_RIGHT, "Right" }, { "L", KEY_L, "A" },
        { "R", KEY_R, "S" },
    };
    s_key_count = 0;
    for (unsigned b = 0; b < sizeof kButtons / sizeof kButtons[0]; b++) {
        char list[128];
        snprintf(list, sizeof list, "%s", pc_config_get("keys", kButtons[b].name, kButtons[b].def));
        for (char *tok = strtok(list, ","); tok; tok = strtok(NULL, ",")) {
            while (*tok == ' ') tok++;
            char *end = tok + strlen(tok);
            while (end > tok && end[-1] == ' ') *--end = '\0';
            SDL_Scancode code = SDL_GetScancodeFromName(tok);
            if (code == SDL_SCANCODE_UNKNOWN) {
                pc_warn("config: unknown key name '%s' for %s", tok, kButtons[b].name);
                continue;
            }
            if (s_key_count < (int)(sizeof s_key_map / sizeof s_key_map[0])) {
                s_key_map[s_key_count].code = code;
                s_key_map[s_key_count].gba = kButtons[b].gba;
                s_key_count++;
            }
        }
    }
}

static SDL_Window *s_win;
static SDL_Renderer *s_ren;
static SDL_Texture *s_tex;
static SDL_GameController *s_pad;
static bool s_headless, s_quit;
static uint16_t (*s_override)(uint64_t);
static void (*s_frame_hook)(uint64_t, const uint32_t *);
/* Smoothing filter (modern style): output of the last presented frame. */
static PcFilter s_filter;
static uint32_t *s_out;
static int s_out_w = PC_GBA_WIDTH, s_out_h = PC_GBA_HEIGHT;
/* OpenGL presentation (modern): the context is made at the first present,
 * on the game's thread; if it fails, the SDL renderer takes over. */
static bool s_gl, s_gl_pending, s_gl_vsync;
static char s_gl_shader[32] = "sharp";
static int s_in_w = PC_GBA_WIDTH;   /* rendered width (wide screen: more) */
static bool s_out_wanted;   /* headless: filter only when shots ask for it */
/* Smooth mode: presented in step with the display (vsync), one game frame
 * per refresh (or per k refreshes on 120/180/240 Hz screens). */
static double s_sync_hz;    /* 0: the game paces itself with a timer */
static int s_repeat = 1;
double pc_video_frame_rate(void) { return s_sync_hz; }
/* High-resolution pass (text drawn with a TTF font), run on the scaled
 * frame; needs a scaled output (4x at least). */
static PcHiresPass s_hires;
static int s_scale = 1;
static bool s_reconfigure;
void pc_video_set_hires_pass(PcHiresPass fn) {
    s_hires = fn;
    s_reconfigure = true;   /* output size changes: done at the next present */
}
/* True while presenting really waits for the display (not minimised). */
bool pc_video_synced(void) {
    return s_sync_hz > 0 && s_win && !(SDL_GetWindowFlags(s_win) & (SDL_WINDOW_MINIMIZED | SDL_WINDOW_HIDDEN));
}

static void setup_filter(void) {
    const char *f = getenv("PEM_FILTER");
    if (f == NULL || !*f) f = pc_config_get("video", "filter", "none");
    const char *style = getenv("PEM_GFX");
    if (style == NULL || !*style) style = pc_config_get("graphics", "style", "modern");
    bool modern = strcmp(style, "original") != 0 && strcmp(style, "gba") != 0;
    s_filter = modern ? pc_filter_from_name(f) : PC_FILTER_NONE;
    /* Wide screen (16:9): 22 more columns on each side, 284 x 160. */
    const char *w = getenv("PEM_WIDE");
    int wide = (w && *w) ? atoi(w) : pc_config_int("video", "widescreen", 0);
    pc_gpu_set_side(modern && wide ? 22 : 0);
    s_in_w = pc_gpu_out_width();
    int k = pc_filter_scale(s_filter);
    static bool packs_tried;
    if (modern && !packs_tried) {
        packs_tried = true;
        pc_hdpack_init();
    }
    if (modern && (s_hires || pc_hdpack_active()) && k < 4) k = 4;
    s_scale = k;
    s_out_w = s_in_w * k;
    s_out_h = PC_GBA_HEIGHT * k;
    free(s_out);
    s_out = malloc((size_t)s_out_w * s_out_h * 4);
    const char *o = getenv("PEM_SHOT_OUTPUT");
    const char *dump = getenv("PEM_HD_DUMP");   /* the HD pass must run to record tiles */
    s_out_wanted = (o && *o && *o != '0') || (dump && *dump);
}

const uint32_t *pc_video_output(int *w, int *h) {
    if (s_gl) {
        const uint32_t *p = pc_gl_last(w, h);
        if (p) return p;
    }
    *w = s_out_w;
    *h = s_out_h;
    return s_out;
}

void pc_input_set_override(uint16_t (*fn)(uint64_t)) { s_override = fn; }
void pc_video_set_frame_hook(void (*fn)(uint64_t, const uint32_t *)) { s_frame_hook = fn; }
bool pc_quit_requested(void) { return s_quit; }

bool pc_video_init(void) {
    const char *h = getenv("PEM_HEADLESS");
    s_headless = h && *h && *h != '0';
    setup_filter();
    if (s_headless) {
        return true;
    }
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER) != 0) {
        pc_warn("SDL_Init: %s", SDL_GetError());
        return false;
    }
    int scale = pc_config_int("video", "scale", 3);
    const char *s = getenv("PEM_SCALE");
    if (s && atoi(s) > 0) {
        scale = atoi(s);
    }
    if (scale < 1) {
        scale = 1;
    }
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "nearest");
    /* Renderer: opengl (modern style, default) or sdl. PEM_HIDDEN=1: a
     * hidden window (tests of the real presentation, no window shown). */
    const char *gstyle = getenv("PEM_GFX");
    if (gstyle == NULL || !*gstyle) gstyle = pc_config_get("graphics", "style", "modern");
    bool gmodern = strcmp(gstyle, "original") != 0 && strcmp(gstyle, "gba") != 0;
    const char *rd = getenv("PEM_RENDERER");
    if (rd == NULL || !*rd) rd = pc_config_get("video", "renderer", "opengl");
    const char *sh = getenv("PEM_SHADER");
    if (sh == NULL || !*sh) sh = pc_config_get("video", "shader", "sharp");
    snprintf(s_gl_shader, sizeof s_gl_shader, "%s", sh);
    s_gl_pending = gmodern && strcmp(rd, "opengl") == 0;
    const char *hid = getenv("PEM_HIDDEN");
    Uint32 wflags = SDL_WINDOW_RESIZABLE | (s_gl_pending ? SDL_WINDOW_OPENGL : 0) |
                    ((hid && *hid && *hid != '0') ? SDL_WINDOW_HIDDEN : 0);
    int win_w = s_in_w * scale, win_h = PC_GBA_HEIGHT * scale;
    const char *ws = getenv("PEM_WINSIZE");   /* tests: any window size, e.g. 1620x1080 */
    if (ws && sscanf(ws, "%dx%d", &win_w, &win_h) != 2) {
        win_w = s_in_w * scale;
        win_h = PC_GBA_HEIGHT * scale;
    }
    s_win = SDL_CreateWindow("Pokemon Emerald", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                             win_w, win_h, wflags);
    if (!s_win && s_gl_pending) {
        s_gl_pending = false;
        s_win = SDL_CreateWindow("Pokemon Emerald", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                 s_in_w * scale, PC_GBA_HEIGHT * scale, wflags & ~(Uint32)SDL_WINDOW_OPENGL);
    }
    if (!s_win) {
        pc_warn("SDL_CreateWindow: %s", SDL_GetError());
        return false;
    }
    /* Smooth (modern style): if the display runs at a multiple of ~60 Hz. */
    const char *sm = getenv("PEM_SMOOTH");
    int smooth = (sm && *sm) ? atoi(sm) : pc_config_int("video", "smooth", 1);
    const char *style = getenv("PEM_GFX");
    if (style == NULL || !*style) style = pc_config_get("graphics", "style", "modern");
    if (strcmp(style, "original") == 0 || strcmp(style, "gba") == 0) smooth = 0;
    SDL_DisplayMode dm;
    int refresh = 0;
    if (smooth && SDL_GetCurrentDisplayMode(SDL_GetWindowDisplayIndex(s_win), &dm) == 0) refresh = dm.refresh_rate;
    for (int k = 1; refresh > 0 && k <= 4; k++) {
        double hz = (double)refresh / k;
        if (hz > 58.5 && hz < 61.5) {
            s_sync_hz = hz;
            s_repeat = k;
            break;
        }
    }
    if (s_gl_pending) {
        s_gl_vsync = s_sync_hz > 0;
        if (s_sync_hz > 0) pc_log("video: smooth, %d Hz display, %.2f game frames/s", refresh, s_sync_hz);
        if (pc_config_int("video", "fullscreen", 0)) SDL_SetWindowFullscreen(s_win, SDL_WINDOW_FULLSCREEN_DESKTOP);
        load_key_map();
        return true;   /* OpenGL starts at the first present */
    }
    s_ren = s_sync_hz > 0 ? SDL_CreateRenderer(s_win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC) : NULL;
    if (s_ren) {
        pc_log("video: smooth, %d Hz display, %.2f game frames/s", refresh, s_sync_hz);
    } else {
        s_sync_hz = 0;
        s_repeat = 1;
        s_ren = SDL_CreateRenderer(s_win, -1, SDL_RENDERER_ACCELERATED);
    }
    if (!s_ren) {
        s_ren = SDL_CreateRenderer(s_win, -1, SDL_RENDERER_SOFTWARE);
    }
    SDL_RenderSetLogicalSize(s_ren, s_in_w, PC_GBA_HEIGHT);
    SDL_RenderSetIntegerScale(s_ren, SDL_FALSE);
    s_tex = SDL_CreateTexture(s_ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING,
                              s_out_w, s_out_h);
    if (s_tex && s_filter == PC_FILTER_LINEAR) {
        SDL_SetTextureScaleMode(s_tex, SDL_ScaleModeLinear);
    }
    if (pc_config_int("video", "fullscreen", 0)) {
        SDL_SetWindowFullscreen(s_win, SDL_WINDOW_FULLSCREEN_DESKTOP);
    }
    load_key_map();
    return s_tex != NULL;
}

void pc_video_present(const uint32_t *argb) {
    if (s_frame_hook) {
        s_frame_hook(pc_frame_count(), argb);
    }
    if (s_reconfigure) {
        s_reconfigure = false;
        setup_filter();
        if (s_tex) {
            SDL_DestroyTexture(s_tex);
            s_tex = SDL_CreateTexture(s_ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, s_out_w, s_out_h);
            if (s_tex && s_filter == PC_FILTER_LINEAR) SDL_SetTextureScaleMode(s_tex, SDL_ScaleModeLinear);
        }
    }
    if (s_out && (!s_headless || s_out_wanted)) {
        pc_filter_apply(s_filter, argb, s_in_w, PC_GBA_HEIGHT, s_out, s_scale);
        if (s_scale > 1) pc_hdpack_pass(argb, s_in_w, PC_GBA_HEIGHT, s_out, s_scale);
        if (s_hires && s_scale > 1) s_hires(argb, s_in_w, PC_GBA_HEIGHT, s_out, s_scale);
    }
    if (s_headless) {
        return;
    }
    if (s_gl_pending) {
        s_gl_pending = false;
        s_gl = pc_gl_init(s_win, s_gl_shader, s_gl_vsync);
        if (!s_gl) {   /* fall back to the SDL renderer */
            pc_warn("video: OpenGL unavailable, SDL renderer");
            s_ren = SDL_CreateRenderer(s_win, -1, SDL_RENDERER_ACCELERATED | (s_gl_vsync ? SDL_RENDERER_PRESENTVSYNC : 0));
            if (!s_ren) s_ren = SDL_CreateRenderer(s_win, -1, SDL_RENDERER_SOFTWARE);
            if (!s_ren) s_sync_hz = 0;
            if (s_ren) {
                SDL_RenderSetLogicalSize(s_ren, s_in_w, PC_GBA_HEIGHT);
                s_tex = SDL_CreateTexture(s_ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, s_out_w, s_out_h);
            }
        }
    }
    if (s_gl) {
        pc_gl_present(s_out ? s_out : argb, s_out ? s_out_w : s_in_w, s_out ? s_out_h : PC_GBA_HEIGHT,
                      s_in_w, PC_GBA_HEIGHT, s_repeat);
        return;
    }
    if (!s_tex) {
        return;
    }
    SDL_UpdateTexture(s_tex, NULL, s_out ? s_out : argb, s_out_w * 4);
    for (int k = 0; k < s_repeat; k++) {
        SDL_RenderClear(s_ren);
        SDL_RenderCopy(s_ren, s_tex, NULL, NULL);
        SDL_RenderPresent(s_ren);
    }
}

static uint16_t keyboard_keys(void) {
    const uint8_t *k = SDL_GetKeyboardState(NULL);
    uint16_t keys = 0;
    for (int i = 0; i < s_key_count; i++) {
        if (!k[s_key_map[i].code]) {
            continue;
        }
        /* Alt+Enter is the full-screen toggle, not Start. */
        if (s_key_map[i].code == SDL_SCANCODE_RETURN && (SDL_GetModState() & KMOD_ALT)) {
            continue;
        }
        keys |= s_key_map[i].gba;
    }
    return keys;
}

static uint16_t pad_keys(void) {
    if (!s_pad) {
        return 0;
    }
    uint16_t keys = 0;
    /* Nintendo layout: east = A, south = B. */
    if (SDL_GameControllerGetButton(s_pad, SDL_CONTROLLER_BUTTON_B)) keys |= KEY_A;
    if (SDL_GameControllerGetButton(s_pad, SDL_CONTROLLER_BUTTON_A)) keys |= KEY_B;
    if (SDL_GameControllerGetButton(s_pad, SDL_CONTROLLER_BUTTON_BACK)) keys |= KEY_SELECT;
    if (SDL_GameControllerGetButton(s_pad, SDL_CONTROLLER_BUTTON_START)) keys |= KEY_START;
    if (SDL_GameControllerGetButton(s_pad, SDL_CONTROLLER_BUTTON_DPAD_RIGHT)) keys |= KEY_RIGHT;
    if (SDL_GameControllerGetButton(s_pad, SDL_CONTROLLER_BUTTON_DPAD_LEFT)) keys |= KEY_LEFT;
    if (SDL_GameControllerGetButton(s_pad, SDL_CONTROLLER_BUTTON_DPAD_UP)) keys |= KEY_UP;
    if (SDL_GameControllerGetButton(s_pad, SDL_CONTROLLER_BUTTON_DPAD_DOWN)) keys |= KEY_DOWN;
    if (SDL_GameControllerGetButton(s_pad, SDL_CONTROLLER_BUTTON_RIGHTSHOULDER)) keys |= KEY_R;
    if (SDL_GameControllerGetButton(s_pad, SDL_CONTROLLER_BUTTON_LEFTSHOULDER)) keys |= KEY_L;
    int lx = SDL_GameControllerGetAxis(s_pad, SDL_CONTROLLER_AXIS_LEFTX);
    int ly = SDL_GameControllerGetAxis(s_pad, SDL_CONTROLLER_AXIS_LEFTY);
    if (lx > 16000) keys |= KEY_RIGHT;
    if (lx < -16000) keys |= KEY_LEFT;
    if (ly > 16000) keys |= KEY_DOWN;
    if (ly < -16000) keys |= KEY_UP;
    return keys;
}

uint16_t pc_input_poll(void) {
    if (!s_headless) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            switch (e.type) {
            case SDL_QUIT:
                s_quit = true;
                break;
            case SDL_KEYDOWN:
                if (e.key.keysym.sym == SDLK_F11 ||
                    (e.key.keysym.sym == SDLK_RETURN && (e.key.keysym.mod & KMOD_ALT))) {
                    bool fs = SDL_GetWindowFlags(s_win) & SDL_WINDOW_FULLSCREEN_DESKTOP;
                    SDL_SetWindowFullscreen(s_win, fs ? 0 : SDL_WINDOW_FULLSCREEN_DESKTOP);
                }
                break;
            case SDL_CONTROLLERDEVICEADDED:
                if (!s_pad) {
                    s_pad = SDL_GameControllerOpen(e.cdevice.which);
                }
                break;
            case SDL_CONTROLLERDEVICEREMOVED:
                if (s_pad && e.cdevice.which == SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(s_pad))) {
                    SDL_GameControllerClose(s_pad);
                    s_pad = NULL;
                }
                break;
            default:
                break;
            }
        }
    }
    if (s_override) {
        return s_override(pc_frame_count());
    }
    if (s_headless) {
        return 0;
    }
    uint16_t keys = keyboard_keys() | pad_keys();
    /* The GBA d-pad cannot report opposite directions at once. */
    if ((keys & (KEY_LEFT | KEY_RIGHT)) == (KEY_LEFT | KEY_RIGHT)) keys &= (uint16_t)~(KEY_LEFT | KEY_RIGHT);
    if ((keys & (KEY_UP | KEY_DOWN)) == (KEY_UP | KEY_DOWN)) keys &= (uint16_t)~(KEY_UP | KEY_DOWN);
    return keys;
}

void pc_video_shutdown(void) {
    if (s_pad) SDL_GameControllerClose(s_pad);
    if (s_gl) pc_gl_shutdown();
    s_gl = false;
    if (s_tex) SDL_DestroyTexture(s_tex);
    if (s_ren) SDL_DestroyRenderer(s_ren);
    if (s_win) SDL_DestroyWindow(s_win);
    s_pad = NULL;
    s_tex = NULL;
    s_ren = NULL;
    s_win = NULL;
    if (!s_headless) {
        SDL_QuitSubSystem(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER);
    }
}
