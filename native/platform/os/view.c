/* view.c: the window's view: its size in pixels and the field of view, given to rr_view between
 * ticks, and settings.cfg in the save folder, which keeps the field of view, full screen, whether
 * the pictures a second are shown and whether controllers vibrate. */
#include <math.h>
#include <stdlib.h>

#include "host/host.h"
#include "os/os_int.h"
#include "rr/rr_view.h"

#define TOUCH_RACE 0.78f        /* a race's display on a phone: of the size that fills it from top to bottom */

static float s_fov = 1.0f, s_kept_fov = 1.0f;   /* in use; as the file has it */
static int   s_full, s_kept_full;
static int   s_fps, s_kept_fps;
static int   s_shakes = 1, s_kept_shakes = 1;
static int   s_second = 1, s_kept_second = 1;
static int   s_scenery = 1, s_kept_scenery = 1;
static int   s_lights = 1, s_kept_lights = 1;
static int   s_fov_changed;             /* by the player: --fov alone changes nothing in the file */
static int   s_opened;
static int   s_far, s_kept_far;         /* the far chase camera */
static int   s_w = 960, s_h = 544;

static void settings_path(char out[1200]) { snprintf(out, 1200, "%s/settings.cfg", host_save_dir()); }

void os_view_init(void)
{
    char path[1200], line[256], key[64], value[64];
    FILE *f;
    settings_path(path);
    if ((f = host_fopen(path, "r")) != NULL) {
        while (fgets(line, sizeof line, f)) {
            if (sscanf(line, " %63[a-z_] = %63s", key, value) != 2)
                continue;
            if (!strcmp(key, "fov") && atof(value) > 0)
                s_fov = (float)atof(value);
            else if (!strcmp(key, "fullscreen"))
                s_full = atoi(value) != 0;
            else if (!strcmp(key, "fps"))
                s_fps = atoi(value) != 0;
            else if (!strcmp(key, "vibration"))
                s_shakes = atoi(value) != 0;
            else if (!strcmp(key, "second_screen"))
                s_second = atoi(value) != 0;
            else if (!strcmp(key, "far_scenery"))
                s_scenery = atoi(value) != 0;
            else if (!strcmp(key, "far_camera"))
                s_far = atoi(value) != 0;
            else if (!strcmp(key, "stick_lights"))
                s_lights = atoi(value) != 0;
        }
        fclose(f);
    }
    s_kept_fov = s_fov;
    s_kept_full = s_full;
    s_kept_fps = s_fps;
    s_kept_shakes = s_shakes;
    s_kept_second = s_second;
    s_kept_scenery = s_scenery;
    s_kept_lights = s_lights;
    s_kept_far = s_far;
    if (os_args.fov > 0)
        s_fov = os_args.fov;
    if (os_args.win_w) {
        s_w = os_args.win_w;
        s_h = os_args.win_h;
    }
}

int os_view_fullscreen(void)
{
    s_opened = 1;
    return s_full || os_args.fullscreen;
}

void os_view_update(void)
{
    int w = 0, h = 0;
    host_window_pixels(&w, &h);
    if (w > 0 && h > 0) {               /* (none without a window or while it is minimised) */
        s_w = w;
        s_h = h;
    }
    rr_view_update(s_w, s_h, s_fov);
    rr_view_point(os_touch_scale());
    if (os_touch_screen()) {
        float edge[4], x, k, y;
        os_touch_safe_area(edge);
        rr_view_safe(edge[0], edge[1], edge[2], edge[3]);
        os_touch_foot(&x, &k, &y);
        rr_view_foot(x, k, y);
        rr_view_race(TOUCH_RACE, TOUCH_CORNER * os_touch_scale());
    }
}

void os_view_fov_step(int dir)
{
    /* even steps for the eye: each a twentieth wider, through exactly 1 */
    float n = roundf(logf(s_fov) / logf(1.05f)) + (float)dir;
    s_fov = dir ? powf(1.05f, n) : 1.0f;
    s_fov_changed = 1;
}

float os_view_fov(void) { return s_fov; }
int   os_view_fps(void) { return s_fps; }
void  os_view_set_fps(int on) { s_fps = on; }
int   os_view_vibration(void) { return s_shakes; }
void  os_view_set_vibration(int on) { s_shakes = on; }
int   os_view_second(void) { return s_second; }
void  os_view_set_second(int on) { s_second = on; }
int   os_far_scenery(void) { return s_scenery; }
void  os_view_set_scenery(int on) { s_scenery = on; }
int   os_view_lights(void) { return s_lights; }
void  os_view_set_lights(int on) { s_lights = on; }

int   os_far_camera(void) { return s_far; }
void  os_set_far_camera(int on) { s_far = on; }     /* (written when the game is left or put away) */

void os_view_save(void)
{
    char path[1200], b[1536];
    float fov = s_fov_changed ? s_fov : s_kept_fov;
    int full = s_opened && !os_args.fullscreen ? host_window_is_fullscreen() : s_kept_full, n;
    if (fov == s_kept_fov && full == s_kept_full && s_fps == s_kept_fps && s_shakes == s_kept_shakes &&
        s_second == s_kept_second && s_scenery == s_kept_scenery && s_lights == s_kept_lights &&
        s_far == s_kept_far)
        return;
    n = snprintf(b, sizeof b, "# Ridge Racer: settings. The keys are in keys.cfg.\n\n"
                              "# The field of view, as a multiple of the original's.\nfov = %.4f\n\n"
                              "# 1: the window opens in full screen.\nfullscreen = %d\n\n"
                              "# 1: the pictures a second are shown.\nfps = %d\n\n"
                              "# 1: controllers and phones vibrate.\nvibration = %d\n\n"
                              "# 1: a second screen, where there is one, shows the race's display.\nsecond_screen = %d\n\n"
                              "# 1: scenery is drawn before it would pop up in a race; 0: as in the original.\nfar_scenery = %d\n\n"
                              "# 1: the lights round a handheld's sticks follow the race.\nstick_lights = %d\n\n"
                              "# 1: the chase camera is the far one; the camera button changes it.\nfar_camera = %d\n",
                 (double)fov, full, s_fps, s_shakes, s_second, s_scenery, s_lights, s_far);
    settings_path(path);
    host_write_file(path, b, (size_t)n);
    s_kept_fov = fov;
    s_kept_full = full;
    s_kept_fps = s_fps;
    s_kept_shakes = s_shakes;
    s_kept_second = s_second;
    s_kept_scenery = s_scenery;
    s_kept_lights = s_lights;
    s_kept_far = s_far;
}

/* ---- the second screen (rr_os.h) ---- */
static int panel_pixels(int *w, int *h)
{
    *w = *h = 0;
#ifdef __ANDROID__
    host_panel_pixels(w, h);
#else
    {
        const char *e = getenv("RR_PANEL");     /* a run without a window (rdr_vulkan.c) */
        if (!e || sscanf(e, "%dx%d", w, h) != 2)
            *w = *h = 0;
    }
#endif
    return *w > 0 && *h > 0;
}

int os_view_has_second(void)
{
    int w, h;
    return panel_pixels(&w, &h);
}

int os_panel_size(int *w, int *h) { return s_second && panel_pixels(w, h); }
