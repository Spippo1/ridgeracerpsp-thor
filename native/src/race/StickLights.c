/* StickLights.c: the race on the lights round the sticks, where a device has them. Like the vibration (PadRumble.c) it
 * only looks at the race and says each tick what it wants; a tick without a word gives the lights back to the system, so
 * menus, the pause, replays and the end of the game need nothing done.
 *
 * The countdown is red, red, red and green. Then the engine glows, amber and brighter with the revolutions and red in the
 * red zone. The nitrous is blue and flickers like its flame, and goes as the car slows; a short blue pulse says that a
 * bottle is full. A hit is a white flash, and a race won is gold. */
#include "race/StickLights.h"

#include <math.h>
#include <string.h>

#include "race/PadRumble.h"
#include "race/PlayerInputProxy.h"
#include "race/RidgeCarBase.h"
#include "rr/rr_math.h"
#include "rr/rr_os.h"
#include "sequence/InfoBase.h"

typedef struct Light {
    float r, g, b;
} Light;

static struct {
    float revs;                 /* follow the meter without its trembling */
    float hit, full;            /* fading away */
    uint8_t wasFull;            /* the bottles, a bit each */
    int32_t tick;
} s;

static Light Mix(Light a, Light b, float t)
{
    return (Light){ a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t };
}

static Light Dim(Light a, float k) { return (Light){ a.r * k, a.g * k, a.b * k }; }

static float Clamp01(float x) { return rr_minf(rr_maxf(x, 0.0f), 1.0f); }

/* 3, 2 and 1 begin 3000 apart, the 3 at -9000, and fade towards the next; GO begins at 0. False: not yet. */
static int Countdown(int32_t clock, Light *out)
{
    static const Light red = { 1.0f, 0.0f, 0.0f };

    if (clock < -9000)
        return 0;
    *out = Dim(red, 1.0f - 0.75f * (float)((clock + 9000) % 3000) / 3000.0f);
    return 1;
}

static Light Engine(const RaceInfo *r)
{
    static const Light low = { 1.0f, 0.32f, 0.0f }, high = { 1.0f, 0.14f, 0.0f }, red = { 1.0f, 0.0f, 0.0f };
    float x = 0.0f < r->topRevs ? Clamp01(r->rpm / r->topRevs) : 0.0f;

    s.revs += (x - s.revs) * 0.25f;
    if (0.0f < r->redZone && r->redZone <= r->rpm)
        return red;
    return Dim(Mix(low, high, s.revs), 0.22f + 0.5f * s.revs * s.revs);
}

void StepStickLights(void)
{
    static const Light blue = { 0.0f, 0.22f, 1.0f }, white = { 1.0f, 1.0f, 1.0f }, green = { 0.0f, 1.0f, 0.1f };
    static const Light gold = { 1.0f, 0.55f, 0.0f };
    const RaceInfo *r = g_raceInfoOwner;
    const CCarBufferPSP *c;
    uint8_t full = 0;
    Light a;
    float x;

    s.tick++;
    if (!PlayerDrives()) {
        if (r && r->playerCar && !r->replay && r->phase == RACE_FINISHED && r->position == 1) {
            a = Dim(gold, 0.65f + 0.35f * sinf((float)s.tick * 0.12f));
            os_lights(a.r, a.g, a.b);
        }
        s.revs = s.hit = s.full = 0.0f;
        return;
    }
    c = &r->playerCar->base;
    for (int32_t i = 0; i < 3; i++)
        full |= (uint8_t)((100.0f <= r->boostGauge[i]) << i);
    if (r->clock < 0) {
        s.wasFull = full;
        if (Countdown(r->clock, &a))
            os_lights(a.r, a.g, a.b);
        return;
    }

    a = Engine(r);
    if (r->clock < 4500)
        a = Mix(a, green, Clamp01((4500.0f - (float)r->clock) / 1500.0f));

    if (full & ~s.wasFull)
        s.full = 1.0f;
    s.wasFull = full;
    if (0.0f < s.full) {
        a = Mix(a, blue, s.full);
        s.full -= 1.0f / 30.0f;
    }

    x = c->boostState == 1 || c->boostState == 2 ? 1.0f : Clamp01(c->boostShare);
    if (c->boostState != 0 && 0.0f < x) {
        static const float flame[8] = { 1.0f, 0.62f, 0.86f, 0.55f, 0.95f, 0.7f, 1.0f, 0.6f };

        a = Mix(a, Dim(blue, flame[s.tick / 6 % 8]), x);
    }

    x = CarHitStrength(c);
    if (s.hit < x)
        s.hit = x;
    if (0.0f < s.hit) {
        a = Mix(a, white, Clamp01(s.hit));
        s.hit -= 1.0f / 20.0f;
    }
    os_lights(a.r, a.g, a.b);
}
