/* StickLights.c: the race on the lights round the sticks, where a device has them. Like the vibration (PadRumble.c) it
 * only looks at the race and says each tick what it wants; a tick without a word gives the lights back to the system, so
 * menus, the pause, replays and the end of the game need nothing done.
 *
 * The sticks are the panel's two gauges, on the sides where the second screen has them. The left one is the nitrous: dark
 * without any, then the colour of the bottle that was filled last, yellow, orange or red. The right one is the speedometer:
 * the colour of the car's dial, which the game changes with the headlights, at night and in tunnels; the faster the car
 * the brighter, and red in the red zone.
 *
 * Both together are the race's events: the countdown, red, red, red and green; the nitrous burning, blue and flickering
 * like its flame; a hit, a white flash; and over the line gold, silver or bronze, or gold for a new best time. */
#include "race/StickLights.h"

#include <math.h>
#include <string.h>

#include "race/PadRumble.h"
#include "race/PlayerInputProxy.h"
#include "race/Race2DMeters.h"
#include "race/RidgeCarBase.h"
#include "rr/rr_math.h"
#include "rr/rr_os.h"
#include "sequence/InfoBase.h"
#include "sequence/InfoLaps.h"
#include "system/DataBase.h"

typedef struct Light {
    float r, g, b;
} Light;

enum { LEFT = 0, RIGHT = 1, BOTTLES = 3, TIME_ATTACK = 2 /* RaceInfo.sequenceNumber */ };

/* Of lights, not of a screen: their green is strong. White is at half its strength, so that a hit stands out. */
#define WHITE  { 0.5f, 0.5f, 0.5f }
#define AMBER  { 0.85f, 0.34f, 0.0f }
#define YELLOW { 0.85f, 0.51f, 0.0f }
#define ORANGE { 0.85f, 0.21f, 0.0f }
#define AZURE  { 0.0f, 0.42f, 0.85f }
#define TEAL   { 0.0f, 0.85f, 0.38f }
#define CREAM  { 0.85f, 0.51f, 0.17f }
#define GREEN  { 0.17f, 0.85f, 0.0f }
#define RED    { 0.85f, 0.0f, 0.0f }

/* The dials by meter type (g_meterLayouts), without and with the headlights. Where the picture is grey or white in the
   light, white; where it only turns white in the dark, the colour of its figures. */
static const Light s_dial[METER_TYPES][2] = {
    { WHITE, AMBER },  { WHITE, AMBER }, { WHITE, AZURE },  { WHITE, AZURE },  { WHITE, TEAL },  { WHITE, YELLOW },
    { WHITE, YELLOW }, { WHITE, AMBER }, { WHITE, ORANGE }, { WHITE, AMBER },  { WHITE, AMBER }, { WHITE, AZURE },
    { WHITE, AZURE },  { WHITE, TEAL },  { WHITE, YELLOW }, { WHITE, YELLOW }, { WHITE, AMBER }, { WHITE, ORANGE },
    { WHITE, CREAM },  { GREEN, RED },   { YELLOW, YELLOW }, { WHITE, AZURE },
};
static const Light s_bottle[BOTTLES] = { { 1.0f, 0.6f, 0.0f }, { 1.0f, 0.25f, 0.0f }, { 1.0f, 0.0f, 0.0f } };

static struct {
    float speed, night;                 /* follow the meter and the headlights, softly */
    float hit, fill;                    /* fading away */
    int32_t filled[BOTTLES];            /* when; 0 it is not full */
    int32_t tick;
    int32_t home, place;                /* ticks since the line, and what was won */
} s;

static Light Mix(Light a, Light b, float t)
{
    return (Light){ a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t };
}

static Light Dim(Light a, float k) { return (Light){ a.r * k, a.g * k, a.b * k }; }

static float Clamp01(float x) { return rr_minf(rr_maxf(x, 0.0f), 1.0f); }

static void Show(Light left, Light right)
{
    os_lights(LEFT, left.r, left.g, left.b);
    os_lights(RIGHT, right.r, right.g, right.b);
}

/* 3, 2 and 1 begin 3000 apart, the 3 at -9000, and fade towards the next; GO begins at 0. False: not yet. */
static int Countdown(int32_t clock, Light *out)
{
    static const Light red = { 1.0f, 0.0f, 0.0f };

    if (clock < -9000)
        return 0;
    *out = Dim(red, 1.0f - 0.75f * (float)((clock + 9000) % 3000) / 3000.0f);
    return 1;
}

/* Which bottles are full, and since when. */
static void LookAtBottles(const RaceInfo *r, int quietly)
{
    for (int32_t i = 0; i < BOTTLES; i++) {
        if (r->boostGauge[i] < 100.0f) {
            s.filled[i] = 0;
        } else if (!s.filled[i]) {
            s.filled[i] = s.tick;
            s.fill = quietly ? 0.0f : 1.0f;
        }
    }
}

static Light Nitrous(const RaceInfo *r)
{
    int32_t last = 0, next = 0;

    for (int32_t i = 1; i < BOTTLES; i++) {
        if (s.filled[last] <= s.filled[i])
            last = i;
        if (r->boostGauge[next] < r->boostGauge[i])
            next = i;
    }
    if (s.filled[last])
        return Dim(s_bottle[last], 0.5f + 0.5f * s.fill);
    /* none: a first glimmer of the one being filled, where there are steps enough for one */
    if (os_lights_coarse() || r->boostGauge[next] <= 0.0f)
        return (Light){ 0.0f, 0.0f, 0.0f };
    return Dim(s_bottle[next], 0.2f * Clamp01(r->boostGauge[next] * 0.01f));
}

static Light Dial(const RaceInfo *r)
{
    static const Light red = { 1.0f, 0.0f, 0.0f };
    int type = (uint8_t)*CDataBase_Get(&g_carDataBase, "PanelType", r->car.name, 0, 0);
    const Light *dial = s_dial[type < METER_TYPES ? type : 0];
    float k;

    s.speed += (Clamp01(r->speed / 260.0f) - s.speed) * 0.2f;
    s.night += rr_minf(rr_maxf((r->playerCar->base.lamp ? 1.0f : 0.0f) - s.night, -1.0f / 20.0f), 1.0f / 20.0f);
    if (0.0f < r->redZone && r->redZone <= r->rpm)
        return red;
    /* with a few steps only, a fade would jump: moving or not */
    k = os_lights_coarse() ? (r->speed < 5.0f ? 0.4f : 1.0f) : 0.05f + 0.95f * s.speed * sqrtf(s.speed);
    return Dim(Mix(dial[0], dial[1], s.night), k);
}

/* Over the line: gold, silver, bronze; against the clock gold for a new best. False: nothing won. */
static int Won(const RaceInfo *r, Light *out)
{
    static const Light medal[3] = { { 1.0f, 0.55f, 0.0f }, { 0.75f, 0.85f, 1.0f }, { 0.7f, 0.16f, 0.02f } };

    /* the places are settled a moment after the line */
    if (s.home < 12 && ++s.home == 12)
        s.place = r->sequenceNumber == TIME_ATTACK ? (r->newGhost ? 0 : 3) : r->position;
    if (s.home < 12 || s.place < 0 || 3 <= s.place)
        return 0;
    *out = Dim(medal[s.place], 0.65f + 0.35f * sinf((float)s.tick * 0.12f));
    return 1;
}

void StepStickLights(void)
{
    static const Light blue = { 0.0f, 0.2f, 1.0f }, white = { 1.0f, 1.0f, 1.0f }, green = { 0.0f, 1.0f, 0.1f };
    const RaceInfo *r = g_raceInfoOwner;
    const CCarBufferPSP *c;
    Light a, b;
    float x;

    s.tick++;
    if (!r || !r->playerCar || r->replay) {
        memset(&s, 0, sizeof s);
        return;
    }
    c = &r->playerCar->base;
    if (c->finishRecorded == FINISH_DONE) {
        if (Won(r, &a)) {
            Show(a, a);
            return;
        }
    } else {
        s.home = 0;
        if (!PlayerDrives())
            return;
    }
    LookAtBottles(r, r->clock < 0);
    if (r->clock < 0) {
        s.speed = s.hit = 0.0f;
        s.night = c->lamp ? 1.0f : 0.0f;
        if (Countdown(r->clock, &a))
            Show(a, a);
        return;
    }

    a = Nitrous(r);
    b = Dial(r);
    s.fill = rr_maxf(s.fill - 1.0f / 30.0f, 0.0f);
    if (r->clock < 4500) {
        x = Clamp01((4500.0f - (float)r->clock) / 1500.0f);
        a = Mix(a, green, x);
        b = Mix(b, green, x);
    }

    x = c->boostState == 1 || c->boostState == 2 ? 1.0f : Clamp01(c->boostShare);
    if (c->boostState != 0 && 0.0f < x) {
        static const float flame[8] = { 1.0f, 0.62f, 0.86f, 0.55f, 0.95f, 0.7f, 1.0f, 0.6f };
        Light burning = Dim(blue, flame[s.tick / 6 % 8]);

        a = Mix(a, burning, x);
        b = Mix(b, burning, x);
    }

    x = CarHitStrength(c);
    if (s.hit < x)
        s.hit = x;
    if (0.0f < s.hit) {
        a = Mix(a, white, Clamp01(s.hit));
        b = Mix(b, white, Clamp01(s.hit));
        s.hit -= 1.0f / 20.0f;
    }
    Show(a, b);
}
