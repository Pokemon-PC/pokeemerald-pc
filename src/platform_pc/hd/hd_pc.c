/* hd_pc.c - graphics style settings (see hd_pc.h). */
#include "hd_pc.h"

#include "gen5_pc.h"
#include "../pc_hal.h"
#include "../platform_pc.h"

#include <stdlib.h>
#include <string.h>

static bool s_modern, s_battle;

void pc_hd_init(void) {
    const char *style = getenv("PEM_GFX");
    if (style == NULL || !*style) style = pc_config_get("graphics", "style", "modern");
    s_modern = strcmp(style, "original") != 0 && strcmp(style, "gba") != 0;
    s_battle = false;
    if (s_modern && pc_config_int("graphics", "battle_sprites", 1)) {
        s_battle = pc_g5_init();
    }
    pc_log("graphics: %s%s", s_modern ? "modern" : "original (GBA)",
           s_modern ? (s_battle ? ", Black 2 / White 2 battle sprites" : ", GBA battle sprites") : "");
}

bool pc_hd_modern(void) { return s_modern; }
bool pc_hd_battle_sprites(void) { return s_battle; }
