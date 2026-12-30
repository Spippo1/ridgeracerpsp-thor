/* SwgWide.c: a menu page on a large screen.
 *
 * The pages were drawn for a screen held in the hand, on which a line of text took a tenth of the height. On a large one
 * (rr_view()->menu_k below 1) words are smaller, and each part of a page has a place and a scale of its own:
 *
 *   title    in the window's upper corners, on the shade along its edge
 *   list     at the left edge, half way up
 *   stage    all that is right of the list. What the page is about has the middle, with room around it: the car, the
 *            course's map, the picture. Whose it is stands in its upper left corner, the figures along a line across its
 *            foot, the arrows at its sides, the squares that count the choices below
 *   help     along the lower edge, as wide as the window
 *
 * The title has its name above the choices, whose band goes across the window; the main menu has its entries at
 * the right edge with the arrows beside them. Backgrounds and what belongs to them keep the size they always had.
 * Questions and the loading screen stay in the middle.
 *
 * The page has been solved for the menus' room before (SwgLayout.c), as in any window that shows more than the original's
 * screen, so what slides out leaves by the window's edge. The further out a thing is, the less it has of its part's own
 * place: outside, all are where they would be without one, and nothing that waits there is seen. */
#include "swg_int.h"

enum { STAGE_W = 480, STAGE_H = 272, CENTRE_X = STAGE_W / 2, CENTRE_Y = STAGE_H / 2 };
enum { HEAD_H = 38, HELP_H = 26, FOOT_TOP = STAGE_H - HELP_H, BAND_Y = 130, LIST_W = 152 };
#define MARGIN 9.0f             /* between the window's edge and what is written there, in the menus' pixels */
#define WIDEST 1.9f             /* the stage's width by its height: on a very wide screen it stays together */

/* What the stage holds. */
typedef enum StagePart {
    STAGE_HEADING,              /* the course's sign, name and length; the car's maker; the tour's name */
    STAGE_CAR, STAGE_MAP, STAGE_ICON,
    STAGE_LIST,                 /* the tunes of a disc, the races of a tour: down from their sign */
    STAGE_TABLE,                /* anything else, together */
    STAGE_CAR_FIGURES, STAGE_CAR_LINE,          /* choosing the car: over and under the line, and the line */
    STAGE_RACE_FIGURES, STAGE_RACE_LINE,        /* before the race */
    STAGE_CORNER,               /* the button for the colour, and which one it is */
    STAGE_ARROW_LEFT, STAGE_ARROW_RIGHT, STAGE_SQUARES,
    STAGE_PARTS
} StagePart;

static struct {
    int list;
    float listRight;            /* the shade's edge in the window */
    RrView room;
    SwgSpot plain, ground, road;
    SwgSpot head, name, pale, side, rows, stripe, bars, barLeft, barRight, help, helpBand, code;
    SwgSpot stage[STAGE_PARTS];
    SwgSpot logo, arrows, drum, band;
    SwgSpot titleName, titleRows, titleBand;
} s_page;

/* px, py of the original's screen come to x, y in the window. */
static SwgSpot spot(float sx, float sy, float px, float py, float x, float y)
{
    return (SwgSpot){ sx, x - px * sx, sy, y - py * sy };
}

/* The stage from left to right and top to foot. The boxes are the original's, of what each page shows there. */
static void set_stage(float left, float right, float top, float foot)
{
    const float k = rr_view()->menu_k, high = foot - top;
    float wide = right - left, column, middle, centre, line, heading = 1.15f * k, words = 1.1f * k, scale;
    SwgSpot *at = s_page.stage;

    if (wide > WIDEST * high) {
        left += (wide - WIDEST * high) * 0.5f;
        right -= (wide - WIDEST * high) * 0.5f;
        wide = right - left;
    }
    column = left + 46.0f * k;                  /* beside the left arrow: all that is written begins here */
    right -= MARGIN * k;
    middle = (top + foot) * 0.5f;
    centre = (column + right) * 0.5f;
    line = foot - 54.0f * k;

    at[STAGE_HEADING] = spot(heading, heading, 153.0f, 41.0f, column, top + 10.0f * k);
    scale = rr_minf((line - top) / 262.0f, wide / 460.0f);
    at[STAGE_CAR] = spot(scale, scale, 304.0f, 138.0f, centre + 8.0f * k, (top + line) * 0.5f + 12.0f * k);
    scale = rr_minf(high / 256.0f, wide / 400.0f);
    at[STAGE_MAP] = spot(scale, scale, 314.0f, 163.0f, centre, middle + 6.0f * k);
    scale = rr_minf(high / 320.0f, wide / 400.0f);
    at[STAGE_ICON] = spot(scale, scale, 313.0f, 131.0f, centre, middle);
    scale = rr_minf(high / 300.0f, wide / 420.0f);
    at[STAGE_LIST] = spot(scale, scale, 153.0f, 128.0f, column, middle);
    scale = rr_minf(high / 290.0f, wide / 440.0f);
    at[STAGE_TABLE] = spot(scale, scale, 312.0f, 130.0f, centre, middle);

    at[STAGE_CAR_FIGURES] = spot(words, words, 155.0f, 196.0f, column, line);
    at[STAGE_CAR_LINE] = spot((right - column) / 320.0f, words, 152.0f, 196.0f, column, line);
    at[STAGE_RACE_FIGURES] = spot(words, words, 155.0f, 210.0f, column, line);
    at[STAGE_RACE_LINE] = spot((right - column) / 320.0f, words, 153.0f, 210.0f, column, line);

    at[STAGE_CORNER] = spot(k, k, 474.0f, 26.0f, right, top + 10.0f * k);
    at[STAGE_ARROW_LEFT] = spot(1.1f * k, 1.1f * k, 118.0f, BAND_Y, left + 10.0f * k, middle);
    at[STAGE_ARROW_RIGHT] = spot(1.1f * k, 1.1f * k, 476.0f, BAND_Y, right, middle);
    at[STAGE_SQUARES] = spot(k, k, 300.0f, 240.0f, centre, foot - 8.0f * k);

    s_page.stripe = spot(heading, 1.0f, 153.0f, 0.0f, column, 0.0f);
    /* the bars are longer, their ends and arrows are not */
    scale = 1.5f * k;
    s_page.bars = spot(scale, k, 272.0f, BAND_Y, centre, middle);
    s_page.barLeft = spot(k, k, 150.0f, BAND_Y, centre - 122.0f * scale, middle);
    s_page.barRight = spot(k, k, 398.0f, BAND_Y, centre + 126.0f * scale, middle);
}

void SwgWidePage(int list, float side)
{
    const RrView *v = rr_view();
    const float k = v->menu_k, left = v->safe_x0, right = v->safe_x1, gap = MARGIN * k;
    float top = v->safe_y0 + HEAD_H * k, foot = v->safe_y1 - HELP_H * k, middle = (top + foot) * 0.5f, scale;
    const float entry = 0.75f * k;              /* the main menu's words are the largest of all */

    s_page.list = list;
    s_page.room = rr_view_menu();
    s_page.ground = (SwgSpot){ 1.0f, 0.0f, 1.0f, 0.0f };
    scale = rr_maxf(v->kx, v->ky);              /* it goes on to all of the window's edges */
    s_page.road = spot(scale, scale, CENTRE_X, CENTRE_Y, CENTRE_X, CENTRE_Y);
    s_page.plain = spot(k, k, CENTRE_X, CENTRE_Y, CENTRE_X, CENTRE_Y);
    s_page.head = spot(k, k, 0.0f, 0.0f, left, v->safe_y0);
    s_page.name = spot(k, k, 0.0f, 0.0f, left + gap, v->safe_y0 + 2.0f * k);
    s_page.pale = spot(k, k, STAGE_W, 0.0f, right - gap, v->safe_y0 + 2.0f * k);
    s_page.helpBand = spot(k, k, 0.0f, STAGE_H, left, v->safe_y1);
    s_page.help = spot(k, k, 0.0f, STAGE_H, left + gap, v->safe_y1);

    s_page.rows = spot(k, k, 0.0f, BAND_Y, left + gap, middle);
    s_page.side = spot(k, 1.0f, 0.0f, 0.0f, left + gap, 0.0f);
    s_page.listRight = left + gap + side * k;
    /* the shade comes in from the side: the stage does not wait for it */
    set_stage(left + gap + LIST_W * k, right, top, foot);

    s_page.code = spot(k, k, 0.0f, STAGE_H, left + gap, v->safe_y1 - 6.0f * k);
    s_page.logo = spot(k, k, 0.0f, 0.0f, left + gap, v->safe_y0);
    s_page.drum = spot(entry, entry, STAGE_W, BAND_Y, right - 34.0f * k, middle);
    s_page.arrows = spot(entry, entry, 52.0f, BAND_Y, right - 17.0f * k, middle);
    s_page.band = spot(v->w / STAGE_W, entry, 0.0f, BAND_Y, v->x0, middle);

    scale = rr_minf(v->h * 0.48f / STAGE_H, v->w * 0.48f / STAGE_W);
    s_page.titleName = spot(scale, scale, 241.0f, 103.0f, CENTRE_X, v->y0 + v->h * 0.42f);
    s_page.titleRows = spot(k, k, CENTRE_X, 172.0f, CENTRE_X, v->y0 + v->h * 0.64f);
    s_page.titleBand = s_page.titleRows;
    s_page.titleBand.sx = v->w / 488.0f;
    s_page.titleBand.ox = v->x0 + s_page.titleBand.sx;
}

static const SwgSpot *menu_spot(const SwgThing *t)
{
    switch (SwgMenuPartOf(t)) {
    case SWG_MENU_LOGO:
        return &s_page.logo;
    case SWG_MENU_ARROWS:
        return &s_page.arrows;
    case SWG_MENU_STRIPE:
    case SWG_MENU_DRUM:
        break;
    }
    if (!SwgClipIn(t->clip, "LogoMovie"))
        return &s_page.road;                    /* the road that winds from one name to the next */
    return t->band ? &s_page.band : &s_page.drum;
}

static const SwgSpot *stage_spot(const SwgThing *t)
{
    const MovieController *c = t->clip;
    StagePart part = STAGE_TABLE;
    int words = t->sprite < 0;

    if (words && SwgClipIn(c, "title"))         /* the page's name comes up from below its place */
        return &s_page.name;
    if (SwgClipIn(c, "OPTION_AV") || SwgClipIn(c, "result"))    /* a disc over a course; a race's times */
        part = STAGE_TABLE;
    else if (SwgClipIn(c, "sankaku_R") || SwgClipIn(c, "r999_Y_R"))
        part = STAGE_ARROW_RIGHT;
    else if (SwgClipIn(c, "sankaku_L") || SwgClipIn(c, "r999_Y_L"))
        part = STAGE_ARROW_LEFT;
    else if (SwgClipIn(c, "_Navi"))
        part = STAGE_SQUARES;
    else if (SwgClipIn(c, "CarModel"))
        part = STAGE_CAR;
    else if (!words && SwgClipIn(c, "r800_DSP"))
        part = STAGE_MAP;                       /* or the lock before it */
    else if (SwgClipIn(c, "SELECT_BASE") || SwgClipIn(c, "rrm527_") || SwgClipIn(c, "hassin"))
        part = STAGE_LIST;
    else if (SwgClipIn(c, "ICON") || SwgClipIn(c, "Icon"))
        part = STAGE_ICON;
    else if (SwgClipIn(c, "MakerLogo") || SwgClipIn(c, "MapLogo") || (words && SwgClipIn(c, "r800_DSP")))
        part = STAGE_HEADING;
    else if (SwgClipIn(c, "r550_DSP"))
        part = words ? STAGE_CAR_FIGURES : STAGE_CAR_LINE;
    else if (SwgClipIn(c, "rrm_550"))
        part = STAGE_CORNER;
    else if (SwgClipIn(c, "r555_Brack"))
        part = STAGE_RACE_LINE;
    else if (SwgClipIn(c, "rrm_555"))
        part = words && t->y0 >= 150.0f ? STAGE_RACE_FIGURES : STAGE_HEADING;
    return &s_page.stage[part];
}

/* The title: its name, and the choices on their band. */
static const SwgSpot *title_spot(const SwgThing *t)
{
    if (SwgClipIn(t->clip, "Coursol"))
        return &s_page.titleBand;
    return t->y0 >= 150.0f ? &s_page.titleRows : &s_page.titleName;
}

/* Of a page without a list, or a question. */
static const SwgSpot *middle_spot(const SwgThing *t)
{
    if (s_page.list)                            /* the races of a tour, over the tour on the stage */
        return SwgClipIn(t->clip, "rrm527_002") || SwgClipIn(t->clip, "hassin") ? &s_page.stage[STAGE_LIST]
                                                                                           : &s_page.plain;
    if (SwgClipIn(t->clip, "nasa"))
        return &s_page.ground;
    if (SwgClipIn(t->clip, "rrm_500") && t->sprite >= 0 && !SwgClipIn(t->clip, "mc_"))
        return &s_page.ground;                  /* the airport */
    if (t->band && t->y0 <= 1.0f && t->y1 <= HEAD_H + 2.0f)
        return &s_page.head;
    if (t->known && !t->band && t->y0 >= FOOT_TOP)
        return &s_page.helpBand;                /* the title's small print, in the middle of the lower edge */
    if (SwgClipIn(t->clip, "rrm200"))
        return title_spot(t);
    return &s_page.plain;
}

static const SwgSpot *part_spot(const SwgThing *t)
{
    switch (SwgPartOf(t, s_page.list)) {
    case SWG_PART_COVER:
        break;
    case SWG_PART_GROUND:
        return &s_page.ground;
    case SWG_PART_MIDDLE:
        return middle_spot(t);
    case SWG_PART_CODE:
        return &s_page.code;
    case SWG_PART_HEAD:
    case SWG_PART_MENU_HEAD:
        return &s_page.head;
    case SWG_PART_NAME:
        return &s_page.name;
    case SWG_PART_PALE:
        return &s_page.pale;
    case SWG_PART_SIDE:
        return &s_page.side;
    case SWG_PART_BAND:
    case SWG_PART_ROWS:
        return &s_page.rows;
    case SWG_PART_VALUE:
    case SWG_PART_BARS:
        if (t->y1 - t->y0 < 20.0f)
            return &s_page.bars;
        return t->x0 < 272.0f ? &s_page.barLeft : &s_page.barRight;
    case SWG_PART_STRIPE:
        return &s_page.stripe;
    case SWG_PART_PANEL:
        return stage_spot(t);
    case SWG_PART_HELP:
        return t->band ? &s_page.helpBand : &s_page.help;
    case SWG_PART_MENU:
        return menu_spot(t);
    }
    return &s_page.plain;
}

/* 0: on the screen, 1: past the window's edge. */
static float how_far(float moved, float before, float behind)
{
    float room = moved < 0.0f ? before : behind;
    return room > 0.0f ? rr_clampf(fabsf(moved) / room, 0.0f, 1.0f) : 0.0f;
}

/* The shift that something at that place has when it is out of the window: there it is where the menus' scale puts it,
   or further out. */
static float outside(float scale, float at, float centre)
{
    float less = rr_maxf(rr_view()->menu_k - scale, 0.0f);
    return centre * (1.0f - scale) + (at - centre) * less;
}

SwgSpot SwgWideSpot(const SwgThing *t, float dx, float dy, uint8_t *edges)
{
    const RrView *r = &s_page.room;
    const SwgSpot *p = part_spot(t);
    SwgSpot s = *p;
    float out;

    if (p == &s_page.helpBand && !t->band)      /* only up and down */
        s.ox = s_page.plain.ox;
    if (p == &s_page.rows && t->sprite >= 0 && t->x0 <= 3.0f && t->x0 > -3.0f)
        *edges |= SWG_EDGE_LEFT;                /* the chosen row's band begins at the window's edge */
    if (p == &s_page.ground || p == &s_page.road)
        return s;
    out = how_far(dx, -r->x0, r->x1 - STAGE_W);
    s.ox += (outside(s.sx, (t->x0 + t->x1) * 0.5f + dx, CENTRE_X) - s.ox) * out;
    out = how_far(dy, -r->y0, r->y1 - STAGE_H);
    s.oy += (outside(s.sy, (t->y0 + t->y1) * 0.5f + dy, CENTRE_Y) - s.oy) * out;
    return s;
}

void SwgMoviePlaceCorner(void)
{
    const SwgSpot *s = &s_page.stage[STAGE_CORNER];
    if (!rr_view()->tall && rr_view()->menu_k < 1.0f)
        gfx_place(gfx_frame(), s->sx, s->ox, s->sy, s->oy);
}

int SwgWideInList(float x, SwgSpot *rows)
{
    *rows = s_page.rows;
    return s_page.list && x < s_page.listRight;
}
