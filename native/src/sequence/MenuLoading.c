/* MenuLoading.c: the loading screen. Its movie runs until it hears that loading is over. */
#include <stdio.h>
#include <stdlib.h>

#include "MenuInt.h"
#include "NetTexts.h"
#include "rr/rr_math.h"
#include "rr/rr_os.h"
#include "rr/rr_view.h"
#include "sequence/MenuLoading.h"

#define OWNER (((CLoadingSub *)self)->owner)

/* @from 0x018fcc */
void CLoading_Init(CLoading *self)
{
    CBaseMenu_Init(&self->base);
    self->base.vt = &g_CLoadingVtbl;
    CSwgSub_Init(&self->sub.base);
    self->sub.base.vt = &g_CLoadingSubVtbl;
}

/* @from 0x076c14 */
void CLoading_Fini(CLoading *self)
{
    MenuSub_Fini(&self->sub.base);
    CBaseMenu_Fini(&self->base);
}

/* @from 0x076c78 */
void CLoading_Delete(CLoading *self)
{
    CLoading_Fini(self);
    free(self);
}

/* @from 0x076d50 */
int CLoading_SetSettings(CLoading *self, const CMenuData *data, int unused) { return 0; }
/* @from 0x076d58 */
int CLoading_GetSettings(CLoading *self, CMenuData *data, int unused) { return 0; }

/* @from 0x076328 */
void CLoading_Setup(CLoading *self, const SwgData *movie, const TexPack *textures)
{
    self->sub.owner = self;
    MenuOpenMovie(&self->base, &self->sub.base, movie, textures, self->textures, RR_COUNT(self->textures));
    self->restartRequested = false;
    self->base.moviePlaying = false;
}

/* ---- the race that is loaded ---- */
/* The names are kept: the menus' texts may be gone before the loading is over. */
static struct { char course[64], car[96]; int ticks; } s_race;

void LoadingSetRace(int course, int car, int carClass)
{
    enum { COURSE_NAME = 13001000, CAR_NAME = 14002000, CLASS_NAME = 14004004, COURSES = 24 };

    memset(&s_race, 0, sizeof s_race);
    if (!course)
        return;
    snprintf(s_race.course, sizeof s_race.course, "%s",
             NetTexts_Message(COURSE_NAME + (course > COURSES ? course - COURSES : course)));
    snprintf(s_race.car, sizeof s_race.car, "%s", NetTexts_Message(CLASS_NAME + carClass));
    size_t n = strlen(s_race.car);
    snprintf(s_race.car + n, sizeof s_race.car - n, "   %s", NetTexts_Message(CAR_NAME + car));
}

/* The menus' crosses. */
static void draw_crosses(GfxList *l, const RrView *v, float alpha)
{
    enum { STEP = 47, ARM = 3 };
    const GfxColor cross = (GfxColor)(56.0f * alpha) << 24;
    int across = (int)(v->w / STEP) + 1, down = (int)(v->h / STEP) + 1, n = 0;

    gfx_disable(l, GFX_TEXTURE);
    GfxVtx *box = gfx_vtx(across * down * 4);
    for (int i = 0; i < across * down; i++) {
        float x = v->x0 + (float)(i % across) * STEP + 14.0f, y = v->y0 + (float)(i / across) * STEP + 14.0f;
        box[n++] = (GfxVtx){ .x = x - ARM, .y = y, .color = cross };
        box[n++] = (GfxVtx){ .x = x + ARM + 1, .y = y + 1, .color = cross };
        box[n++] = (GfxVtx){ .x = x, .y = y - ARM, .color = cross };
        box[n++] = (GfxVtx){ .x = x + 1, .y = y + ARM + 1, .color = cross };
    }
    gfx_draw_2d(l, GFX_SPRITES, GFX_V_COLOR, box, n);
    gfx_enable(l, GFX_TEXTURE);
}

/* The course's name on a line across the window's foot, the car's below it: where the page before had the car's. The
   movie has the middle. */
void LoadingDrawRace(void)
{
    enum { FADE = 16 };
    const RrView *window = rr_view();
    GfxList *l = gfx_frame();
    float left, right, line, name = 26.0f, small = 13.0f, alpha, w;
    GfxColor ink;

    if (!s_race.course[0] || window->tall || window->menu_k >= 1.0f)
        return;
    const RrView v = rr_view_menu();
    left = v.safe_x0 + 20.0f;
    right = v.safe_x1 - 14.0f;
    line = v.safe_y1 - 46.0f;
    s_race.ticks++;
    alpha = rr_minf((float)s_race.ticks / FADE, 1.0f);
    ink = (GfxColor)(255.0f * alpha) << 24 | 0x202020;
    w = os_ui_width(s_race.course, name);
    if (w > right - left)
        name *= (right - left) / w;

    gfx_object(l, NULL, 0);
    gfx_anchor(l, GFX_ANCHOR_MENU);
    gfx_blend(l, GFX_OP_ADD, GFX_F_SRC_ALPHA, GFX_F_ONE_MINUS_SRC_ALPHA, 0, 0);
    gfx_enable(l, GFX_BLEND);
    gfx_disable(l, GFX_DEPTH_TEST);
    draw_crosses(l, &v, alpha);
    os_ui_text(l, left, line - 8.0f - name, name, ink, s_race.course);
    os_ui_text(l, left, line + 9.0f, small, ink, s_race.car);
    gfx_disable(l, GFX_TEXTURE);
    GfxVtx *box = gfx_vtx(2);
    box[0] = (GfxVtx){ .x = left, .y = line, .color = ink };
    box[1] = (GfxVtx){ .x = right, .y = line + 1.0f, .color = ink };
    gfx_draw_2d(l, GFX_SPRITES, GFX_V_COLOR, box, 2);
    gfx_enable(l, GFX_TEXTURE);
    gfx_anchor(l, GFX_ANCHOR_CENTRE);
}

/* @from 0x07649c */
void CLoading_Close(CLoading *self) { SwgMovieRelease(menu_player(&self->base)); }

/* @from 0x076d44 */
void CLoading_LoadingFinished(CLoading *self) { self->restartRequested = true; }

/* @from 0x076300 */
int CLoadingSub_AnswerQuery(CSwgSub *self, int id)
{
    if (id != 0)
        return 0;
    bool requested = OWNER->restartRequested;
    OWNER->restartRequested = false;
    return requested;
}

/* @from 0x076320 */
void CLoadingSub_HandleEvent(CSwgSub *self, int id, int value) { (void)self; }

const CSwgSubVtbl g_CLoadingSubVtbl = {
    .destroy = MenuSub_Fini, .answerQuery = CLoadingSub_AnswerQuery,
    .answerIndexedQuery = MenuSub_AnswerIndexedQuery, .answerFloatQuery = MenuSub_AnswerFloatQuery,
    .handleEvent = CLoadingSub_HandleEvent, .handleFloatEvent = MenuSub_HandleFloatEvent,
    .drawModel = MenuSub_DrawModel, .emptySlot8 = MenuSub_EmptySlot8, .drawItem = MenuSub_DrawItem,
    .handleCommand = MenuSub_HandleCommand,
};

MENU_COMMON_SLOTS(CLoading)
MENU_VOID_SLOT(CLoading_LoadingFinished, (CBaseMenu *m), ((CLoading *)m))

const CBaseMenuVtbl g_CLoadingVtbl = {
    MENU_COMMON_ENTRIES(CLoading),
    .SetTextures = CBaseMenu_SetTextures, .AddTextures = CBaseMenu_AddTextures,
    .RemoveTextures = CBaseMenu_RemoveTextures, .StepMovie = BaseMenuStepMovie,
    .TakeResult = CBaseMenu_TakeResult, .ShowWirelessLanError = CBaseMenu_ShowWirelessLanError,
    .ShowWirelessSwitchOffType2 = CBaseMenu_ShowWirelessSwitchOffType2,
    .ShowWirelessCError = CBaseMenu_ShowWirelessCError, .StepTakeover = BaseMenuStepTakeover,
    .StepPad = CBaseMenu_StepPad, .ReleaseCarModel = BaseMenuReleaseCarModel,
    .LoadingFinished = CLoading_LoadingFinished_slot, .RallyXLoaded = BaseMenuRallyXLoaded,
    .GetStartMenuRecord = BaseMenuGetStartMenuRecord, .GetMusicTextTable = BaseMenuGetMusicTextTable,
    .SetCourse = BaseMenuSetCourse, .GetCourse = BaseMenuGetCourse,
};
