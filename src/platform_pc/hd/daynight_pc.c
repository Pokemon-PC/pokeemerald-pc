/*
 * daynight_pc.c - day and night ("modern" style, config.ini [graphics]
 * day_night = 1): outdoors in the overworld, the picture is graded by the
 * game's own clock (the cartridge RTC plus the save's time offset, read the
 * way RtcCalcLocalTime() does, into a local variable: no game variable is
 * written). Dawn pink, day as on the GBA, dusk orange, night blue. Text
 * windows and menus (BG0) stay as they are; indoors, caves, battles and
 * other screens are never graded. PEM_HOUR=h.h forces the hour (tests).
 */
#include <stdlib.h>
#include <string.h>

#include "../gpu_pc.h"
#include "../pc_hal.h"
#include "hd_pc.h"

#include "global.h"
#include "main.h"
#include "overworld.h"
#include "rtc.h"
#include "siirtc.h"

/* Hour -> red/green/blue multipliers (256 = unchanged), with a little blue
 * lift at night so shadows do not turn black. */
typedef struct { float hour; uint16_t mul[3]; int16_t add[3]; } Key;
static const Key kKeys[] = {
    { 0.0f,  { 120, 135, 200 }, { 0, 0, 2 } },
    { 4.5f,  { 120, 135, 200 }, { 0, 0, 2 } },
    { 6.0f,  { 235, 195, 205 }, { 1, 0, 0 } },
    { 8.0f,  { 256, 256, 256 }, { 0, 0, 0 } },
    { 17.0f, { 256, 256, 256 }, { 0, 0, 0 } },
    { 18.5f, { 256, 205, 165 }, { 1, 0, 0 } },
    { 20.0f, { 165, 150, 205 }, { 0, 0, 1 } },
    { 21.5f, { 120, 135, 200 }, { 0, 0, 2 } },
    { 24.0f, { 120, 135, 200 }, { 0, 0, 2 } },
};

static int s_enabled = -1;
static float s_forced = -1.0f;
static float s_hour;
static uint32_t s_last;

static float game_hour(void) {
    struct SiiRtcInfo rtc;
    struct Time t;
    RtcGetInfo(&rtc);
    RtcCalcTimeDifference(&rtc, &t, &gSaveBlock2Ptr->localTimeOffset);
    int h = t.hours % 24;
    if (h < 0) h += 24;
    return (float)h + (float)t.minutes / 60.0f;
}

void pc_daynight_frame(void) {
    if (s_enabled < 0) {
        const char *e = getenv("PEM_DAY_NIGHT");
        s_enabled = pc_hd_modern() && ((e && *e) ? atoi(e) : pc_config_int("graphics", "day_night", 1));
        const char *f = getenv("PEM_HOUR");
        if (f && *f) s_forced = (float)atof(f);
    }
    bool on = s_enabled && gMain.callback2 == CB2_Overworld && gSaveBlock2Ptr != NULL &&
              IsMapTypeOutdoors(gMapHeader.mapType);
    if (!on) {
        pc_gpu_set_tint(false, NULL, NULL);
        return;
    }
    /* The clock is read once a second (60 frames). */
    uint32_t now = (uint32_t)pc_frame_count();
    if (s_last == 0 || now - s_last >= 60) {
        s_last = now ? now : 1;
        s_hour = s_forced >= 0.0f ? s_forced : game_hour();
    }
    int k = 0;
    while (k + 1 < (int)(sizeof kKeys / sizeof kKeys[0]) - 1 && s_hour >= kKeys[k + 1].hour) k++;
    const Key *a = &kKeys[k], *b = &kKeys[k + 1];
    float f = (s_hour - a->hour) / (b->hour - a->hour);
    if (f < 0) f = 0;
    if (f > 1) f = 1;
    uint16_t mul[3];
    int16_t add[3];
    for (int c = 0; c < 3; c++) {
        mul[c] = (uint16_t)(a->mul[c] + (b->mul[c] - a->mul[c]) * f + 0.5f);
        add[c] = (int16_t)(a->add[c] + (b->add[c] - a->add[c]) * f + (a->add[c] <= b->add[c] ? 0.5f : -0.5f));
    }
    bool identity = mul[0] == 256 && mul[1] == 256 && mul[2] == 256 && !add[0] && !add[1] && !add[2];
    pc_gpu_set_tint(!identity, mul, add);
}
