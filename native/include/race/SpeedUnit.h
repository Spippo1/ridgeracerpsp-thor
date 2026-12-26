/* SpeedUnit.h: whether speeds are shown in miles, and the course numbers of the menus. */
#ifndef RACE_SPEEDUNIT_H
#define RACE_SPEEDUNIT_H

#include "rr/rr_types.h"

extern int8_t g_speedUnitMph;

/* Whether anything is shown in miles. The original asks the language, which on the American disc is always the American
   one for English; here it is kilometres everywhere, or miles with RR_MPH=1. The save's own word for it stays what the
   original makes it. The labels are those of the American texts: PromptText.c changes them. */
int ShowMiles(void);
void SetSpeedUnitMph(int mph);          /* what the save says; nothing without ShowMiles */
int GetSpeedUnitMph(void);
int ConvertSpeed(int kmh);              /* to the unit chosen */
int MenuTrackToCourse(uint32_t i);

#endif
