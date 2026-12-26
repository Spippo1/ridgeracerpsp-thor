/* Scenery.h: far scenery. The course's lists of what is seen from where (CourseEvents.h) were made for the PSP: walls,
 * trees, signs and lamps are left out beyond 100 to 500 metres, and at the next cell of the map all that is new appears at
 * once, in plain view. Most of what a list leaves out must stay out all the same: a hill that crosses a tunnel, the
 * mountains of another part of the course.
 *
 * So a program drove every course both ways, in three lanes, and looked at what came into a list while it could be seen
 * from where the car was. That was given to the cells before, back to where something hides it or it leaves the view; not
 * where it would cover the road or much of the picture. The same for the trees, lamps, screens and flags that stand along
 * the road and are switched on by the position on it (EventBuffer.c): each has a stretch that begins and ends out of
 * sight, and no greatest distance. SceneryTable.c holds the result.
 *
 * It is for the player's view of a race. Replays have cameras of their own and keep the original's lists. */
#ifndef RACE_SCENERY_H
#define RACE_SCENERY_H

#include "race/CourseEvents.h"
#include "rr/rr_types.h"

enum { SCENERY_COURSES = 24 };
typedef struct SceneryCourse {
    int32_t points;             /* road points, */
    int32_t reversed;           /* and which way they are driven: these two tell the courses apart */
    int32_t cells, objects, pieces, events;     /* must be the course's */
    int32_t start;              /* in g_sceneryBytes */
} SceneryCourse;
extern const SceneryCourse g_sceneryCourses[SCENERY_COURSES];
extern const uint8_t g_sceneryBytes[];

/* When a course has been set up, with its number of events, and when it goes. */
void Scenery_Load(const CourseEvents *ev, int32_t points, int32_t events);
void Scenery_Drop(void);
/* The player wants it (os_far_scenery), the course has it, and this is no replay. */
int Scenery_On(void);

/* What the main view draws from a cell: a byte for each piece of the objects, in the order they are drawn. */
enum { SCENERY_OWN = 1, SCENERY_ADDED = 2 };
const uint8_t *Scenery_FromCell(int32_t cell);

/* An event by its number in the block. */
enum { SCENERY_NOT_MINE, SCENERY_HIDDEN, SCENERY_SHOWN };
int Scenery_Event(int32_t event, int32_t pos);

#endif
