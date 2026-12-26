/* RacePanel.h: the race's display on a second screen, when the device has one (rr_os.h, os_panel_size): the course's map
 * in the middle, large, and the rest round it. The first screen then keeps the road, the mirror and what is said over the
 * road. Without a second screen, or with it turned off, everything is where the original has it. */
#ifndef RACE_RACEPANEL_H
#define RACE_RACEPANEL_H

#include "race/Decoration2D.h"
#include "rr/rr_gfx.h"

/* Whether this tick's display goes there; the target and the background are made then. */
bool RacePanel_Begin(GfxList *l);
/* The place there of sprite i of a piece: a number above 0, or 0 when it stays on the first screen. Sprites that no piece
   owns come with NULL. */
int32_t RacePanel_PlaceOf(C2DDecorationBase *piece, int32_t i);
/* What follows is drawn at that place. Its second part is the map's line, which takes the place of the map's picture. */
void RacePanel_GoTo(GfxList *l, int32_t place);
bool RacePanel_IsMapPicture(C2DDecorationBase *piece, int32_t i);
void RacePanel_DrawMap(GfxList *l, C2DDecorationBase *piece);
void RacePanel_End(GfxList *l);
/* The end of a tick, before its list is complete: a tick without the display shows the background alone. */
void RacePanel_EndTick(void);

#endif
