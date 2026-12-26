/* RacePanel.c: where the pieces of the race's display lie on a second screen, its background, and the map drawn as a line.
 *
 * The screen is 310 x 270 of the game's pixels, four real ones each on the screen of 1240 x 1080 it was laid out for;
 * another one shows the same as large as it fits. The pieces are the game's own sprites, moved and scaled. Only the map's
 * picture, 104 pixels square, would be too coarse at this size: its line is drawn from the middle of the road instead,
 * through the same turn and scale that place the cars' points on it. */
#include "race/RacePanel.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "race/FadeSequence.h"
#include "race/MapManager.h"
#include "race/Race2DParts.h"
#include "race/Race2DPieces.h"
#include "race/ScreenFade.h"
#include "rr/rr_os.h"
#include "sequence/InfoBase.h"

enum { PANEL_W = 310, PANEL_H = 270 };

enum { AT_TOP_SCREEN, AT_POSITION, AT_RECORD, AT_TOTAL, AT_LAPS, AT_NITRO, AT_METER, AT_INFO, AT_LIMIT, AT_MAP, PLACES };

/* What lies at x, y of the game's 480 x 272 goes to tx, ty, k times as large. */
typedef struct Spot {
    float x, y, k, tx, ty;
} Spot;
typedef struct Layout {
    float map[4];                       /* the box the map fills: x, y, w, h */
    Spot at[PLACES];
} Layout;

/* The left top corners of what is seen of each piece in the original: 12, 6 the position, 10, 76 the lap record,
   11, 107 the total time, 393, 102 the lap times, 6, 139 the nitrous, 362, 154 the meter, 4, 150 the window. */
static const Layout s_layout[] = {
    {   { 88, 8, 134, 150 },
        { [AT_POSITION] = { 12, 6, 0.56f, 7, 10 },   [AT_LAPS] = { 393, 102, 0.93f, 226, 10 },
          [AT_TOTAL] = { 11, 107, 0.82f, 229, 64 },  [AT_RECORD] = { 10, 76, 0.82f, 229, 96 },
          [AT_NITRO] = { 6, 139, 0.86f, 7, 246 },    [AT_METER] = { 362, 154, 0.90f, 104, 164 },
          [AT_INFO] = { 4, 150, 0.72f, 5, 160 },     [AT_LIMIT] = { 190, 230, 0.90f, 218, 236 } } },
    {   { 80, 8, 150, 160 },
        { [AT_POSITION] = { 12, 6, 0.50f, 6, 10 },   [AT_LAPS] = { 393, 102, 0.84f, 234, 10 },
          [AT_TOTAL] = { 11, 107, 0.76f, 235, 58 },  [AT_RECORD] = { 10, 76, 0.76f, 235, 88 },
          [AT_NITRO] = { 6, 139, 1.25f, 8, 244 },    [AT_METER] = { 362, 154, 0.95f, 196, 160 },
          [AT_INFO] = { 4, 150, 0.72f, 5, 160 },     [AT_LIMIT] = { 190, 230, 0.90f, 6, 210 } } },
};
static const Layout *s_now = &s_layout[1];

static GfxTarget *s_target;             /* what this tick draws, */
static GfxTarget *s_before;             /* and the tick before drew: they take turns */
static uint32_t s_losses;
static bool s_whole;                    /* s_before has a picture */
static float s_k, s_ox, s_oy;           /* the layout in the target */
static bool s_drawn;                    /* in this tick */

/* ---- shapes with soft edges ---- */
typedef struct Dot {
    float x, y;
} Dot;
enum { PATH = 420 };

/* The closed path moved outwards by d. */
static void Offset(const Dot *p, int32_t n, float d, Dot *out)
{
    for (int32_t i = 0; i < n; i++) {
        Dot a = p[(i + n - 1) % n], b = p[i], c = p[(i + 1) % n];
        float ax = b.x - a.x, ay = b.y - a.y, cx = c.x - b.x, cy = c.y - b.y, len, x, y, m;

        len = hypotf(ax, ay);
        if (len > 0) ax /= len, ay /= len;
        len = hypotf(cx, cy);
        if (len > 0) cx /= len, cy /= len;
        x = ay + cy;
        y = -ax - cx;
        len = hypotf(x, y);
        if (len > 0) x /= len, y /= len;
        m = x * ay - y * ax;            /* the corner's mitre */
        m = m > 0.5f ? 1 / m : 2;
        out[i] = (Dot){ b.x + x * d * m, b.y + y * d * m };
    }
}

static GfxColor Shade(uint32_t rgb, float a)
{
    return GFX_RGBA(rgb >> 16 & 255, rgb >> 8 & 255, rgb & 255, (uint32_t)(a * 255 + 0.5f));
}

/* The band between two offsets of the path, from one strength to the other. */
static void Band(GfxList *l, const Dot *p, int32_t n, float from, float to, uint32_t rgb, float a, float b)
{
    Dot in[PATH], out[PATH];
    GfxVtx *v = gfx_vtx(2 * (n + 1));

    Offset(p, n, from, in);
    Offset(p, n, to, out);
    for (int32_t i = 0; i <= n; i++) {
        v[2 * i] = (GfxVtx){ .x = in[i % n].x, .y = in[i % n].y, .color = Shade(rgb, a) };
        v[2 * i + 1] = (GfxVtx){ .x = out[i % n].x, .y = out[i % n].y, .color = Shade(rgb, b) };
    }
    gfx_draw_2d(l, GFX_TRIANGLE_STRIP, GFX_V_COLOR, v, 2 * (n + 1));
}

static void Box(GfxList *l, float x, float y, float w, float h, GfxColor top, GfxColor bottom)
{
    GfxVtx *v = gfx_vtx(4);

    for (int32_t i = 0; i < 4; i++)
        v[i] = (GfxVtx){ .x = i & 1 ? x + w : x, .y = i & 2 ? y + h : y, .color = i & 2 ? bottom : top };
    gfx_draw_2d(l, GFX_TRIANGLE_STRIP, GFX_V_COLOR, v, 4);
}

static void PlainState(GfxList *l)
{
    gfx_object(l, NULL, 0);
    gfx_disable(l, GFX_TEXTURE);
    gfx_disable(l, GFX_LIGHTING);
    gfx_disable(l, GFX_FOG);
    gfx_disable(l, GFX_CULL);
    gfx_disable(l, GFX_DEPTH_TEST);
    gfx_disable(l, GFX_ALPHA_TEST);
    gfx_disable(l, GFX_STENCIL_TEST);
    gfx_shade_smooth(l, 1);
    gfx_enable(l, GFX_BLEND);
    gfx_blend(l, GFX_OP_ADD, GFX_F_SRC_ALPHA, GFX_F_ONE_MINUS_SRC_ALPHA, 0, 0);
}

/* ---- the screen ---- */
/* Quiet: near black, with the crosses and the leaning bands of the game's menus just to be seen. */
static void DrawBackground(GfxList *l)
{
    const float w = s_target->w, h = s_target->h;
    static const float band[3][2] = { { 0.10f, 0.20f }, { 0.44f, 0.07f }, { 0.66f, 0.26f } };

    Box(l, 0, 0, w, h, GFX_RGBA(9, 12, 18, 255), GFX_RGBA(3, 4, 7, 255));
    for (int32_t i = 0; i < 3; i++) {
        float x = band[i][0] * w, bw = band[i][1] * w, lean = h * 0.45f;
        GfxVtx *v = gfx_vtx(4);

        for (int32_t c = 0; c < 4; c++)
            v[c] = (GfxVtx){ .x = x + (c & 1 ? bw : 0) + (c & 2 ? -lean : 0), .y = c & 2 ? h : 0,
                             .color = c & 2 ? GFX_RGBA(110, 140, 190, 0) : GFX_RGBA(110, 140, 190, 14) };
        gfx_draw_2d(l, GFX_TRIANGLE_STRIP, GFX_V_COLOR, v, 4);
    }
    for (float y = 27; y < h; y += 54)
        for (float x = 22; x < w; x += 53.2f) {
            const GfxColor c = GFX_RGBA(150, 175, 215, 26);

            Box(l, x - 2, y - 0.25f, 4, 0.5f, c, c);
            Box(l, x - 0.25f, y - 2, 0.5f, 4, c, c);
        }
}

/* The nitrous: what the race's picture gets from it (ScreenFade.c), here of the second screen's own picture: the one before,
   drawn larger from the middle, more of it towards the edges. The display is drawn over it, so that it can be read, and
   leaves its light behind. The original brightens by a grey; on this dark ground it is the blue of the flame. */
static void DrawNitrous(GfxList *l)
{
    const float w = s_target->w, h = s_target->h, cx = w * 0.5f, cy = h * 0.42f;
    const float x = (float)g_fadeInset / 240.0f, y = (float)g_fadeInset / 200.0f;
    enum { SIDE = 6, RIM = 4 * SIDE };
    GfxVtx *v;

    if (!s_whole || g_fadeSequence.state == 0 || g_fadeLevel <= 0 || !g_raceInfo || g_raceInfo->replay)
        return;
    gfx_enable(l, GFX_TEXTURE);
    gfx_tex_filter(l, GFX_LINEAR, GFX_LINEAR);
    gfx_tex_wrap(l, 1, 1);
    gfx_tex_func(l, GFX_TF_ADD, 0);
    gfx_texture_target(l, s_before);
    v = gfx_vtx(RIM + 2);
    v[0] = (GfxVtx){ .x = cx, .y = cy, .u = cx, .v = cy,
                     .color = GFX_RGBA(6, 16, 36, g_fadeLevel < g_fadeCentreAlpha ? g_fadeLevel : g_fadeCentreAlpha) };
    for (int32_t i = 0; i <= RIM; i++) {
        float t = (float)(i % SIDE) / SIDE;
        int32_t side = i / SIDE % 4;
        float px = side == 0 ? t * w : side == 1 ? w : side == 2 ? (1 - t) * w : 0;
        float py = side == 0 ? 0 : side == 1 ? t * h : side == 2 ? h : (1 - t) * h;

        v[1 + i] = (GfxVtx){ .x = px, .y = py, .u = px + (cx - px) * x, .v = py + (cy - py) * y,
                             .color = GFX_RGBA(6, 16, 36, g_fadeLevel) };
    }
    gfx_draw_2d(l, GFX_TRIANGLE_FAN, GFX_V_COLOR | GFX_V_UV, v, RIM + 2);
    gfx_tex_func(l, GFX_TF_MODULATE, 1);
    gfx_disable(l, GFX_TEXTURE);
}

/* The target at the size of the screen there is, everything in it anew. */
static bool Open(GfxList *l)
{
    int w, h, gw;

    if (!os_panel_size(&w, &h)) {
        if (s_target) {
            gfx_target_free(s_target);
            gfx_target_free(s_before);
            s_target = s_before = NULL;
        }
        return false;
    }
    gw = (PANEL_H * w + h / 2) / h;
    if (!s_target || s_target->w != gw) {
        gfx_target_free(s_target);
        gfx_target_free(s_before);
        s_target = gfx_target_new_panel(gw, PANEL_H, 1);
        s_before = gfx_target_new_panel(gw, PANEL_H, 1);
        s_whole = false;
        s_k = fminf((float)gw / PANEL_W, 1.0f);
        s_ox = ((float)gw - PANEL_W * s_k) * 0.5f;
        s_oy = (PANEL_H - PANEL_H * s_k) * 0.5f;
        if (getenv("RR_LAYOUT"))
            s_now = &s_layout[atoi(getenv("RR_LAYOUT")) % RR_COUNT(s_layout)];
    }
    {
        GfxTarget *t = s_before;

        s_before = s_target;
        s_target = t;
        gfx_panel(s_target);
    }
    if (s_losses != gfx_target_losses()) {
        s_losses = gfx_target_losses();
        s_whole = false;
    }
    gfx_target(l, s_target);
    gfx_place(l, 1, 0, 1, 0);
    gfx_scissor(l, 0, 0, s_target->w - 1, s_target->h - 1);
    PlainState(l);
    gfx_clear(l, GFX_CLEAR_COLOR | GFX_CLEAR_STENCIL | GFX_CLEAR_DEPTH, 0, 0, 0);
    DrawBackground(l);
    DrawNitrous(l);
    s_whole = true;
    return true;
}

static void Close(GfxList *l)
{
    gfx_object(l, NULL, 0);
    gfx_place(l, 1, 0, 1, 0);
    gfx_target(l, NULL);
    gfx_scissor(l, 0, 0, 479, 271);
}

/* ---- the display ---- */
static float s_mapK, s_mapX, s_mapY;    /* the map in the layout */

static bool IsMap(int32_t kind) { return kind == PIECE_COURSE_MAP || kind == PIECE_COURSE_MAP_WBATTLE; }

int32_t RacePanel_PlaceOf(C2DDecorationBase *piece, int32_t i)
{
    if (!piece)
        return AT_INFO;                 /* the round mask, which only the window has */
    switch (piece->vt->PieceKind(piece)) {
    case PIECE_COURSE_MAP: case PIECE_COURSE_MAP_WBATTLE:
        return AT_MAP;
    case PIECE_LAP_TIME:
        return AT_LAPS;
    case PIECE_NITRO:
        return AT_NITRO;
    case PIECE_TOTAL_TIME:
        return AT_TOTAL;
    case PIECE_RECORD_TIME:
        return AT_RECORD;
    case PIECE_POSITION: case PIECE_POSITION_TOUR: case PIECE_LAP: case PIECE_FLAG:
        return AT_POSITION;
    case PIECE_INFO_WINDOW:
        return AT_INFO;
    case PIECE_TIME_LIMIT:
        return AT_LIMIT;
    case PIECE_ANALOG_METER: case PIECE_DIGITAL_METER:
        return AT_METER;
    case PIECE_ALL_TIME:                /* the rows of figures (Race2DPieces.c, TimeRowAnchor) */
        return i / 9 == 0 ? AT_RECORD : i / 9 == 1 ? AT_TOTAL : i / 9 == 2 ? AT_LIMIT : AT_LAPS;
    default:
        return AT_TOP_SCREEN;
    }
}

bool RacePanel_IsMapPicture(C2DDecorationBase *piece, int32_t i)
{
    return piece && i == 0 && IsMap(piece->vt->PieceKind(piece));
}

bool RacePanel_Begin(GfxList *l)
{
    if (!Open(l))
        return false;
    s_drawn = true;
    return true;
}

void RacePanel_GoTo(GfxList *l, int32_t place)
{
    const Spot *s = &s_now->at[place];
    float k = place == AT_MAP ? s_mapK : s->k;
    float x = place == AT_MAP ? s_mapX : s->tx - s->x * s->k, y = place == AT_MAP ? s_mapY : s->ty - s->y * s->k;

    gfx_place(l, k * s_k, x * s_k + s_ox, k * s_k, y * s_k + s_oy);
}

/* The line of the map in the map's own pixels, for the course there is. */
static int32_t MapLine(C2DCourseMap *map, Dot *p)
{
    const CourseAreas *areas = &g_mapManager.areas;
    int32_t n = 0, step;

    if (!areas->road || areas->n < 8)
        return 0;
    step = (areas->n + PATH - 1) / PATH;
    for (int32_t i = 0; i + step / 2 < areas->n && n < PATH; i += step) {
        C2DCourseMap_WorldToMap(map, areas->road[i].x, areas->road[i].z, &p[n].x, &p[n].y);
        p[n].x += 8;                    /* it gives the corner of a point 16 wide */
        p[n].y += 8;
        n++;
    }
    for (int32_t turn = 0; turn < 6; turn++) {          /* the road's bends are sharper than so wide a line can go */
        Dot first = p[0], before = p[n - 1];

        for (int32_t i = 0; i < n; i++) {
            Dot here = p[i], next = i + 1 < n ? p[i + 1] : first;

            p[i] = (Dot){ (before.x + 2 * here.x + next.x) * 0.25f, (before.y + 2 * here.y + next.y) * 0.25f };
            before = here;
        }
    }
    return n;
}

void RacePanel_DrawMap(GfxList *l, C2DDecorationBase *piece)
{
    const float *box = s_now->map;
    Dot p[PATH], q[PATH];
    float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f, a;
    int32_t n = MapLine((C2DCourseMap *)piece, p);

    if (!n)
        return;
    for (int32_t i = 0; i < n; i++) {
        x0 = fminf(x0, p[i].x), x1 = fmaxf(x1, p[i].x);
        y0 = fminf(y0, p[i].y), y1 = fmaxf(y1, p[i].y);
    }
    s_mapK = fminf(box[2] / (x1 - x0 + 10), box[3] / (y1 - y0 + 10));
    s_mapX = box[0] + box[2] * 0.5f - (x0 + x1) * 0.5f * s_mapK;
    s_mapY = box[1] + box[3] * 0.5f - (y0 + y1) * 0.5f * s_mapK;
    for (int32_t i = 0; i < n; i++)
        q[i] = (Dot){ p[i].x * s_mapK + s_mapX, p[i].y * s_mapK + s_mapY };
    a = piece->state >= 3 ? 1.0f : 0.35f;
    PlainState(l);
    gfx_place(l, s_k, s_ox, s_k, s_oy);
    for (int32_t side = -1; side <= 1; side += 2) {     /* the light, then the line with a rim */
        const float o = (float)side;

        Band(l, q, n, 2.6f * o, 4.6f * o, 0x2C9CE4, 0.62f * a, 0.26f * a);
        Band(l, q, n, 4.6f * o, 9.0f * o, 0x2C9CE4, 0.26f * a, 0);
        Band(l, q, n, 1.7f * o, 3.0f * o, 0x58C8E8, a, 0.55f * a);
    }
    Band(l, q, n, -1.8f, 1.8f, 0xD6F2F2, a, a);
}

void RacePanel_End(GfxList *l)
{
    Close(l);
}

void RacePanel_EndTick(void)
{
    GfxList *l = gfx_frame();

    if (!s_drawn && Open(l))
        Close(l);
    s_drawn = false;
}
