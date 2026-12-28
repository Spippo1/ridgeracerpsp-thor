/* savedir.c: the folder of the player's saves on a computer: "saves", in the game's own folder (host.h).
 *
 * The first time a copy of the game is played its folder is made from the saves there are: those of the copy played
 * last, whose place is noted in the player's own folder of the system, else those the game kept in that folder itself,
 * up to 1.05. They are copied, never moved, into a folder with another name, which gets its own when all are there: a
 * start that stops partway leaves nothing. Where the game's folder cannot be written (a Mac's app opened straight from
 * Downloads is in such a one) it plays with those saves where they are, and copies them when it can. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "host/host.h"
#include "host/desktop/savedir.h"
#include "setup.h"

#define NOTE "save-folder.txt"

/* a save or a setting; not a log, a note of a folder, a file half written, what a renderer keeps for this computer
   (it makes that again), or the game's data */
static int is_kept(const char *name)
{
    static const char *const not[] = { "log.txt", NOTE, "data-folder.txt", "vulkan_cache.bin", "vulkan_keys.bin", "data",
                                       "data.new", "data.old", "saves", "saves.new" };
    static const char *const ends[] = { ".new", ".tmp", ".d3d" };
    size_t n = strlen(name);
    for (size_t i = 0; i < sizeof not / sizeof *not; i++)
        if (!strcmp(name, not[i]))
            return 0;
    for (size_t i = 0; i < sizeof ends / sizeof *ends; i++)
        if (n > strlen(ends[i]) && !strcmp(name + n - strlen(ends[i]), ends[i]))
            return 0;
    return name[0] != '.';
}

/* all that is kept in from, with its folders, to the folder to, which is there. 1 when all was */
static int copy_all(const char *from, const char *to)
{
    char a[SETUP_PATH], b[SETUP_PATH];
    const char *name;
    int is_dir, ok = 1;
    host_dir *d = host_dir_open(from);
    if (!d)
        return !setup_is_dir(from);
    while ((name = host_dir_next(d, &is_dir, NULL)) != NULL) {
        if (!is_kept(name))
            continue;
        setup_join(a, sizeof a, from, name);
        setup_join(b, sizeof b, to, name);
        ok = (is_dir ? setup_mkdirs(b) && copy_all(a, b) : setup_copy_file(a, b, NULL, NULL)) && ok;
    }
    host_dir_close(d);
    return ok;
}

/* the saves folder of the copy played last, when it is still there */
static int noted(const char *own, char *out, size_t n)
{
    char p[SETUP_PATH], *t;
    setup_join(p, sizeof p, own, NOTE);
    if (!(t = setup_read_file(p, NULL)))
        return 0;
    snprintf(out, n, "%s", t);
    free(t);
    return out[0] && setup_is_dir(out);
}

static void note(const char *own, const char *saves)
{
    char p[SETUP_PATH], was[SETUP_PATH];
    if ((noted(own, was, sizeof was) && !strcmp(was, saves)) || !setup_mkdirs(own))
        return;
    setup_join(p, sizeof p, own, NOTE);
    setup_write_file(p, saves, strlen(saves));
}

const char *desktop_save_dir(const char *game, const char *own)
{
    static char dir[1024];                      /* (the most that host.h's callers have room for) */
    char from[SETUP_PATH], made[1040];
    const char *e = getenv("RR_SAVEDIR");
    if (dir[0])
        return dir;
    if (e && e[0]) {
        snprintf(dir, sizeof dir, "%s", e);
        setup_mkdirs(dir);
        return dir;
    }
    setup_join(dir, sizeof dir, game, "saves");
    if (setup_is_dir(dir) && setup_can_write(dir)) {
        note(own, dir);
        return dir;
    }
    if (!noted(own, from, sizeof from) || !strcmp(from, dir))
        snprintf(from, sizeof from, "%s", own);
    if (!setup_is_dir(dir) && setup_can_write(game)) {
        snprintf(made, sizeof made, "%s.new", dir);
        if (setup_rmtree(made) && setup_mkdirs(made) && copy_all(from, made) && setup_rename(made, dir)) {
            note(own, dir);
            return dir;
        }
        setup_rmtree(made);
    }
    snprintf(dir, sizeof dir, "%s", from);
    setup_mkdirs(dir);
    return dir;
}
