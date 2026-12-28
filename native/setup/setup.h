/* setup.h: a release's first launch: the game's data made from the player's own disc.
 *
 * A release is the finished game with none of the disc's data in it. The first time it is started it asks for the image of
 * the player's disc of Ridge Racer (USA), checks it by MD5, and makes its data folder:
 *
 *   rrdata.bin    the data as the game reads it (convert/, platform/os/pack.c), the same bytes on every system
 *   disc.bin      the files it was made from, as they are on the disc (rrc_keep_disc)
 *   setup.txt     which conversion made the first: written last, so a folder without it is not whole
 *
 * The disc image is not needed after that. A later version of the game that wants its data otherwise makes rrdata.bin again
 * from disc.bin, with nothing asked. So does a start that finds it damaged.
 *
 * Where the folder, "data", is:
 *   Windows, Linux   beside the game; where that cannot be written, in the player's own folder (host_own_dir). A new
 *                    version unpacked elsewhere copies the data of the one played last, whose place is noted there
 *   macOS            the same, the game's folder being "Ridge Racer Data" beside the app (in the app it would break
 *                    its signature, and go with it at an update)
 *   iOS              the app's Application Support, left out of backups
 *   Android          the app's own files that are left out of backups
 *
 * The work is here, in portable C. Each host has the screens (platform/host/.../setup_*) and asks for it. Paths are
 * UTF-8. A long call says how far it is and stops early, with an error, when *cancel is not zero. */
#ifndef RR_SETUP_H
#define RR_SETUP_H
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#define SETUP_PRODUCT "Ridge Racer"

/* status NULL: as before */
typedef void (*setup_progress)(void *ctx, double fraction, const char *status);

/* ---- the disc ------------------------------------------------------------------------------- */
#define SETUP_DISC_MD5  "ef89c58442f1c17ca3d060f0077d67b0"      /* Redump's */
#define SETUP_DISC_NAME "Ridge Racer (USA) (En,Fr,De,Es,It)"
#define SETUP_DISC_ID   "ULUS-10001"
typedef struct setup_check {
    int  ok;                                    /* the game's data can be made from it */
    int  match;                                 /* its MD5 is the one above */
    char md5[33];                               /* the file's own */
    char note[384];                             /* what it is */
} setup_check;
int setup_check_disc(const char *path, setup_check *out, setup_progress cb, void *ctx, volatile int *cancel);

/* ---- the first launch ------------------------------------------------------------------------- */
/* before the game's window: 1 when the data is there, made now if need be; 0 when the player has left. A start with
 * everything in place shows nothing */
int setup_first_launch(void);
const char *setup_data_file(void);              /* rrdata.bin, for rr_pack_open */
/* the data was damaged: setup_first_launch makes it again */
void setup_forget(void);

/* why the screens are shown: for the disc; to convert what is kept of it again, for a new version or because the data was
 * damaged; or for a copy of the game in a new place, which takes the other's data. The last two ask for nothing */
enum { SETUP_ASK, SETUP_UPDATE, SETUP_TAKE, SETUP_READY };
int setup_look(void);                           /* finds the folder: which of them it is now, or that all is there */
/* the work, on a thread of the screens' own with a stack of SETUP_STACK: 1, or 0 with the reason in err and nothing
 * half made left behind. disc: for SETUP_ASK */
int setup_work(int why, const char *disc, setup_progress cb, void *ctx, volatile int *cancel, char *err, size_t n);
#define SETUP_STACK (16u << 20)
const char *setup_data_dir(void);
/* a scripted run: the disc named beforehand (--disc), and --go, which sets up without a window and goes on to play; what
 * went wrong is then said on stderr, and the program ends */
extern const char *setup_given;
extern int setup_go;
int setup_plain(int why);                       /* the work without a window */

/* what the screens say, the same words everywhere */
#define SETUP_ASK_TITLE   "Your copy of the game"
#define SETUP_ASK_TEXT    "The game's data is copyrighted, so it is not included. The first time you play, it is made from your own " \
                          "disc: choose an image (.iso) of Ridge Racer for the USA (" SETUP_DISC_ID "), for the PSP. This takes a few " \
                          "minutes and about 2.7 GB of space."
#define SETUP_DISC_TITLE  "Ridge Racer: disc image"
#define SETUP_WORK_TITLE  "Setting up " SETUP_PRODUCT
#define SETUP_AGAIN_TITLE "Updating " SETUP_PRODUCT
#define SETUP_DONE_TITLE  SETUP_PRODUCT " is ready"
#define SETUP_DONE_TEXT   "Your disc image is no longer needed to play. You can archive it or remove it from this device."
#define SETUP_FAIL_TITLE  "The setup did not finish"

/* ---- supplied by each host's screens ------------------------------------------------------------ */
/* shows them and does the work, on the thread that keeps the windows: 1 to play, 0 when the player has left */
int host_setup(int why);
/* the folder of the game itself where data/ can be beside it, else NULL; and the player's own, where it is else */
const char *setup_beside(void);
const char *setup_home(void);

/* ---- what a player's data must be: release/build.sh has rrconvert --identity write it --------------- */
extern const uint64_t setup_kept_size, setup_pack_size;
extern const char setup_kept_md5[33], setup_pack_md5[33];

/* ---- files (files.c), on every system ------------------------------------------------------------- */
#ifdef _WIN32
#define SETUP_SEP '\\'
#else
#define SETUP_SEP '/'
#endif
#define SETUP_PATH 4096
FILE    *setup_fopen(const char *path, const char *mode);
uint64_t setup_file_size(const char *path);             /* 0 when there is none */
int      setup_is_dir(const char *path);
int      setup_exists(const char *path);
int      setup_mkdirs(const char *path);                /* with those above it; 1 when it is there */
int      setup_rmtree(const char *path);                /* with all in it; 1 when it is gone */
int      setup_rename(const char *from, const char *to);
int      setup_can_write(const char *dir);              /* makes it if need be */
uint64_t setup_free_space(const char *dir);             /* on its disk; 0: unknown */
int      setup_write_file(const char *path, const void *p, size_t n);
void    *setup_read_file(const char *path, size_t *n);  /* malloc'd, with a 0 after it; NULL when it cannot be read */
/* a copy; step (may be NULL) is told of the bytes copied, and stops it with 0. Shares the disk's blocks where it can */
int      setup_copy_file(const char *from, const char *to, int (*step)(void *ctx, uint64_t done), void *ctx);
int      setup_sync(const char *path);                  /* what was written is on the disk */
void     setup_join(char *out, size_t n, const char *a, const char *b);
void     setup_dirname(char *out, size_t n, const char *path);
void     setup_error(char *err, size_t n, const char *fmt, ...) __attribute__((format(printf, 3, 4)));
#endif
