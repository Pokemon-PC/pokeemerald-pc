/*
 * config_pc.c - config.ini next to the executable.
 *
 * Created with the defaults (and comments) on first launch, so players can
 * edit it. Environment variables (PEM_SCALE, PEM_MUTE...) still win, for
 * tests. Format: [section] then key=value; ';' or '#' start a comment.
 */
#include "pc_hal.h"
#include "platform_pc.h"

#include <SDL.h>
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_ENTRIES 64

typedef struct {
    char section[32];
    char key[32];
    char value[128];
} Entry;

static Entry s_entries[MAX_ENTRIES];
static int s_count;
static bool s_loaded;
static char s_path[1024];

static const char kDefault[] =
    "; Pokemon Emerald (PC) - configuration\n"
    "; Key names are SDL key names: X, Z, Return, Backspace, Left Shift, Space, Up...\n"
    "; Several keys for one button: separate them with commas (A = X, Space).\n"
    "\n"
    "[game]\n"
    "language = auto    ; en, fr, or auto (French if your own French ROM is found)\n"
    "rom =              ; your French Emerald ROM (default: a .gba next to the game)\n"
    "; folder holding your ROMs, searched when no ROM sits next to the game: the\n"
    "; French Emerald ROM is picked from its header (code BPEF), whatever its name.\n"
    "; Example: rom_dir = D:\\Games\\roms   (empty: not used)\n"
    "rom_dir =\n"
    "\n"
    "[graphics]\n"
    "; original = the GBA graphics, exactly as on the cartridge\n"
    "; modern   = improved graphics (each part falls back to the GBA one when\n"
    ";            what it needs is missing)\n"
    "style = modern\n"
    "; modern: animated battle sprites of Black 2 / White 2, taken from your own\n"
    "; Black 2 or White 2 ROM (.nds, next to the game or in rom_dir) at first\n"
    "; launch and kept in pc_data/gen5 (never shared)\n"
    "battle_sprites = 1\n"
    "gen5_rom =         ; that ROM, if it is somewhere else\n"
    "hd_text = 1        ; modern: text drawn sharp at the window's resolution (TrueType font)\n"
    "day_night = 1      ; modern: outdoors, light follows the game's clock (dawn, dusk, night)\n"
    "hd_dir = mods/hd   ; modern: HD packs (hd_index.tsv, made by the mod manager)\n"
    "hd_text_font =     ; .ttf/.otf font for it (default: the system's, e.g. Segoe UI)\n"
    "\n"
    "[video]\n"
    "scale = 3          ; window size: 240x160 times this\n"
    "fullscreen = 0     ; 1 = start in full screen (F11 or Alt+Enter toggles)\n"
    "; modern style: none (sharp pixels), smooth (bilinear), scale2x or xbr\n"
    "filter = none\n"
    "renderer = opengl  ; modern style: opengl (shaders below) or sdl\n"
    "shader = sharp     ; opengl: sharp (crisp, even pixels), lcd (GBA screen), crt, smooth, nearest\n"
    "smooth = 1         ; modern style: in step with a 60 Hz (120, 240...) display, no tearing or judder\n"
    "widescreen = 0     ; modern style: 1 = 16:9 (wider view of the map; menus and battles keep 3:2)\n"
    "\n"
    "[audio]\n"
    "mute = 0\n"
    "volume = 100       ; 0..100\n"
    "\n"
    "[keys]\n"
    "A = X\n"
    "B = Z\n"
    "Start = Return\n"
    "Select = Backspace\n"
    "Up = Up\n"
    "Down = Down\n"
    "Left = Left\n"
    "Right = Right\n"
    "L = A\n"
    "R = S\n";

static void trim(char *s) {
    char *e = s + strlen(s);
    while (e > s && isspace((unsigned char)e[-1])) {
        *--e = '\0';
    }
    char *b = s;
    while (isspace((unsigned char)*b)) {
        b++;
    }
    memmove(s, b, strlen(b) + 1);
}

static void parse(const char *text) {
    char section[32] = "";
    const char *p = text;
    while (*p && s_count < MAX_ENTRIES) {
        char line[256];
        size_t n = strcspn(p, "\r\n");
        if (n >= sizeof line) {
            n = sizeof line - 1;
        }
        memcpy(line, p, n);
        line[n] = '\0';
        p += n;
        while (*p == '\r' || *p == '\n') {
            p++;
        }
        char *c = strpbrk(line, ";#");
        if (c) {
            *c = '\0';
        }
        trim(line);
        if (line[0] == '[') {
            char *end = strchr(line, ']');
            if (end) {
                *end = '\0';
                snprintf(section, sizeof section, "%s", line + 1);
                trim(section);
            }
            continue;
        }
        char *eq = strchr(line, '=');
        if (!eq) {
            continue;
        }
        *eq = '\0';
        Entry *e = &s_entries[s_count++];
        snprintf(e->section, sizeof e->section, "%s", section);
        snprintf(e->key, sizeof e->key, "%s", line);
        snprintf(e->value, sizeof e->value, "%s", eq + 1);
        trim(e->key);
        trim(e->value);
    }
}

static void load(void) {
    if (s_loaded) {
        return;
    }
    s_loaded = true;
    char *base = SDL_GetBasePath();
    snprintf(s_path, sizeof s_path, "%sconfig.ini", base ? base : "");
    SDL_free(base);
    FILE *f = fopen(s_path, "rb");
    if (!f) {
        f = fopen(s_path, "wb");
        if (f) {
            fputs(kDefault, f);
            fclose(f);
            pc_log("config: created %s", s_path);
        }
        parse(kDefault);
        return;
    }
    static char text[16384];
    size_t len = fread(text, 1, sizeof text - 1, f);
    fclose(f);
    text[len] = '\0';
    parse(text);
    pc_log("config: %s", s_path);
}

const char *pc_config_get(const char *section, const char *key, const char *def) {
    load();
    for (int i = 0; i < s_count; i++) {
        if (SDL_strcasecmp(s_entries[i].section, section) == 0 && SDL_strcasecmp(s_entries[i].key, key) == 0) {
            return s_entries[i].value;
        }
    }
    return def;
}

int pc_config_int(const char *section, const char *key, int def) {
    const char *v = pc_config_get(section, key, NULL);
    return v && *v ? atoi(v) : def;
}
