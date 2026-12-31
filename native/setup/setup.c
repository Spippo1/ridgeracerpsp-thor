/* setup.c: the player's disc made into the game's data folder, and that folder found again (setup.h).
 *
 * The folder is made beside its place (data.new) and renamed when it is whole, so a setup that stops partway, or an
 * app closed in the middle of one, leaves the old data or none. */
#include <stdlib.h>
#include <string.h>
#include "setup.h"
#include "md5.h"
#include "rr/rr_pack.h"
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <pthread.h>
#endif

#define DATA "rrdata.bin"
#define KEPT "disc.bin"
#define DONE "setup.txt"
#define SPARE (64ull << 20)                     /* room left free */

static void say(setup_progress cb, void *ctx, double f, const char *s)
{
    if (cb)
        cb(ctx, f, s);
}

/* ---- the disc ------------------------------------------------------------------------------- */
static int hash_file(const char *path, char hex[33], setup_progress cb, void *ctx, double part, volatile int *cancel)
{
    enum { PART = 1 << 20 };
    uint64_t size = setup_file_size(path), at = 0;
    FILE *f = setup_fopen(path, "rb");
    uint8_t *buf = malloc(PART), d[16];
    size_t n;
    Md5 m;
    int ok = f && buf && size;

    md5_begin(&m);
    while (ok && (n = fread(buf, 1, PART, f)) > 0) {
        md5_add(&m, buf, n);
        at += n;
        say(cb, ctx, part * (double)at / (double)size, NULL);
        ok = !cancel || !*cancel;
    }
    ok = ok && at == size;
    if (f)
        fclose(f);
    free(buf);
    md5_end(&m, d);
    md5_hex(d, hex);
    return ok;
}

/* why a file that is no plain image of a disc is none, when that can be told */
static const char *other_kind(const char *path)
{
    char head[8] = "";
    FILE *f = setup_fopen(path, "rb");
    if (f) {
        if (fread(head, 1, sizeof head, f) != sizeof head)
            head[0] = 0;
        fclose(f);
    }
    if (!memcmp(head, "CISO", 4) || !memcmp(head, "ZISO", 4) || !memcmp(head, "JISO", 4) || !memcmp(head, "MComprHD", 8)
        || !memcmp(head, "DAX", 4))
        return "This is a compressed disc image. Expand it to a plain .iso first (the tool that made it can), then choose that.";
    if (!memcmp(head, "PK\3\4", 4) || !memcmp(head, "7z\xbc\xaf", 4) || !memcmp(head, "Rar!", 4))
        return "This is an archive. Unpack it first and choose the .iso in it.";
    return NULL;
}

typedef struct half { setup_progress cb; void *ctx; } half;
static void second_half(void *ctx, int stage, int i, int n, const char *name)
{
    half *h = ctx;
    (void)stage, (void)name;
    say(h->cb, h->ctx, 0.5 + 0.5 * i / n, NULL);
}

int setup_check_disc(const char *path, setup_check *out, setup_progress cb, void *ctx, volatile int *cancel)
{
    char why[512] = "", md5[33];
    const char *kind;
    half h = { cb, ctx };
    RrcJob sum = { .disc = path, .progress = second_half, .ctx = &h, .cancel = cancel };

    memset(out, 0, sizeof *out);
    if (!hash_file(path, out->md5, cb, ctx, 1, cancel)) {
        out->md5[0] = 0;
        snprintf(out->note, sizeof out->note, "%s", cancel && *cancel ? "Not checked." : "The file could not be read.");
        return 0;
    }
    if (!strcmp(out->md5, SETUP_DISC_MD5)) {
        out->ok = out->match = 1;
        snprintf(out->note, sizeof out->note, SETUP_DISC_NAME ".");
    } else if (!rrc_check_disc(path, why, sizeof why)) {
        if ((kind = other_kind(path)) != NULL)
            snprintf(out->note, sizeof out->note, "%s", kind);
        else
            snprintf(out->note, sizeof out->note, "This is not an image of " SETUP_DISC_NAME ", " SETUP_DISC_ID ": %s.",
                     strstr(why, "is not an image") ? "it is no image of a PSP disc" : why);
    } else if (rrc_keep_disc(&sum)) {           /* another dump: is all that the game takes from it the same? */
        md5_hex(sum.md5, md5);
        out->ok = !strcmp(md5, setup_kept_md5);
        snprintf(out->note, sizeof out->note, out->ok ? SETUP_DISC_NAME ", another dump of it: all that the game takes from it is the same."
                 : "This is the right disc, but its data is changed or damaged: only an original " SETUP_DISC_NAME " will do.");
    } else {
        snprintf(out->note, sizeof out->note, "This image is damaged: %s.", sum.error);
    }
    return out->ok;
}

/* ---- the folder -------------------------------------------------------------------------- */
enum { NONE, OLD, READY };                  /* no data; what is kept of the disc is there; play */
static char s_dir[SETUP_PATH];              /* the data folder */
static char s_from[SETUP_PATH];             /* another copy's, to be taken */
static int s_moving;                        /* that one is this game's too, and goes when it was taken */

const char *setup_data_dir(void) { return s_dir; }

const char *setup_data_file(void)
{
    static char p[SETUP_PATH + 32];
    setup_join(p, sizeof p, s_dir, DATA);
    return p;
}

static uint64_t size_in(const char *dir, const char *name)
{
    char p[SETUP_PATH + 32];
    setup_join(p, sizeof p, dir, name);
    return setup_file_size(p);
}

static void drop_in(const char *dir, const char *name)
{
    char p[SETUP_PATH + 32];
    setup_join(p, sizeof p, dir, name);
    setup_rmtree(p);
}

static int state(const char *dir)
{
    char p[SETUP_PATH + 32], *t;
    size_t n = 0;
    int same;
    if (size_in(dir, KEPT) != setup_kept_size)
        return NONE;
    setup_join(p, sizeof p, dir, DONE);
    t = setup_read_file(p, &n);
    same = t && n >= 6 + 32 && !memcmp(t, "build=", 6) && !memcmp(t + 6, setup_pack_md5, 32);
    free(t);
    return same && size_in(dir, DATA) == setup_pack_size ? READY : OLD;
}

/* the player's own note of the folder played from last */
static int note_path(char *out, size_t n)
{
    if (!setup_beside() || !setup_home())
        return 0;
    setup_join(out, n, setup_home(), "data-folder.txt");
    return 1;
}

static int noted(char *out, size_t n)
{
    char p[SETUP_PATH + 32], *t;
    size_t k = 0;
    if (!note_path(p, sizeof p) || !(t = setup_read_file(p, &k)))
        return 0;
    snprintf(out, n, "%s", k < n ? t : "");
    free(t);
    return out[0] != 0;
}

static void note(void)
{
    char p[SETUP_PATH + 32], was[SETUP_PATH];
    if (!note_path(p, sizeof p) || (noted(was, sizeof was) && !strcmp(was, s_dir)))
        return;
    if (setup_mkdirs(setup_home()))
        setup_write_file(p, s_dir, strlen(s_dir));
}

static void find(void)
{
    const char *e = getenv("RR_DATADIR"), *beside = setup_beside(), *home = setup_home();
    char own[SETUP_PATH] = "", here[SETUP_PATH];
    int now;
    s_from[0] = 0;
    s_moving = 0;
    if (e && e[0]) {
        snprintf(s_dir, sizeof s_dir, "%s", e);
        return;
    }
    if (home)
        setup_join(own, sizeof own, home, "data");
    if (!beside) {
        snprintf(s_dir, sizeof s_dir, "%s", own);
        return;
    }
    setup_join(here, sizeof here, beside, "data");
    snprintf(s_dir, sizeof s_dir, "%s", here);
    now = state(here);
    if (now == READY || !own[0])
        return;
    if (!setup_can_write(beside)) {
        snprintf(s_dir, sizeof s_dir, "%s", own);
        if (now != NONE)
            snprintf(s_from, sizeof s_from, "%s", here);
    } else if (now == NONE && state(own) != NONE) {
        /* data that is in the player's own folder comes to the game's as soon as that can be written */
        setup_rmtree(here);
        if (!setup_rename(own, here)) {         /* (another disk) */
            snprintf(s_from, sizeof s_from, "%s", own);
            s_moving = 1;
        }
    }
}

/* ---- the work ----------------------------------------------------------------------------- */
typedef struct job {
    setup_progress cb;
    void *ctx;
    volatile int *cancel;
    char *err;
    size_t n;
    double from, to;                        /* the part of the bar that a step has */
} job;

static int stopped(const job *j)
{
    if (!j->cancel || !*j->cancel)
        return 0;
    setup_error(j->err, j->n, "The setup was stopped.");
    return 1;
}

static int room(job *j, uint64_t need)
{
    uint64_t have = setup_free_space(s_dir);
    if (!have || have >= need + SPARE)
        return 1;
    setup_error(j->err, j->n, "There is not enough free space for the game's data: %.1f GB are needed in %s, and %.1f GB are free.",
                (double)(need + SPARE) / 1e9, s_dir, (double)have / 1e9);
    return 0;
}

static void converting(void *ctx, int stage, int i, int n, const char *name)
{
    /* where each stage begins, in what it takes of the time */
    static const double at[] = { 0, 0.60, 0.90, 0.99, 1 };
    static const char *const what[] = { "Converting cars, courses, menus and sounds", "Converting the music",
                                        "Converting the movies", "Writing the game's data" };
    job *j = ctx;
    char s[160];
    double f = (double)i / (n ? n : 1);

    (void)name;
    if (stage == RRC_KEEPING) {
        say(j->cb, j->ctx, j->from + (j->to - j->from) * f, "Reading the disc image");
        return;
    }
    if (stage == RRC_ARCHIVE)                   /* (the menus come first, and take the most of it) */
        f = i < 100 ? 0.85 * i / 100 : 0.85 + 0.15 * (i - 100) / (n - 100);
    if (stage == RRC_WRITING)
        snprintf(s, sizeof s, "%s", what[stage]);
    else
        snprintf(s, sizeof s, "%s (%d of %d)", what[stage], i + 1, n);
    say(j->cb, j->ctx, j->from + (j->to - j->from) * (at[stage] + (at[stage + 1] - at[stage]) * f), s);
}

/* rrdata.bin and, last of all, setup.txt, from the disc.bin in the same folder */
static int convert(job *j, const char *dir)
{
    char kept[SETUP_PATH + 32], data[SETUP_PATH + 32], done[SETUP_PATH + 32], md5[33], t[64];
    RrcJob c = { .disc = kept, .out = data, .progress = converting, .ctx = j, .cancel = j->cancel };

    setup_join(kept, sizeof kept, dir, KEPT);
    setup_join(data, sizeof data, dir, DATA);
    setup_join(done, sizeof done, dir, DONE);
    setup_rmtree(done);
    setup_rmtree(data);                         /* (another version's, which no other game reads) */
    drop_in(dir, DATA ".part");
    if (!room(j, setup_pack_size))
        return 0;
    if (!rrc_convert(&c)) {
        if (!stopped(j))
            setup_error(j->err, j->n, "The game's data could not be made: %s.", c.error);
        return 0;
    }
    md5_hex(c.md5, md5);
    if (c.size != setup_pack_size || strcmp(md5, setup_pack_md5)) {
        setup_rmtree(data);
        setup_error(j->err, j->n, "The converted data is not what it should be (MD5 %s, not %s).", md5, setup_pack_md5);
        return 0;
    }
    snprintf(t, sizeof t, "build=%s\n", setup_pack_md5);
    if (setup_sync(kept) && setup_sync(data) && setup_write_file(done, t, strlen(t)))
        return 1;
    setup_error(j->err, j->n, "The game's data could not be written to %s.", dir);
    return 0;
}

/* the new folder, empty */
static int begin(job *j, char made[SETUP_PATH + 8])
{
    snprintf(made, SETUP_PATH + 8, "%s.new", s_dir);
    if (setup_rmtree(made) && setup_mkdirs(made))
        return 1;
    setup_error(j->err, j->n, "The folder %s could not be made.", made);
    return 0;
}

/* into its place; the old one stays until it is there */
static int place(job *j, const char *made)
{
    char old[SETUP_PATH + 8];
    snprintf(old, sizeof old, "%s.old", s_dir);
    setup_rmtree(old);
    if (setup_exists(s_dir) && !setup_rename(s_dir, old)) {
        setup_error(j->err, j->n, "%s could not be replaced. Is a file in it open?", s_dir);
        return 0;
    }
    if (!setup_rename(made, s_dir)) {
        setup_rename(old, s_dir);
        setup_error(j->err, j->n, "%s could not be written.", s_dir);
        return 0;
    }
    setup_rmtree(old);
    return 1;
}

static int make(job *j, const char *disc)
{
    char made[SETUP_PATH + 8], kept[SETUP_PATH + 64], md5[33];
    RrcJob keep = { .disc = disc, .out = kept, .progress = converting, .ctx = j, .cancel = j->cancel };
    int ok;

    if (!begin(j, made))
        return 0;
    drop_in(s_dir, DONE);                       /* (what is there cannot be played, and nothing can be made of it) */
    drop_in(s_dir, DATA);
    drop_in(s_dir, KEPT);
    setup_join(kept, sizeof kept, made, KEPT);
    j->from = 0;
    j->to = 0.05;
    ok = room(j, setup_kept_size + setup_pack_size);
    if (ok && !rrc_keep_disc(&keep)) {
        ok = 0;
        if (!stopped(j))
            setup_error(j->err, j->n, "The disc image could not be read: %s.", keep.error);
    }
    md5_hex(keep.md5, md5);
    if (ok && strcmp(md5, setup_kept_md5)) {
        ok = 0;
        setup_error(j->err, j->n, "The disc image has changed or damaged data: only an original " SETUP_DISC_NAME " will do.");
    }
    j->from = 0.05;
    j->to = 1;
    ok = ok && convert(j, made) && !stopped(j) && place(j, made);
    if (!ok)
        setup_rmtree(made);
    return ok;
}

/* the data converted again, from what is kept in the folder */
static int update(job *j)
{
    char kept[SETUP_PATH + 32], md5[33];
    if (convert(j, s_dir))
        return 1;
    if (j->cancel && *j->cancel)
        return 0;
    setup_join(kept, sizeof kept, s_dir, KEPT);
    if (hash_file(kept, md5, NULL, NULL, 1, j->cancel) && strcmp(md5, setup_kept_md5)) {
        setup_rmtree(kept);
        setup_error(j->err, j->n, "The game's data is damaged. It has to be made from your disc image again.");
    }
    return 0;
}

typedef struct copying { job *j; uint64_t before, all; } copying;
static int copied(void *ctx, uint64_t done)
{
    copying *c = ctx;
    say(c->j->cb, c->j->ctx, c->j->from + (c->j->to - c->j->from) * (double)(c->before + done) / (double)c->all,
        "Bringing the game's data from the copy you had");
    return !c->j->cancel || !*c->j->cancel;
}

/* the data of the copy played before this one, which keeps its own */
static int take(job *j)
{
    static const char *const names[] = { KEPT, DATA, DONE };
    char made[SETUP_PATH + 8], from[SETUP_PATH + 32], to[SETUP_PATH + 64];
    int i, ok, all = state(s_from) == READY;
    copying c = { j, 0, setup_kept_size + (all ? setup_pack_size : 0) + 64 };

    j->to = all ? 1 : 0.05;
    ok = begin(j, made);
    for (i = 0; ok && i < (all ? 3 : 1); i++) {
        setup_join(from, sizeof from, s_from, names[i]);
        setup_join(to, sizeof to, made, names[i]);
        ok = setup_copy_file(from, to, copied, &c);
        c.before += setup_file_size(from);
        if (!ok && !stopped(j) && room(j, c.all))
            setup_error(j->err, j->n, "%s could not be copied to %s.", from, made);
    }
    ok = ok && place(j, made);
    if (!ok) {
        setup_rmtree(made);
        return 0;
    }
    j->from = j->to;
    j->to = 1;
    if (state(s_dir) != READY && !update(j))
        return 0;
    if (s_moving)
        setup_rmtree(s_from);
    return 1;
}

int setup_work(int why, const char *disc, setup_progress cb, void *ctx, volatile int *cancel, char *err, size_t n)
{
    job j = { cb, ctx, cancel, err, n, 0, 1 };
    int ok;
    if (err && n)
        err[0] = 0;
    say(cb, ctx, 0, "Starting");
    ok = why == SETUP_UPDATE ? update(&j) : why == SETUP_TAKE ? take(&j) : make(&j, disc);
    if (ok)
        say(cb, ctx, 1, "Done");
    return ok;
}

const char *setup_given;
int setup_go;

/* ---- a scripted run (--go): no window, what it does is said on stderr ------------------------ */
static int s_plain_why, s_plain_ok;

static void told(void *ctx, double f, const char *what)
{
    static int last = -1;
    (void)ctx;
    if (what && (int)(f * 20) != last) {
        last = (int)(f * 20);
        fprintf(stderr, "setup: %3d%%  %s\n", (int)(f * 100), what);
    }
}

#ifdef _WIN32
static DWORD WINAPI plain_main(LPVOID p)
#else
static void *plain_main(void *p)
#endif
{
    char err[1024];
    (void)p;
    s_plain_ok = setup_work(s_plain_why, setup_given, told, NULL, NULL, err, sizeof err);
    if (!s_plain_ok)
        fprintf(stderr, "setup: %s\n", err);
    return 0;
}

int setup_plain(int why)
{
    s_plain_why = why;
    s_plain_ok = 0;
    if (why == SETUP_ASK && !setup_given) {
        fprintf(stderr, "setup: the game's data is not made yet: --go needs --disc FILE\n");
        return 0;
    }
#ifdef _WIN32
    {
        HANDLE h = CreateThread(NULL, SETUP_STACK, plain_main, NULL, STACK_SIZE_PARAM_IS_A_RESERVATION, NULL);
        if (h) {
            WaitForSingleObject(h, INFINITE);
            CloseHandle(h);
        }
    }
#else
    {
        pthread_attr_t a;
        pthread_t t;
        pthread_attr_init(&a);
        pthread_attr_setstacksize(&a, SETUP_STACK);
        if (pthread_create(&t, &a, plain_main, NULL) == 0)
            pthread_join(t, NULL);
        pthread_attr_destroy(&a);
    }
#endif
    return s_plain_ok;
}

/* ---- the start ---------------------------------------------------------------------------- */
int setup_look(void)
{
    int now;
    find();
    now = state(s_dir);
    if (now == READY)
        return SETUP_READY;
    if (now == OLD)
        return SETUP_UPDATE;
    if (!s_from[0] && (!noted(s_from, sizeof s_from) || !strcmp(s_from, s_dir)))
        return SETUP_ASK;
    return state(s_from) != NONE ? SETUP_TAKE : SETUP_ASK;
}

int setup_first_launch(void)
{
    int why = setup_look();
    if (why != SETUP_READY && (!(setup_go ? setup_plain(why) : host_setup(why)) || state(s_dir) != READY))
        return 0;
    note();
    return 1;
}

void setup_forget(void) { drop_in(s_dir, DONE); }
