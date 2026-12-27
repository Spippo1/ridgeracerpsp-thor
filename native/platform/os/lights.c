/* lights.c: the lights round a handheld's sticks. The race says each tick what they show (os_lights, from
 * src/race/StickLights.c); in a tick without a word they are the system's again, as in rumble.c.
 *
 * A change costs the device a good deal more than a register: it starts a program each time (StickLights.java). So there
 * are ten a second at the most, and only of what can be told apart. A light is passed on as its colour at full strength
 * and how strong it is, because the device may have a few steps only, and a colour must not turn into another there.
 *
 * RR_LIGHTS_LOG=1 writes down what would be shown, also where there are no such lights; 2 as with a few steps. */
#include <math.h>
#include <stdlib.h>

#include "host/host.h"
#include "os/os_int.h"

enum { COLOUR_STEPS = 20, STRENGTH_STEPS = 24, CHANGE_TICKS = 6, READY = 1, COARSE = 3 };

static float   s_said[2][3];            /* for this tick */
static int     s_word;                  /* something was */
static int32_t s_shown[2] = { -1, -1 }; /* 0xSSRRGGBB, SS up to 100; -1 the system's */
static int     s_age;

static int logged(void)
{
    static int log = -1;
    if (log < 0)
        log = getenv("RR_LIGHTS_LOG") ? atoi(getenv("RR_LIGHTS_LOG")) : 0;
    return log;
}

static int can(void)
{
#ifdef __ANDROID__
    return host_lights_can();
#else
    return logged() == 2 ? COARSE : logged() ? READY : 0;
#endif
}

int os_lights_can(void)
{
    int c = can();
    return c == COARSE ? READY : c;
}

int os_lights_coarse(void) { return can() == COARSE; }

void os_lights(int stick, float r, float g, float b)
{
    s_said[stick][0] = r;
    s_said[stick][1] = g;
    s_said[stick][2] = b;
    s_word |= 1 << stick;
}

static void show(int32_t left, int32_t right)
{
    if (logged()) {
        if (left < 0)
            fprintf(stderr, "lights %u: the system's\n", os_frame_count());
        else
            fprintf(stderr, "lights %u: %06x %3d%%  %06x %3d%%\n", os_frame_count(), (unsigned)left & 0xffffff,
                    (int)(left >> 24), (unsigned)right & 0xffffff, (int)(right >> 24));
    }
#ifdef __ANDROID__
    host_lights(left, right);
#endif
    s_shown[0] = left;
    s_shown[1] = right;
    s_age = 0;
}

/* The strength in steps that look alike, finer in the dark. */
static int32_t packed(const float *said)
{
    float top = fminf(fmaxf(fmaxf(said[0], said[1]), said[2]), 1);
    float step = roundf(sqrtf(fmaxf(top, 0)) * STRENGTH_STEPS) / STRENGTH_STEPS;
    int32_t strength = (int32_t)(step * step * 100 + 0.5f), rgb = 0;
    int i;

    if (!strength)
        return 0;
    for (i = 0; i < 3; i++) {
        float x = fminf(fmaxf(said[i] / top, 0), 1);
        rgb = rgb << 8 | (int32_t)(roundf(x * COLOUR_STEPS) / COLOUR_STEPS * 255 + 0.5f);
    }
    return strength << 24 | rgb;
}

void os_lights_stop(void)
{
    s_word = 0;
    if (s_shown[0] >= 0)
        show(-1, -1);
}

void os_lights_frame(void)
{
    int32_t left, right;

    if (s_word != 3 || !os_view_lights() || !os_focused() || os_lights_can() != READY) {
        os_lights_stop();
        return;
    }
    s_word = 0;
    s_age++;
    left = packed(s_said[0]);
    right = packed(s_said[1]);
    if ((left != s_shown[0] || right != s_shown[1]) && (s_shown[0] < 0 || s_age >= CHANGE_TICKS))
        show(left, right);
}
