/* SwgTall.c: a menu page in an upright window.
 *
 * The pages were laid out for a wide screen: a title, below it a list at the left and what it is about at the
 * right, and a line of help. In an upright window (rr_view()->tall) these stand one below the other, each as large
 * as the width allows:
 *
 *   title    the page's name, and the menu's in large pale letters above it
 *   panel    the picture, the course, the car, the table: what was at the right
 *   list     the rows and the band, over the whole width, in the thumb's reach
 *   help     the line at the bottom
 *
 * A page without a list, a question over a page, and the title screen stay as they are, larger, in the middle; the
 * main menu's drum likewise.
 *
 * Nothing is moved by hand: each part has one scale and shift, and a thing gets its part's. So a page that slides
 * in does so here too, and a tap goes back the same way (SwgTallPoint). Which part a thing belongs to is told by
 * the names of its clips, because where it is changes while the page slides (SwgPartOf; a large screen has the same parts
 * in other places: SwgWide.c). */
#include "swg_int.h"

/* The parts of a page, in the movie's 480 x 272. */
enum { TITLE_TOP = 4, BAR = 38, PANEL_LEFT = 120, PANEL_TOP = 26, PANEL_BOTTOM = 242, LIST_TOP = 48, LIST_BOTTOM = 220,
       BAND = 130, HELP_TOP = 246, HELP_H = 26 };
#define TITLE_SCALE 1.5f
#define GAP 14.0f

static struct {
    int list;                   /* the page has one */
    SwgSpot name, pale, panel, rows, value, help, middle, drum, arrows, logo;
    float head, listTop;        /* the title's lower edge and the list's upper one, in the window */
} s_page;

static SwgSpot spot(float sx, float sy, float px, float py, float x, float y)
{
    return (SwgSpot){ sx, x - px * sx, sy, y - py * sy };
}

/* ---- the clips' names ---- */
enum { DEEP = 12 };
typedef struct Path { const char *name[DEEP]; int n; } Path;    /* from the clip outward, without the page's own */

static Path path_of(const MovieController *clip, const char **page)
{
    Path p = { .n = 0 };
    *page = "";
    for (; clip && clip->parentClip; clip = clip->parentClip) {
        *page = SwgClipName(clip);
        if (clip->parentClip->parentClip && p.n < DEEP)
            p.name[p.n++] = *page;
    }
    return p;
}

static int called(const Path *p, const char *const *names)
{
    for (; *names; names++)
        for (int i = 0; i < p->n; i++)
            if (strstr(p->name[i], *names))
                return 1;
    return 0;
}

/* What lies over a page: questions, and the list of a tour's races. */
static const char *const s_over[] = { "mc_SavePop", "PopToSelect", "rrm_551", "SelectTime", "rrm527_002", "rrm560B",
    "MainMenuBack", "TourClear", "NoText", "YesText", "OkText", "SelectBar", "W_Select", "HandiCap", "ANIME", "search", "hassin", NULL };
static const char *const s_moving[] = { "r999_1bg", "r999_2bg", "r999_1nasa", "BG1", "BG2", NULL };
static const char *const s_nasa[] = { "nasa", NULL };
static const char *const s_code[] = { "mc_NameCode", NULL };             /* the driver's, on the way to the tours */
static const char *const s_side[] = { "SIDEGRADATION", NULL };
static const char *const s_stripe[] = { "XCursor", NULL };
static const char *const s_band[] = { "r999_cur_ani", "ArrangeObi", NULL };
static const char *const s_values[] = { "ArTiCl", NULL };
static const char *const s_bars[] = { "OPTION_SOUND_BAR3", NULL };
static const char *const s_panel[] = { "OPTION_LOCA_MENU2", "r800_DSP", "SELECT_BASE", NULL };
static const char *const s_rows[] = { "MENU", "_menu", "Menu", "TextBack", "TextOK", "TextReSearch", "BackText",
    "DeleteText", "ReplyText", NULL };

/* After a race the rows are in SingleMode, TimeAttackMode, WorldMode ... */
static int in_mode(const Path *p)
{
    for (int i = 0; i < p->n; i++) {
        size_t n = strlen(p->name[i]);
        if (n > 4 && strcmp(p->name[i] + n - 4, "Mode") == 0)
            return 1;
    }
    return 0;
}

static int is_named(const MovieController *clip, const char *const *names)
{
    const char *page;
    Path p = path_of(clip, &page);
    return called(&p, names);
}

int SwgClipIn(const MovieController *clip, const char *name)
{
    for (; clip; clip = clip->parentClip)
        if (strstr(SwgClipName(clip), name))
            return 1;
    return 0;
}

int SwgTallIsSide(const MovieController *clip) { return is_named(clip, s_side); }
int SwgTallIsGround(const MovieController *clip) { return is_named(clip, s_moving) || is_named(clip, s_nasa); }

/* ---- the page ---- */
void SwgTallPage(int list)
{
    const RrView *v = rr_view();
    float top = v->safe_y0 + 6.0f, bottom = v->safe_y1, middle = (v->x0 + v->x1) * 0.5f;
    float k = TITLE_SCALE, room, panel, rows, space, y;

    s_page.list = list;
    s_page.pale = spot(k, k, 477.0f, TITLE_TOP, 474.0f, top);
    s_page.name = spot(k, k, 7.0f, 7.0f, 12.0f, top + 28.0f * k);
    s_page.head = top + 47.0f * k;
    s_page.help = spot(SWG_HELP_SCALE, SWG_HELP_SCALE, 0.0f, HELP_TOP + HELP_H, 0.0f, bottom);
    y = bottom - HELP_H * SWG_HELP_SCALE;

    room = y - s_page.head - 3.0f * GAP;
    panel = rr_minf(480.0f / (480 - PANEL_LEFT), room * 0.52f / (PANEL_BOTTOM - PANEL_TOP));
    rows = rr_clampf((room - panel * (PANEL_BOTTOM - PANEL_TOP)) / (LIST_BOTTOM - LIST_TOP), 0.8f, 2.0f);
    space = rr_maxf(room - panel * (PANEL_BOTTOM - PANEL_TOP) - rows * (LIST_BOTTOM - LIST_TOP), 0.0f) / 3.0f + GAP;
    s_page.panel = spot(panel, panel, (PANEL_LEFT + 480) * 0.5f, PANEL_TOP, middle, s_page.head + space);
    s_page.listTop = s_page.head + space + panel * (PANEL_BOTTOM - PANEL_TOP) + space * 0.5f;
    s_page.rows = spot(rows, rows, 7.0f, LIST_TOP, 16.0f, s_page.listTop + space * 0.5f);
    s_page.value = spot(rows, rows, 255.0f, LIST_TOP, 372.0f, s_page.listTop + space * 0.5f);

    k = 1.45f;
    s_page.middle = spot(k, k, 240.0f, 136.0f, middle, (top + bottom) * 0.5f);
    s_page.logo = spot(1.7f, 1.7f, 1.0f, 12.0f, 12.0f, top + 8.0f);
    k = 1.25f;
    room = (top + 110.0f + y) * 0.5f;
    s_page.drum = spot(k, k, 460.0f, BAND, 470.0f, room);
    s_page.arrows = spot(1.6f, 1.6f, 50.0f, BAND, 34.0f, room);
}

/* ---- the things ---- */
/* A thing of the middle that would be wider than the window is smaller. */
static SwgSpot middle_spot(const SwgThing *t)
{
    SwgSpot s = s_page.middle;
    float far = rr_maxf(fabsf(t->x0 - 240.0f), fabsf(t->x1 - 240.0f)) * 2.0f;

    float most = t->sprite < 0 ? 464.0f : 530.0f;       /* the title's picture has empty ends */

    if (t->known && !t->band && far * s.sx > most && (t->sprite < 0 || t->x1 - t->x0 > 400.0f)) {
        float k = most / far, at = (t->y0 + t->y1) * 0.5f;
        return spot(k, k, 240.0f, at, s.ox + 240.0f * s.sx, s.oy + at * s.sy);
    }
    return s;
}

static SwgSpot main_menu_spot(const SwgThing *t)
{
    SwgSpot s = s_page.drum;

    switch (SwgMenuPartOf(t)) {
    case SWG_MENU_LOGO:
        return s_page.logo;
    case SWG_MENU_ARROWS:
        return s_page.arrows;
    case SWG_MENU_STRIPE:
        s.oy += BAND * (s.sy - 4.5f);
        s.sy = 4.5f;
        return s;
    case SWG_MENU_DRUM:
        break;
    }
    return s;
}

/* Of a bar with its arrows: as high above or below its row's middle as it was. */
static SwgSpot bar_spot(const SwgThing *t)
{
    const SwgSpot *r = &s_page.rows;
    float at = (t->y0 + t->y1) * 0.5f;
    return spot(1.2f, 1.2f, 123.0f, at, 108.0f, r->oy + at * r->sy);
}

/* A thing at the foot of the page: the line of help, and the band behind it. */
static int at_foot(const SwgThing *t) { return t->known && t->y0 >= HELP_TOP - 2.0f; }

SwgPart SwgPartOf(const SwgThing *t, int list)
{
    const char *page;
    Path p = path_of(t->clip, &page);
    int menu = strcmp(page, "rrm_300") == 0, over = t->over || called(&p, s_over);

    if (t->cover)
        return SWG_PART_COVER;
    if (called(&p, s_moving) || (menu && called(&p, s_nasa)))
        return SWG_PART_GROUND;
    if (called(&p, s_code))
        return SWG_PART_CODE;
    if (!list && !menu && !(at_foot(t) && (t->band || (t->sprite < 0 && t->x0 < 20.0f))))
        return SWG_PART_MIDDLE;
    if (at_foot(t) && t->y1 < 276.0f)
        return SWG_PART_HELP;
    if (menu)
        return t->band && t->y0 <= 1.0f ? SWG_PART_MENU_HEAD : SWG_PART_MENU;
    if (over || (p.n && !p.name[p.n - 1][0] && strcmp(page, "WirelessMenu") == 0))
        return SWG_PART_MIDDLE;
    if (called(&p, s_side))
        return SWG_PART_SIDE;
    if (called(&p, s_stripe))
        return SWG_PART_STRIPE;
    if (called(&p, s_band))
        return SWG_PART_BAND;
    if (t->known && t->y0 <= 1.0f && t->y1 <= BAR + 2.0f && t->y1 > 0.0f && t->band)
        return SWG_PART_HEAD;
    if (t->known && t->y0 >= 0.0f && t->y1 <= 32.0f)
        return t->sprite >= 0 ? SWG_PART_PALE : SWG_PART_NAME;
    if (called(&p, s_values))
        return SWG_PART_VALUE;
    if (called(&p, s_bars))
        return SWG_PART_BARS;
    if (in_mode(&p) || (!called(&p, s_panel) && called(&p, s_rows)))
        return SWG_PART_ROWS;
    return SWG_PART_PANEL;
}

SwgMenuPart SwgMenuPartOf(const SwgThing *t)
{
    float w = t->x1 - t->x0, h = t->y1 - t->y0;

    if (t->sprite >= 0 && t->x1 <= 200.0f && t->y1 <= 72.0f)
        return SWG_MENU_LOGO;
    if (t->sprite >= 0 && w < 40.0f && h < 80.0f && t->x1 < 90.0f)          /* one picture */
        return SWG_MENU_ARROWS;
    if (t->sprite >= 0 && w < 100.0f && h > 260.0f)                         /* from top to bottom */
        return SWG_MENU_STRIPE;
    return SWG_MENU_DRUM;
}

/* edges: of those that go on to the window's, the ones that shall not are taken away. */
SwgSpot SwgTallSpot(const SwgThing *t, uint8_t *edges)
{
    const RrView *v = rr_view();
    float cover = rr_maxf(v->kx, v->ky), width = rr_maxf(t->x1 - t->x0, 1.0f);
    SwgSpot s;

    switch (SwgPartOf(t, s_page.list)) {
    case SWG_PART_COVER:
        return spot(cover, cover, 240.0f, 136.0f, 240.0f, 136.0f);
    case SWG_PART_GROUND:
        return spot(1.6f, 1.6f, 240.0f, 136.0f, 240.0f, 136.0f);
    case SWG_PART_CODE:
        return spot(s_page.middle.sx, s_page.middle.sy, 11.0f, 0.0f, 16.0f, s_page.middle.oy);
    case SWG_PART_MIDDLE:
        return middle_spot(t);
    case SWG_PART_HELP:
        return s_page.help;
    case SWG_PART_MENU_HEAD:
        return spot(1.0f, 1.0f, 0.0f, 0.0f, 0.0f, v->safe_y0);
    case SWG_PART_MENU:
        return main_menu_spot(t);
    case SWG_PART_SIDE:
        *edges &= (uint8_t)~SWG_EDGE_TOP;
        return spot(480.0f / width, 1.0f, 0.0f, 0.0f, 0.0f, s_page.listTop);
    case SWG_PART_STRIPE:
        s = s_page.panel;
        *edges &= (uint8_t)~SWG_EDGE_BOTTOM;
        s.sy = (s_page.listTop - s_page.head) / 272.0f;
        s.oy = s_page.head;
        return s;
    case SWG_PART_BAND:
        s = s_page.rows;
        s.sx = t->band ? 1.0f : 480.0f / width;
        s.ox = 0.0f;
        return s;
    case SWG_PART_HEAD:
        return spot(1.0f, (s_page.head - v->safe_y0) / BAR, 0.0f, 0.0f, 0.0f, v->safe_y0);
    case SWG_PART_PALE:
        return s_page.pale;
    case SWG_PART_NAME:
        return s_page.name;
    case SWG_PART_VALUE:
        return s_page.value;
    case SWG_PART_BARS:
        return bar_spot(t);
    case SWG_PART_ROWS:
        return s_page.rows;
    case SWG_PART_PANEL:
        break;
    }
    return s_page.panel;
}

/* The rows take the whole width: beside a row's words is the row too. */
float SwgTallRowX(const SwgSpot *s, float x)
{
    return s->sx == s_page.rows.sx && s->ox == s_page.rows.ox ? rr_minf(x, 100.0f) : x;
}
