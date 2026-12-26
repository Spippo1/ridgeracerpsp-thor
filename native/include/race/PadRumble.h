/* PadRumble.h: what the player's car does to the hands: the controller's motors, or a phone's. The original has none
 * of it. */
#ifndef RACE_PADRUMBLE_H
#define RACE_PADRUMBLE_H

typedef struct CCarBufferPSP CCarBufferPSP;

/* A hit of this tick, 0 none, else 0.6 to 1. */
float CarHitStrength(const CCarBufferPSP *c);
void StepPadRumble(void);       /* a tick of the race, after its cars have moved */

#endif
