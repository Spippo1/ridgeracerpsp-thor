/* view.c: what the window shows of the game's 480 x 272 and how wide its lens is (rr/rr_view.h).
 *
 * The platform reports the window and the player's field-of-view setting whenever it likes. They count from
 * the next tick on: within a tick everything is laid out, culled and drawn for one and the same view.
 */
#include "gfx_int.h"
#include "rr/rr_view.h"

#include <math.h>

enum { GAME_W = 480, GAME_H = 272 };
enum { MIRROR_H = 52, COLUMN_H = 155 };         /* a race's mirror and the columns at the sides, from the top */
/* The largest of the cars' meters is 128 x 121 in the lower right corner, just below the last of the lap times. */
enum { METER_W = 128, LAPS_H = 150, METER_H = GAME_H - LAPS_H };
#define METER_LEAST 0.55f               /* it gets no smaller than this to make room for a thumb */
enum { LIMIT_X = 300, LIMIT_CAR = 55 }; /* the time limit's right edge; half of the player's car, from the middle */
/* The race's display on a large screen. One of its pixels is at most two points, which it is in a window of 960 x 544,
   until 480 of them, not 272, fill the window's height; from there on it keeps that share of the window. */
#define RACE_POINTS 2.0f
#define RACE_LEAST  (272.0f / 480.0f)
/* The menus go the same way, to 432 lines: they are read, not glanced at. */
#define MENU_LEAST  (272.0f / 432.0f)

static RrView s_view = { 0, 0, GAME_W, GAME_H, GAME_W, GAME_H, 1, 1, 1, GAME_W, GAME_H, 0, 0, 0, GAME_W, GAME_H, 0, 1, 0, 1, 0, 1, 1, GAME_W, 1 };
static int s_nextW = GAME_W, s_nextH = GAME_H;
static float s_nextLens = 1.0f, s_nextPoint = 1.0f;
static float s_nextSafe[4];             /* left, top, right, bottom, in pixels */
static float s_nextFootX, s_nextFootK = 1.0f, s_nextFootY;
static float s_nextWheel[3];            /* the middle and the reach, in game pixels */
static float s_meterX, s_meterK;        /* where the meter is going */
static int s_steered;                   /* a thumb was on the wheel in the last tick */
static int s_begun;                     /* a tick has been submitted: changes wait for the next */

/* Whether the wheel w is on a meter whose corner is at x and bottom. */
static int wheel_on(const float w[3], float x, float k, float bottom)
{
    return w[0] + w[2] > x - METER_W * k && w[0] - w[2] < x && w[1] + w[2] > bottom - METER_H * k && w[1] - w[2] < bottom;
}

/* The car's meter. It ends below the lap times. A thumb that steers lies in the same corner, so the meter then goes to
   the wheel's left, as large as there is room beside the car, or in an upright window beside the pedals. It stays there
   until it is in the way again, or another thumb leaves it more room. */
static void place_meter(RrView *v)
{
    const float gap = 3.0f, *w = s_nextWheel;
    float laps[4], corner = v->safe_x1 - v->x0, bottom = v->safe_y1 - v->y0, most, x, k;
    int steered = w[2] > 0.0f;

    gfx_view_place(v, GFX_ANCHOR_RACE | GFX_ANCHOR_TOP | GFX_ANCHOR_RIGHT, laps);
    most = v->race_k * (v->edge_k > 1.45f ? 1.45f : v->edge_k);
    most = fminf(most, (bottom - laps[3] - LAPS_H * laps[2]) / METER_H);
    x = corner;
    k = most;
    if (steered && wheel_on(w, x, k, bottom)) {
        float below = (bottom - (w[1] + w[2] + gap)) / METER_H;
        float left = w[0] - w[2] - gap, right = w[0] + w[2] + gap;
        float least = METER_LEAST * most;
        float beside = (left - (v->tall ? v->foot_x : v->w * 0.5f + LIMIT_CAR)) / METER_W, past = (corner - right) / METER_W;

        if (below >= 0.75f * most) {
            k = below;
        } else if (past > beside) {
            k = fmaxf(fminf(past, most), least);
        } else {
            k = fmaxf(fminf(beside, most), least);
            x = left;
        }
    }
    if (v->foot_x > 0.0f && s_meterK > 0.0f && s_meterK <= most && s_meterX <= corner) {
        /* the touch controls are there: it stays where it is */
        int fits = !steered || !wheel_on(w, s_meterX, s_meterK, bottom);

        if (fits && (!steered || s_steered || s_meterK >= 0.9f * k)) {
            x = s_meterX;
            k = s_meterK;
        }
    }
    s_steered = steered;
    s_meterX = x;
    s_meterK = k;
    if (v->foot_x > 0.0f && v->meter_k > 0.0f && fabsf(x - v->meter_x) + fabsf(k - v->meter_k) * METER_W > 0.5f) {
        x = v->meter_x + (x - v->meter_x) * 0.2f;       /* on its way */
        k = v->meter_k + (k - v->meter_k) * 0.2f;
    }
    v->meter_x = x;
    v->meter_k = k;
}

void gfx_view_next(void)
{
    RrView *v = &s_view;
    float k;

    if (v->win_w != s_nextW || v->win_h != s_nextH)
        v->meter_k = s_meterK = 0.0f;   /* a phone that is turned: the meter begins anew */
    v->win_w = s_nextW;
    v->win_h = s_nextH;
    v->lens = s_nextLens;
    v->tall = (int64_t)v->win_h * 5 >= (int64_t)v->win_w * 6;
    v->w = GAME_W;
    v->h = GAME_H;
    if ((int64_t)v->win_w * GAME_H > (int64_t)v->win_h * GAME_W)
        v->w = (float)((double)GAME_H * v->win_w / v->win_h);
    else if ((int64_t)v->win_w * GAME_H < (int64_t)v->win_h * GAME_W)
        v->h = (float)((double)GAME_W * v->win_h / v->win_w);
    v->kx = v->w / GAME_W;
    v->ky = v->h / GAME_H;
    v->x0 = (GAME_W - v->w) * 0.5f;
    v->y0 = (GAME_H - v->h) * 0.5f;
    v->x1 = v->x0 + v->w;
    v->y1 = v->y0 + v->h;
    v->safe_x0 = v->x0 + s_nextSafe[0] * v->w / (float)v->win_w;
    v->safe_y0 = v->y0 + s_nextSafe[1] * v->h / (float)v->win_h;
    v->safe_x1 = v->x1 - s_nextSafe[2] * v->w / (float)v->win_w;
    v->safe_y1 = v->y1 - s_nextSafe[3] * v->h / (float)v->win_h;
    v->foot_x = s_nextFootX;
    v->foot_k = s_nextFootK;
    v->foot_y = s_nextFootY;
    v->edge_k = 1.0f;
    v->race_top = 0.0f;
    if (v->tall) {
        /* 1.7 is a race's two columns beside each other; in a less upright window, so much that the mirror and they
           end above the middle, where the road is */
        k = (v->h * 0.42f - (v->safe_y0 - v->y0)) / (MIRROR_H + COLUMN_H);
        v->edge_k = k < 1.0f ? 1.0f : k > 1.7f ? 1.7f : k;
    }
    k = RACE_POINTS * s_nextPoint * v->h / (float)v->win_h;
    v->race_k = fminf(fmaxf(k / v->edge_k, RACE_LEAST), 1.0f);
    v->menu_k = v->tall ? 1.0f : fminf(fmaxf(k, MENU_LEAST), 1.0f);
    if (v->tall)
        v->race_top = MIRROR_H * v->edge_k * v->race_k;
    place_meter(v);
    s_begun = 1;
}

const RrView *rr_view(void)
{
    return &s_view;
}

RrView rr_view_menu(void)
{
    const float cx = GAME_W * 0.5f, cy = GAME_H * 0.5f, k = s_view.menu_k;
    RrView v = s_view;

    v.x0 = cx + (v.x0 - cx) / k;
    v.x1 = cx + (v.x1 - cx) / k;
    v.y0 = cy + (v.y0 - cy) / k;
    v.y1 = cy + (v.y1 - cy) / k;
    v.safe_x0 = cx + (v.safe_x0 - cx) / k;
    v.safe_x1 = cx + (v.safe_x1 - cx) / k;
    v.safe_y0 = cy + (v.safe_y0 - cy) / k;
    v.safe_y1 = cy + (v.safe_y1 - cy) / k;
    v.w /= k;
    v.h /= k;
    v.kx /= k;
    v.ky /= k;
    return v;
}

void rr_view_update(int win_w, int win_h, float lens)
{
    if (win_w > 0 && win_h > 0) {       /* 0 x 0 while it is minimised: as it was */
        s_nextW = win_w;
        s_nextH = win_h;
    }
    /* any setting the player likes, as long as there is a picture: from a hair's breadth to all but
       a half turn */
    if (lens > 0.0f)
        s_nextLens = lens < 0.01f ? 0.01f : lens > 100.0f ? 100.0f : lens;
    if (!s_begun) {
        gfx_view_next();
        s_begun = 0;
    }
}

void rr_view_point(float pixels)
{
    s_nextPoint = pixels > 0.1f ? pixels : 1.0f;
}

void rr_view_safe(float left, float top, float right, float bottom)
{
    s_nextSafe[0] = left;
    s_nextSafe[1] = top;
    s_nextSafe[2] = right;
    s_nextSafe[3] = bottom;
}

void rr_view_foot(float x, float k, float y)
{
    s_nextFootX = x;
    s_nextFootK = k;
    s_nextFootY = y;
}

void rr_view_wheel(float x, float y, float r)
{
    s_nextWheel[0] = x;
    s_nextWheel[1] = y;
    s_nextWheel[2] = r;
}

/* An upright window: everything by an edge is larger. The race's display has the mirror above it, and what it shows
   at the lower edge is a little smaller, for the car's sake, and clear of the pedals. */
static void place_tall(const RrView *v, int anchor, float p[4])
{
    int race = anchor & GFX_ANCHOR_RACE;
    float k = v->edge_k, bottom = v->safe_y1 - v->y0;

    if (race && (anchor & GFX_ANCHOR_BOTTOM)) {
        k = k > 1.45f ? 1.45f : k;
        if ((anchor & GFX_ANCHOR_LEFT) && v->foot_y > 0.0f)
            bottom = v->h - v->foot_y;
        if (!(anchor & (GFX_ANCHOR_LEFT | GFX_ANCHOR_RIGHT))
            && v->meter_x - METER_W * v->meter_k < v->w * 0.5f + (LIMIT_X - GAME_W / 2) * k * v->race_k)
            bottom -= METER_H * v->meter_k;     /* the time limit, above the meter where both have no room */
    }
    if (anchor & (GFX_ANCHOR_RACE | GFX_ANCHOR_MIRROR))
        k *= v->race_k;
    p[0] = p[2] = k;
    p[1] = anchor & GFX_ANCHOR_LEFT ? v->safe_x0 - v->x0
         : anchor & GFX_ANCHOR_RIGHT ? v->safe_x1 - v->x0 - GAME_W * k : (v->w - GAME_W * k) * 0.5f;
    p[3] = anchor & GFX_ANCHOR_TOP ? v->safe_y0 - v->y0 + (race ? v->race_top : 0.0f)
         : anchor & GFX_ANCHOR_BOTTOM ? bottom - GAME_H * k : (v->h - GAME_H * k) * 0.5f;
}

void gfx_view_place(const RrView *v, int anchor, float p[4])
{
    p[0] = p[2] = 1.0f;
    p[1] = -v->x0;
    p[3] = -v->y0;
    if (anchor & GFX_ANCHOR_FILL) {
        p[0] = v->w / GAME_W;
        p[2] = v->h / GAME_H;
        p[1] = p[3] = 0.0f;
    } else if (anchor & GFX_ANCHOR_COVER) {
        p[0] = p[2] = fmaxf(v->w / GAME_W, v->h / GAME_H);
        p[1] = (v->w - GAME_W * p[0]) * 0.5f;
        p[3] = (v->h - GAME_H * p[2]) * 0.5f;
    } else if (anchor & GFX_ANCHOR_METER) {
        p[0] = p[2] = v->meter_k;
        p[1] = v->meter_x - GAME_W * v->meter_k;
        p[3] = v->safe_y1 - v->y0 - GAME_H * v->meter_k;
    } else if (v->tall && anchor != GFX_ANCHOR_CENTRE && anchor != GFX_ANCHOR_MENU) {
        place_tall(v, anchor, p);
    } else {
        float k = anchor & (GFX_ANCHOR_RACE | GFX_ANCHOR_MIRROR) ? v->race_k : anchor & GFX_ANCHOR_MENU ? v->menu_k : 1.0f;

        p[0] = p[2] = k;
        p[1] = anchor & GFX_ANCHOR_LEFT ? v->safe_x0 - v->x0
             : anchor & GFX_ANCHOR_RIGHT ? v->w - GAME_W * k - (v->x1 - v->safe_x1) : (v->w - GAME_W * k) * 0.5f;
        p[3] = anchor & GFX_ANCHOR_TOP ? v->safe_y0 - v->y0
             : anchor & GFX_ANCHOR_BOTTOM ? v->h - GAME_H * k - (v->y1 - v->safe_y1) : (v->h - GAME_H * k) * 0.5f;
        if (v->foot_x > 0.0f && (anchor & ~GFX_ANCHOR_RACE) == (GFX_ANCHOR_LEFT | GFX_ANCHOR_BOTTOM)) {
            p[0] = p[2] = fminf(v->foot_k, k);  /* beside the pedals */
            p[1] = v->foot_x;
            p[3] = v->h - GAME_H * p[2] - (v->y1 - v->safe_y1);
        }
    }
}

void rr_view_place(int anchor, float *sx, float *ox, float *sy, float *oy)
{
    float p[4];

    gfx_view_place(&s_view, anchor, p);
    *sx = p[0];
    *ox = p[1] + s_view.x0;
    *sy = p[2];
    *oy = p[3] + s_view.y0;
}

void rr_view_open(float *sx, float *sy)
{
    *sx = s_view.lens * s_view.kx;
    *sy = s_view.lens * s_view.ky;
}

void rr_view_wedge(float *half_w, float *half_h)
{
    float sx, sy;

    rr_view_open(&sx, &sy);
    *half_w *= sx;
    *half_h *= sy;
}

void rr_view_lens(float *fov, float *aspect)
{
    float sx, sy, half;

    rr_view_open(&sx, &sy);
    if (sx == 1.0f && sy == 1.0f)       /* the original's, to the last bit */
        return;
    half = tanf(*fov * 0.5f) * sy;
    if (!(half < 10000.0f))             /* 2 * atan of it is still short of a half turn */
        half = 10000.0f;
    *fov = 2.0f * atanf(half);
    *aspect *= sx / sy;
}
