/* lights.c: the lights round a handheld's sticks. The race says each tick what they show (os_lights, from
 * src/race/StickLights.c); in a tick without a word they are the system's again, as in rumble.c.
 *
 * A change costs the device a good deal more than a register: it starts a program each time (StickLights.java). So there
 * are ten a second at the most, and only of colours that can be told apart. RR_LIGHTS_LOG=1 writes down what would be
 * shown, also where there are no such lights. */
#include <math.h>
#include <stdlib.h>

#include "host/host.h"
#include "os/os_int.h"

enum { STEPS = 20, CHANGE_TICKS = 6 };

static float s_said[3];                 /* for this tick */
static int   s_word;                    /* something was */
static int   s_shown = -1;              /* 0xRRGGBB; -1 the system's */
static int   s_age;

static int logged(void)
{
    static int log = -1;
    if (log < 0)
        log = getenv("RR_LIGHTS_LOG") != NULL;
    return log;
}

int os_lights_can(void)
{
#ifdef __ANDROID__
    return host_lights_can();
#else
    return logged() ? 1 : 0;
#endif
}

void os_lights(float r, float g, float b)
{
    s_said[0] = r;
    s_said[1] = g;
    s_said[2] = b;
    s_word = 1;
}

static void show(int rgb)
{
    if (logged()) {
        if (rgb < 0)
            fprintf(stderr, "lights %u: the system's\n", os_frame_count());
        else
            fprintf(stderr, "lights %u: %06x\n", os_frame_count(), (unsigned)rgb);
    }
#ifdef __ANDROID__
    host_lights(rgb);
#endif
    s_shown = rgb;
    s_age = 0;
}

void os_lights_stop(void)
{
    s_word = 0;
    if (s_shown >= 0)
        show(-1);
}

void os_lights_frame(void)
{
    int i, rgb = 0;

    if (!s_word || !os_view_lights() || !os_focused() || os_lights_can() != 1) {
        os_lights_stop();
        return;
    }
    s_word = 0;
    s_age++;
    for (i = 0; i < 3; i++) {
        float x = fminf(fmaxf(s_said[i], 0), 1);
        rgb = rgb << 8 | (int)(roundf(x * STEPS) / STEPS * 255 + 0.5f);
    }
    if (rgb != s_shown && (s_shown < 0 || s_age >= CHANGE_TICKS))
        show(rgb);
}
