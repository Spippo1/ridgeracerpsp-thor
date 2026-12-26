/* Far scenery (race/Scenery.h). */
#include "race/Scenery.h"

#include <stdlib.h>
#include <string.h>

#include "race/RidgeCarBase.h"
#include "rr/rr_os.h"
#include "sequence/InfoBase.h"

static struct {
    const CourseEvents *ev;     /* NULL: this course has none */
    int32_t points, events;
    int32_t *first;             /* per object in the order of drawing: where its pieces' bytes begin; one more at the end */
    int32_t *fine;              /* and the object to draw in its place: another when this is the coarse one of two */
    uint8_t *mark;              /* what is drawn from the cell asked for last */
    int32_t *cell;              /* per cell: where its additions begin in add; one more at the end */
    int32_t *add;
    struct { int32_t begin, length; } *stretch;         /* per event; length 0: as the course has it */
} s;

void Scenery_Drop(void)
{
    free(s.first);
    free(s.fine);
    free(s.mark);
    free(s.cell);
    free(s.add);
    free(s.stretch);
    memset(&s, 0, sizeof s);
}

static void *Room(size_t n, size_t size)
{
    void *p = calloc(n, size);

    if (!p)
        abort();
    return p;
}

static int32_t Number(const uint8_t **p)
{
    int32_t v = 0;

    for (int shift = 0;; shift += 7) {
        uint8_t b = *(*p)++;

        v |= (int32_t)(b & 127) << shift;
        if (b < 128)
            return v;
    }
}

static int32_t Corners(const CourseObject *o)
{
    int32_t n = 0;

    for (uint32_t p = 0; o->model && p < o->model->npieces; p++)
        for (uint32_t g = 0; g < o->model->piece[p]->ngroups; g++)
            for (uint32_t m = 0; m < o->model->piece[p]->group[g]->nmeshes; m++) {
                const GfxMesh *mesh = &o->model->piece[p]->group[g]->mesh[m]->mesh;

                n += (int32_t)(mesh->idx ? mesh->nidx : mesh->nvtx);
            }
    return n;
}

static const CourseObject *Drawn(const CourseEvents *ev, int32_t k) { return &ev->objects[ev->order[k].obj]; }

/* Four courses have an object twice under one name, one for near and one for far. */
static int Twins(const CourseObject *a, const CourseObject *b)
{
    return a->name && b->name && !strcmp(a->name, b->name) && a->nBoxes == b->nBoxes && a->type == b->type;
}

void Scenery_Load(const CourseEvents *ev, int32_t points, int32_t events)
{
    const SceneryCourse *c = g_sceneryCourses;
    const CourseEventsFile *h = ev->header;
    const uint8_t *p;
    int32_t n = 0, total = 0;

    Scenery_Drop();
    while (c->points != points || c->reversed != (ev->reverseLength != -1))
        if (++c == g_sceneryCourses + SCENERY_COURSES)
            return;
    for (int32_t k = 0; k < h->nOrder; k++)
        total += Drawn(ev, k)->nBoxes;
    if (c->cells != h->nEntries || c->objects != h->nOrder || c->pieces != total || c->events != events)
        return;

    s.first = Room((size_t)h->nOrder + 1, sizeof *s.first);
    s.fine = Room((size_t)h->nOrder + 1, sizeof *s.fine);
    s.mark = Room((size_t)total + 1, 1);
    for (int32_t k = 0; k < h->nOrder; k++) {
        s.first[k + 1] = s.first[k] + Drawn(ev, k)->nBoxes;
        s.fine[k] = k;
    }
    for (int32_t a = 0; a < h->nOrder; a++)
        for (int32_t b = a + 1; b < h->nOrder; b++)
            if (Twins(Drawn(ev, a), Drawn(ev, b))) {
                int second = Corners(Drawn(ev, a)) < Corners(Drawn(ev, b));

                s.fine[second ? a : b] = second ? b : a;
            }

    s.cell = Room((size_t)h->nEntries + 1, sizeof *s.cell);
    for (int pass = 0; pass < 2; pass++) {              /* counts, then keeps */
        p = g_sceneryBytes + c->start;
        n = 0;
        for (int32_t e = 0; e < h->nEntries; e++) {
            int32_t at = -1;

            s.cell[e] = n;
            for (int32_t i = Number(&p); 0 < i; i--, n++) {
                at += Number(&p) + 1;
                if (pass)
                    s.add[n] = at;
            }
        }
        s.cell[h->nEntries] = n;
        if (!pass)
            s.add = Room((size_t)n + 1, sizeof *s.add);
    }
    s.stretch = Room((size_t)events + 1, sizeof *s.stretch);
    for (int32_t i = Number(&p), at = -1; 0 < i; i--) {
        at += Number(&p) + 1;
        s.stretch[at].begin = Number(&p);
        s.stretch[at].length = Number(&p);
    }
    s.points = points;
    s.events = events;
    s.ev = ev;
}

int Scenery_On(void)
{
    return s.ev && s.ev == g_currentCourseEvents && os_far_scenery() && g_raceInfo && !g_raceInfo->replay;
}

const uint8_t *Scenery_FromCell(int32_t cell)
{
    const uint8_t *run = s.ev->groups[0].runs[cell];
    int32_t n = s.ev->header->nOrder;

    memset(s.mark, 0, (size_t)s.first[n]);
    for (int32_t k = 0; k < n; k++, run++)
        for (int32_t at = s.first[s.fine[k]]; *run != 255;) {
            at += *run++;
            for (int32_t j = *run++; 0 < j; j--)
                s.mark[at++] = SCENERY_OWN;
        }
    for (int32_t i = s.cell[cell]; i < s.cell[cell + 1]; i++)
        if (!s.mark[s.add[i]])
            s.mark[s.add[i]] = SCENERY_ADDED;
    return s.mark;
}

int Scenery_Event(int32_t event, int32_t pos)
{
    int32_t d;

    if (!Scenery_On() || event < 0 || s.events <= event || !s.stretch[event].length)
        return SCENERY_NOT_MINE;
    d = (pos - s.stretch[event].begin) % s.points;
    if (d < 0)
        d += s.points;
    return d <= s.stretch[event].length ? SCENERY_SHOWN : SCENERY_HIDDEN;
}
