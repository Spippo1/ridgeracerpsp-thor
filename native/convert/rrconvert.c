/* rrconvert.c: makes rrdata.bin from the user's own disc.
 *
 *     rrconvert DISC.iso OUT/rrdata.bin [--no-media]
 *     rrconvert --identity DISC.iso OUT/rrdata.bin OUT/identity.c     (release/build.sh)
 *
 * A release has it in the game, without main: setup/setup.c calls rrc_convert at the first launch, and rrc_keep_disc,
 * which puts the files the converter reads from the disc into one of their own (DiscKept below). That file is read
 * just as a disc is, so a later version can convert again without the disc.
 *
 * The disc is the USA release (ULUS-10001). The game's data are in RRP.DAT: the program (BOOT.BIN)
 * holds the table of its packages and files. Every package is read and unpacked, each file goes to
 * the converter of its kind (kind_of), and what the converter builds in memory is written with a
 * list of its pointers. Music and movies follow as blobs. The same disc gives the same bytes on every system.
 */
#if !defined(_WIN32)
#define _FILE_OFFSET_BITS 64
#define _GNU_SOURCE
#endif
#include "rr/rr_pack.h"
#include "rr/rr_gfx.h"
#include "os/pack_format.h"
#include "conv_font.h"
#include "md5.h"

#include <ctype.h>
#include <setjmp.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#define seek64(f, o) _fseeki64((f), (long long)(o), SEEK_SET)
#else
#include <sys/types.h>
#include <unistd.h>
#define seek64(f, o) fseeko((f), (off_t)(o), SEEK_SET)
#endif

enum { SECTOR = 2048 };

/* The USA program. */
enum { BOOT_SIZE = 2585164, IMAGE_DATA = 0x1b8ad0, IMAGE_END = 0x1d887c };
#define BOOT_HASH 0x59ce3b9a238b7783ull
/* Where a section's bytes are in the file: everything before .data, and .data. */
enum { TEXT_TO_FILE = 0x80, DATA_TO_FILE = 0xb0 };
enum { ADDR_PACKAGES = 0x1b8c04, ADDR_FILES = 0x1c0614, ADDR_PACKAGE_COUNT = 0x1d106c,
       ADDR_FILE_COUNT = 0x1d1070 };

/* A growing array. */
#define VEC(T) struct { T *v; size_t n, cap; }
#define VEC_ADD(a) (vec_grow(c, (void **)&(a).v, (a).n, &(a).cap, sizeof *(a).v), &(a).v[(a).n++])

static void *xalloc(RrConv *c, size_t n)
{
    void *p = calloc(1, n ? n : 1);
    if (!p)
        rrc_fail(c, "out of memory");
    return p;
}

static void vec_grow(RrConv *c, void **v, size_t n, size_t *cap, size_t record)
{
    size_t more = *cap ? *cap * 2 : 64;
    void *p;
    if (n < *cap)
        return;
    p = realloc(*v, more * record);
    if (!p)
        rrc_fail(c, "out of memory");
    *v = p;
    *cap = more;
    memset((char *)*v + n * record, 0, (*cap - n) * record);
}

/* Files by names in UTF-8, on every system. */
#if defined(_WIN32)
static wchar_t *wide(const char *s, wchar_t *w, int n)
{
    return MultiByteToWideChar(CP_UTF8, 0, s, -1, w, n) ? w : NULL;
}

static FILE *open_file(const char *path, const char *mode)
{
    wchar_t w[2048], m[8];
    return wide(path, w, 2048) && wide(mode, m, 8) ? _wfopen(w, m) : NULL;
}

static void remove_file(const char *path)
{
    wchar_t w[2048];
    if (wide(path, w, 2048))
        DeleteFileW(w);
}

static int rename_file(const char *from, const char *to)
{
    wchar_t f[2048], t[2048];
    return wide(from, f, 2048) && wide(to, t, 2048) && MoveFileExW(f, t, MOVEFILE_REPLACE_EXISTING);
}
#else
/* (Android's file browser gives a file that is open, not a path: "fd:12") */
static FILE *open_file(const char *path, const char *mode)
{
    int fd;
    if (strncmp(path, "fd:", 3) != 0)
        return fopen(path, mode);
    fd = dup(atoi(path + 3));
    if (fd < 0)
        return NULL;
    lseek(fd, 0, SEEK_SET);
    return fdopen(fd, mode);
}
static void remove_file(const char *path) { remove(path); }
static int rename_file(const char *from, const char *to) { return rename(from, to) == 0; }
#endif

/* A block of the memory of the file being converted. */
typedef struct Chunk {
    uint8_t *base;              /* aligned to PACK_ALIGN */
    void *memory;
    size_t used, size;
    uint64_t offset;            /* in the body, once the file ends */
} Chunk;

/* An entry of the file table; the disc's files come first, in the program's order. */
typedef struct Entry {
    char package[64], name[64];
    uint32_t kind, disc_size, body;
} Entry;

typedef struct BodyHash {
    uint64_t a, b;
} BodyHash;

/* A package of RRP.DAT, unpacked. */
typedef struct Unpacked {
    int package;
    uint8_t *data;
    size_t size;
} Unpacked;

typedef struct DiscPackage {
    const char *name;
    uint32_t sector, sectors;
    int first, last;
    int packed;
    uint32_t packed_size, size;
} DiscPackage;

typedef struct DiscFile {
    const char *name;
    uint32_t size, offset;
} DiscFile;

/* The files of the disc that the converter reads, one after another in a file: the head, then their contents. Where
   they were on the disc is not in it, so it is the same for every dump of the disc. */
#define KEPT_MAGIC "RRDISC\r\n"
typedef struct DiscKept {
    char path[56];
    uint64_t offset, size;      /* offset 0: the disc has none */
} DiscKept;
static const char *const kept_paths[] = {
    "UMD_DATA.BIN", "PSP_GAME/SYSDIR/BOOT.BIN", "PSP_GAME/USRDIR/Data/RRP.DAT",
    "PSP_GAME/USRDIR/Data/Sound/bgm_nps_pack.bin",
#define MOVIE(name) "PSP_GAME/USRDIR/Data/Movie/" name ".pmf"
    MOVIE("opening"), MOVIE("introduction"), MOVIE("intro_eng"), MOVIE("intro_fre"), MOVIE("intro_spa"),
    MOVIE("intro_ger"), MOVIE("intro_ita"), MOVIE("e3"), MOVIE("rage"), MOVIE("r4"), MOVIE("rave"), MOVIE("ending"),
#undef MOVIE
};
typedef struct KeptHead {
    char magic[8];
    DiscKept file[RR_COUNT(kept_paths)];
} KeptHead;

struct RrConv {
    FILE *iso;
    KeptHead *kept;             /* the head, when that is such a file and no image of a disc */
    uint64_t rrp;               /* where RRP.DAT starts on the disc */
    uint8_t *boot;
    char *out_path, *tmp_path;
    FILE *out;
    Md5 sum;                    /* of what is written after the header */
    int no_media;
    DiscPackage *packages;
    DiscFile *files;
    int package_count, file_count;
    VEC(Unpacked) unpacked;

    /* the output */
    uint64_t at;                /* bytes written to out */
    uint64_t mapped;            /* where the bodies end; 0 while there may be more */
    Entry *entries;             /* file_count of them */
    VEC(Entry) extra;           /* files the converters add */
    VEC(PackBody) bodies;
    VEC(BodyHash) hashes;
    VEC(PackBlob) blobs;
    VEC(uint32_t) relocs;
    VEC(char) strings;

    /* the file being converted */
    Entry *entry;               /* NULL: none */
    char where[160];
    VEC(Chunk) chunks;
    VEC(void *) slots;
    int in_blob;
    int warnings;

    RrcJob *job;
    jmp_buf stop;               /* where rrc_fail goes */
};

/* ---- messages ---- */

static void remove_output(RrConv *c)
{
    if (c->out)
        fclose(c->out);
    c->out = NULL;
    if (c->tmp_path)
        remove_file(c->tmp_path);
}

void rrc_warn(RrConv *c, const char *fmt, ...)
{
    va_list ap;
    fflush(stdout);
    fprintf(stderr, "rrconvert: warning: %s%s", c->where, c->where[0] ? ": " : "");
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    fputc('\n', stderr);
    c->warnings++;
}

void rrc_fail(RrConv *c, const char *fmt, ...)
{
    va_list ap;
    int n = snprintf(c->job->error, sizeof c->job->error, "%s%s", c->where, c->where[0] ? ": " : "");
    va_start(ap, fmt);
    vsnprintf(c->job->error + n, sizeof c->job->error - (size_t)n, fmt, ap);
    va_end(ap);
    longjmp(c->stop, 1);
}

void rrc_progress(RrConv *c, int stage, int i, int n, const char *name)
{
    if (c->job->cancel && *c->job->cancel) {
        c->where[0] = 0;
        rrc_fail(c, "it was stopped");
    }
    if (c->job->progress)
        c->job->progress(c->job->ctx, stage, i, n, name);
}

int rrc_no_media(const RrConv *c)
{
    return c->no_media;
}

/* ---- the disc: ISO 9660 ---- */

size_t rrc_disc_read(RrConv *c, uint64_t offset, void *buf, size_t size)
{
    if (seek64(c->iso, offset) != 0)
        return 0;
    return fread(buf, 1, size, c->iso);
}

/* Whether a directory record's name (maybe with a version, ";1") is the n letters at name. */
static int same_name(const uint8_t *record_name, int len, const char *name, size_t n)
{
    for (int i = 0; i < len; i++)
        if (record_name[i] == ';')
            len = i;
    if (len && record_name[len - 1] == '.')
        len--;
    if ((size_t)len != n)
        return 0;
    for (int i = 0; i < len; i++)
        if (toupper(record_name[i]) != toupper((unsigned char)name[i]))
            return 0;
    return 1;
}

int rrc_disc_find(RrConv *c, const char *path, uint64_t *offset, uint64_t *size)
{
    uint8_t pvd[SECTOR];
    uint64_t dir, dir_size;
    if (c->kept) {
        for (int i = 0; i < RR_COUNT(kept_paths); i++)
            if (strcmp(c->kept->file[i].path, path) == 0) {
                *offset = c->kept->file[i].offset;
                *size = c->kept->file[i].size;
                return *offset != 0;
            }
        return 0;
    }
    if (rrc_disc_read(c, 16 * SECTOR, pvd, SECTOR) != SECTOR || memcmp(pvd, "\1CD001", 6) != 0)
        return 0;
    dir = (uint64_t)rrc_u32(pvd + 156 + 2) * SECTOR;
    dir_size = rrc_u32(pvd + 156 + 10);
    for (;;) {
        const char *slash = strchr(path, '/');
        size_t n = slash ? (size_t)(slash - path) : strlen(path);
        uint8_t *list = xalloc(c, dir_size);
        int found = 0;
        if (rrc_disc_read(c, dir, list, dir_size) != dir_size) {
            free(list);
            return 0;
        }
        for (uint64_t at = 0; at + 33 < dir_size && !found;) {
            const uint8_t *r = list + at;
            if (r[0] == 0) {            /* records do not cross sectors */
                at = (at / SECTOR + 1) * SECTOR;
                continue;
            }
            if (at + r[0] > dir_size)
                break;
            if (33 + r[32] <= r[0] && same_name(r + 33, r[32], path, n)
                && !!(r[25] & 2) == (slash != NULL)) {
                dir = (uint64_t)rrc_u32(r + 2) * SECTOR;
                dir_size = rrc_u32(r + 10);
                found = 1;
            }
            at += r[0];
        }
        free(list);
        if (!found)
            return 0;
        if (!slash) {
            *offset = dir;
            *size = dir_size;
            return 1;
        }
        path = slash + 1;
    }
}

void *rrc_disc_load(RrConv *c, const char *path, size_t *size)
{
    uint64_t offset, n;
    void *p;
    if (!rrc_disc_find(c, path, &offset, &n))
        return NULL;
    p = xalloc(c, (size_t)n);
    if (rrc_disc_read(c, offset, p, (size_t)n) != n)
        rrc_fail(c, "the disc image ends inside %s", path);
    if (size)
        *size = (size_t)n;
    return p;
}

/* ---- the program ---- */

const uint8_t *rrc_boot(RrConv *c, uint32_t address)
{
    if (address >= IMAGE_END)
        rrc_fail(c, "the program has no data at 0x%x", address);
    return c->boot + address + (address >= IMAGE_DATA ? DATA_TO_FILE : TEXT_TO_FILE);
}

static uint64_t hash_bytes(uint64_t h, const void *p, size_t n)
{
    const uint8_t *b = p;
    for (size_t i = 0; i < n; i++)
        h = (h ^ b[i]) * 0x100000001b3ull;
    return h;
}

/* Checks that the disc is the one the port is made for, and reads its tables. */
static void open_disc(RrConv *c, const char *path)
{
    uint64_t size, need = 0;
    size_t n;
    char *id;

    c->iso = open_file(path, "rb");
    if (!c->iso)
        rrc_fail(c, "%s cannot be opened", path);
    c->kept = xalloc(c, sizeof *c->kept);
    if (rrc_disc_read(c, 0, c->kept, sizeof *c->kept) != sizeof *c->kept || memcmp(c->kept->magic, KEPT_MAGIC, 8) != 0) {
        free(c->kept);
        c->kept = NULL;
    }
    id = rrc_disc_load(c, "UMD_DATA.BIN", &n);
    if (!id)
        rrc_fail(c, "%s is not an image of a PSP disc", path);
    if (n < 10 || memcmp(id, "ULUS-10001", 10) != 0)
        rrc_fail(c, "this is the disc %.10s; the port needs Ridge Racer for the USA, ULUS-10001",
                 n >= 10 ? id : "?");
    free(id);
    c->boot = rrc_disc_load(c, "PSP_GAME/SYSDIR/BOOT.BIN", &n);
    if (!c->boot || n != BOOT_SIZE || hash_bytes(0xcbf29ce484222325ull, c->boot, n) != BOOT_HASH)
        rrc_fail(c, "the program on this disc (BOOT.BIN) is not the original one");
    if (!rrc_disc_find(c, "PSP_GAME/USRDIR/Data/RRP.DAT", &c->rrp, &size))
        rrc_fail(c, "the disc has no RRP.DAT");

    c->package_count = rrc_s32(rrc_boot(c, ADDR_PACKAGE_COUNT));
    c->file_count = rrc_s32(rrc_boot(c, ADDR_FILE_COUNT));
    c->packages = xalloc(c, sizeof *c->packages * (size_t)c->package_count);
    c->files = xalloc(c, sizeof *c->files * (size_t)c->file_count);
    for (int i = 0; i < c->package_count; i++) {
        const uint8_t *p = rrc_boot(c, ADDR_PACKAGES + 36u * (uint32_t)i);
        DiscPackage *d = &c->packages[i];
        d->name = (const char *)rrc_boot(c, rrc_u32(p));
        d->sector = rrc_u32(p + 4);
        d->sectors = rrc_u16(p + 8);
        d->first = rrc_s16(p + 10);
        d->last = rrc_s16(p + 12);
        d->packed = rrc_s16(p + 14);
        d->packed_size = rrc_u32(p + 16);
        d->size = rrc_u32(p + 20);
        if ((uint64_t)(d->sector + d->sectors) * SECTOR > need)
            need = (uint64_t)(d->sector + d->sectors) * SECTOR;
    }
    for (int i = 0; i < c->file_count; i++) {
        const uint8_t *p = rrc_boot(c, ADDR_FILES + 24u * (uint32_t)i);
        c->files[i].name = (const char *)rrc_boot(c, rrc_u32(p));
        c->files[i].size = rrc_u32(p + 12);
        c->files[i].offset = rrc_u32(p + 16);
    }
    if (size < need)
        rrc_fail(c, "RRP.DAT is shorter than the program expects");
}

/* ---- the archive ---- */

/* The packed format: a 16-bit code above 0xfeff is a run of 1 to 256 literal bytes, any other
   copies 3 to 34 bytes from 1 to 2048 bytes back. */
static void unpack(RrConv *c, const DiscPackage *p, const uint8_t *src, uint8_t *dst)
{
    const uint8_t *end = src + p->packed_size;
    uint32_t at = 0;
    while (src < end) {
        uint32_t code, n;
        if (end - src < 2)
            goto bad;
        code = rrc_u16(src);
        src += 2;
        if (code > 0xfeff) {
            n = (code & 0xff) + 1;
            if ((size_t)(end - src) < n || p->size - at < n)
                goto bad;
            memcpy(dst + at, src, n);
            src += n;
            at += n;
        } else {
            uint32_t back = (code >> 5) + 1;
            n = (code & 0x1f) + 3;
            if (back > at || p->size - at < n)
                goto bad;
            for (uint32_t i = 0; i < n; i++, at++)
                dst[at] = dst[at - back];
        }
    }
    if (at == p->size)
        return;
bad:
    rrc_fail(c, "package %s does not unpack", p->name);
}

static const Unpacked *load_package(RrConv *c, int package)
{
    const DiscPackage *p = &c->packages[package];
    size_t size = (size_t)p->sectors * SECTOR;
    Unpacked *u;
    uint8_t *raw;

    for (size_t i = 0; i < c->unpacked.n; i++)
        if (c->unpacked.v[i].package == package)
            return &c->unpacked.v[i];
    raw = xalloc(c, size);
    if (rrc_disc_read(c, c->rrp + (uint64_t)p->sector * SECTOR, raw, size) != size)
        rrc_fail(c, "the disc image ends inside package %s", p->name);
    if (p->packed) {
        /* the packed bytes fill the end of the sectors */
        uint8_t *data = xalloc(c, p->size);
        if (p->packed_size > size)
            rrc_fail(c, "package %s has a wrong size", p->name);
        unpack(c, p, raw + size - p->packed_size, data);
        free(raw);
        raw = data;
        size = p->size;
    }
    u = VEC_ADD(c->unpacked);
    u->package = package;
    u->data = raw;
    u->size = size;
    return u;
}

static void free_packages(RrConv *c)
{
    for (size_t i = 0; i < c->unpacked.n; i++)
        free(c->unpacked.v[i].data);
    c->unpacked.n = 0;
}

static uint32_t kind_of(const char *package, const char *name, const uint8_t *data, uint32_t size);

static void archive_file(RrConv *c, int package, int file, RrcFile *out)
{
    const Unpacked *u = load_package(c, package);
    const DiscFile *f = &c->files[file];
    if (f->offset > u->size || f->size > u->size - f->offset)
        rrc_fail(c, "%s/%s lies outside its package", c->packages[package].name, f->name);
    out->package = c->packages[package].name;
    out->name = f->name;
    out->number = file;
    out->data = u->data + f->offset;
    out->size = f->size;
    out->kind = kind_of(out->package, out->name, out->data, out->size);
}

int rrc_archive_file(RrConv *c, const char *package, const char *name, RrcFile *out)
{
    for (int i = 0; i < c->package_count; i++) {
        if (strcmp(c->packages[i].name, package) != 0)
            continue;
        for (int j = c->packages[i].first; j < c->packages[i].last; j++)
            if (strcmp(c->files[j].name, name) == 0) {
                archive_file(c, i, j, out);
                return 1;
            }
    }
    return 0;
}

/* ---- the memory of the file being converted ---- */

void *rrc_alloc(RrConv *c, size_t size, size_t align)
{
    Chunk *k;
    size_t at;
    if (align == 0)
        align = 16;
    if (align > PACK_ALIGN || (align & (align - 1)))
        rrc_fail(c, "bad alignment %u", (unsigned)align);
    if (size == 0)
        size = 1;
    if (c->chunks.n) {
        k = &c->chunks.v[c->chunks.n - 1];
        at = (k->used + align - 1) & ~(align - 1);
        if (at <= k->size && size <= k->size - at) {
            k->used = at + size;
            return k->base + at;
        }
    }
    k = VEC_ADD(c->chunks);
    k->size = size > (1u << 20) ? size : (1u << 20);
    k->memory = xalloc(c, k->size + PACK_ALIGN);
    k->base = (uint8_t *)(((uintptr_t)k->memory + PACK_ALIGN - 1) & ~(uintptr_t)(PACK_ALIGN - 1));
    k->used = size;
    return k->base;
}

void *rrc_memdup(RrConv *c, const void *p, size_t size, size_t align)
{
    void *q = rrc_alloc(c, size, align);
    memcpy(q, p, size);
    return q;
}

char *rrc_strdup(RrConv *c, const char *s)
{
    return rrc_memdup(c, s, strlen(s) + 1, 1);
}

void rrc_ptr(RrConv *c, void *slot, const void *target)
{
    memcpy(slot, &target, sizeof target);
    if (target)
        *VEC_ADD(c->slots) = slot;
}

void rrc_ptr_copy(RrConv *c, void *copy, const void *orig, size_t n)
{
    const uint8_t *from = orig;
    size_t count = c->slots.n;
    for (size_t i = 0; i < count; i++) {
        const uint8_t *s = c->slots.v[i];
        if (s >= from && s < from + n)
            *VEC_ADD(c->slots) = (uint8_t *)copy + (s - from);
    }
}

static void begin(RrConv *c, Entry *e)
{
    if (c->entry)
        rrc_fail(c, "a file was begun inside another");
    if (c->mapped)
        rrc_fail(c, "a file was begun after the music");
    c->entry = e;
    snprintf(c->where, sizeof c->where, "%s/%s", e->package, e->name);
}

void rrc_file_begin(RrConv *c, const char *package, const char *name, uint32_t kind)
{
    Entry *e = VEC_ADD(c->extra);
    snprintf(e->package, sizeof e->package, "%s", package);
    snprintf(e->name, sizeof e->name, "%s", name);
    e->kind = kind;
    e->body = PACK_NO_BODY;
    begin(c, e);
}

static int by_base(const void *a, const void *b)
{
    const uint8_t *x = ((const Chunk *)a)->base, *y = ((const Chunk *)b)->base;
    return x < y ? -1 : x > y;
}

static int by_value(const void *a, const void *b)
{
    uint32_t x = *(const uint32_t *)a, y = *(const uint32_t *)b;
    return x < y ? -1 : x > y;
}

/* The offset in the body of an address in the converter's memory; sorted is the chunks by address. */
static uint64_t offset_of(RrConv *c, const Chunk *sorted, const void *p, const char *what)
{
    const uint8_t *a = p;
    size_t lo = 0, hi = c->chunks.n;
    while (lo < hi) {
        size_t mid = (lo + hi) / 2;
        if (a < sorted[mid].base)
            hi = mid;
        else
            lo = mid + 1;
    }
    if (lo == 0 || a > sorted[lo - 1].base + sorted[lo - 1].used)
        rrc_fail(c, "%s lies outside the file's memory", what);
    return sorted[lo - 1].offset + (uint64_t)(a - sorted[lo - 1].base);
}

static void write_out(RrConv *c, const void *p, size_t n)
{
    if (n && fwrite(p, 1, n, c->out) != n)
        rrc_fail(c, "%s cannot be written: is the disk full?", c->tmp_path);
    md5_add(&c->sum, p, n);
    c->at += n;
}

static void pad_out(RrConv *c, size_t align)
{
    static const uint8_t zero[PACK_ALIGN];
    size_t n = (size_t)(-c->at & (align - 1));
    write_out(c, zero, n);
}

static void body_sum(BodyHash *h, const void *p, size_t n)
{
    const uint8_t *b = p;
    uint64_t v;
    for (; n >= 8; n -= 8, b += 8) {
        memcpy(&v, b, 8);
        h->a = (h->a ^ v) * 0x9e3779b97f4a7c15ull;
        h->a ^= h->a >> 32;
        h->b = (h->b + v) * 0xc2b2ae3d27d4eb4full;
        h->b ^= h->b >> 29;
    }
    if (n) {
        v = 0;
        memcpy(&v, b, n);
        body_sum(h, &v, 8);
    }
}

void rrc_file_end(RrConv *c, const void *root)
{
    size_t reloc_first = c->relocs.n;
    uint64_t size = 0;
    PackBody body = {0};
    BodyHash hash = {1, 2};
    Chunk *sorted;
    uint32_t found = PACK_NO_BODY;

    if (!c->entry)
        rrc_fail(c, "a file was ended that was never begun");
    if (!root) {                /* nothing in it: the game gets NULL */
        if (c->chunks.n)
            rrc_fail(c, "the converter made something and returned nothing");
        c->entry = NULL;
        c->where[0] = 0;
        return;
    }
    for (size_t i = 0; i < c->chunks.n; i++) {
        c->chunks.v[i].offset = size;
        size = (size + c->chunks.v[i].used + PACK_ALIGN - 1) & ~(uint64_t)(PACK_ALIGN - 1);
    }
    sorted = xalloc(c, sizeof *sorted * (c->chunks.n + 1));
    if (c->chunks.n)
        memcpy(sorted, c->chunks.v, sizeof *sorted * c->chunks.n);
    qsort(sorted, c->chunks.n, sizeof *sorted, by_base);
    body.root = offset_of(c, sorted, root, "the root");

    /* the slots, sorted and each once, with the target's offset written in them */
    for (size_t i = 0; i < c->slots.n; i++) {
        uint64_t at = offset_of(c, sorted, c->slots.v[i], "a pointer");
        void *target;
        memcpy(&target, c->slots.v[i], sizeof target);
        if (!target)
            continue;
        if (at > UINT32_MAX - 8)
            rrc_fail(c, "a file with pointers is larger than 4 GB");
        *VEC_ADD(c->relocs) = (uint32_t)at;
    }
    qsort(c->relocs.v + reloc_first, c->relocs.n - reloc_first, 4, by_value);
    if (c->relocs.n > reloc_first) {
        size_t n = reloc_first + 1;
        for (size_t i = n; i < c->relocs.n; i++)
            if (c->relocs.v[i] != c->relocs.v[n - 1])
                c->relocs.v[n++] = c->relocs.v[i];
        c->relocs.n = n;
    }
    {
        size_t k = 0;
        for (size_t i = reloc_first; i < c->relocs.n; i++) {
            uint32_t at = c->relocs.v[i];
            uint8_t *slot;
            void *target;
            uint64_t offset;
            while (at >= c->chunks.v[k].offset + c->chunks.v[k].used)
                k++;
            slot = c->chunks.v[k].base + (at - c->chunks.v[k].offset);
            memcpy(&target, slot, sizeof target);
            offset = offset_of(c, sorted, target, "a pointer's target");
            memcpy(slot, &offset, 8);
        }
    }

    /* the same content as an earlier file: share it */
    for (size_t i = 0; i < c->chunks.n; i++)
        body_sum(&hash, c->chunks.v[i].base, c->chunks.v[i].used);
    body_sum(&hash, c->relocs.v + reloc_first, (c->relocs.n - reloc_first) * 4);
    body_sum(&hash, &body.root, 8);
    body_sum(&hash, &size, 8);
    for (size_t i = 0; i < c->bodies.n && found == PACK_NO_BODY; i++)
        if (c->hashes.v[i].a == hash.a && c->hashes.v[i].b == hash.b && c->bodies.v[i].size == size)
            found = (uint32_t)i;
    if (found != PACK_NO_BODY) {
        c->relocs.n = reloc_first;
    } else {
        pad_out(c, PACK_ALIGN);
        body.offset = c->at;
        body.size = size;
        body.reloc_first = reloc_first;
        body.reloc_count = c->relocs.n - reloc_first;
        for (size_t i = 0; i < c->chunks.n; i++) {
            write_out(c, c->chunks.v[i].base, c->chunks.v[i].used);
            pad_out(c, PACK_ALIGN);
        }
        found = (uint32_t)c->bodies.n;
        *VEC_ADD(c->bodies) = body;
        *VEC_ADD(c->hashes) = hash;
    }
    c->entry->body = found;

    free(sorted);
    for (size_t i = 0; i < c->chunks.n; i++)
        free(c->chunks.v[i].memory);
    c->chunks.n = 0;
    c->slots.n = 0;
    c->entry = NULL;
    c->where[0] = 0;
}

/* ---- blobs ---- */

static uint32_t add_string(RrConv *c, const char *s)
{
    size_t n = strlen(s) + 1, at = 0;
    while (at < c->strings.n) {
        if (strcmp(c->strings.v + at, s) == 0)
            return (uint32_t)at;
        at += strlen(c->strings.v + at) + 1;
    }
    for (size_t i = 0; i < n; i++)
        *VEC_ADD(c->strings) = s[i];
    return (uint32_t)at;
}

/* the bodies end here: what follows is not mapped */
static void end_bodies(RrConv *c)
{
    if (c->mapped)
        return;
    pad_out(c, PACK_ALIGN);
    c->mapped = c->at;
}

void rrc_blob_begin(RrConv *c, const char *name)
{
    PackBlob *b;
    if (c->in_blob || c->entry)
        rrc_fail(c, "a blob was begun inside another");
    end_bodies(c);
    c->in_blob = 1;
    b = VEC_ADD(c->blobs);
    b->name = add_string(c, name);
    b->offset = c->at;
    b->size = 0;
}

void rrc_blob_write(RrConv *c, const void *p, size_t size)
{
    if (!c->in_blob)
        rrc_fail(c, "a blob was written that was never begun");
    write_out(c, p, size);
    c->blobs.v[c->blobs.n - 1].size += size;
}

void rrc_blob_end(RrConv *c)
{
    if (!c->in_blob)
        rrc_fail(c, "a blob was ended that was never begun");
    c->in_blob = 0;
    pad_out(c, PACK_ALIGN);
}

void rrc_blob_from_disc(RrConv *c, const char *name, uint64_t disc_offset, uint64_t size)
{
    size_t part = 1u << 20;
    uint8_t *buf = xalloc(c, part);
    rrc_blob_begin(c, name);
    while (size) {
        size_t n = size < part ? (size_t)size : part;
        if (rrc_disc_read(c, disc_offset, buf, n) != n)
            rrc_fail(c, "the disc image ends inside %s", name);
        rrc_blob_write(c, buf, n);
        disc_offset += n;
        size -= n;
    }
    rrc_blob_end(c);
    free(buf);
}

/* ---- which converter a file goes to ---- */

static int starts(const char *s, const char *with)
{
    return strncmp(s, with, strlen(with)) == 0;
}

static int one_of(const char *s, const char *const *list, int n)
{
    for (int i = 0; i < n; i++)
        if (strcmp(s, list[i]) == 0)
            return 1;
    return 0;
}

static uint32_t kind_of(const char *package, const char *name, const uint8_t *data, uint32_t size)
{
    static const char *const raw[] = {
        "Text",                                 /* message text */
        "EndRoll", "Hardsub",                   /* the credits, the films' subtitles */
        "Icon0", "Icon1", "Pic", "GIcon0", "GIcon1", "RIcon0", "RIcon1",    /* PNG and PSMF */
        "Map1", "Map2", "Map3", "Map4", "Map5", "Map6",                     /* Rally-X mazes */
        "Data",                                 /* demo and idling replays */
        "Dat",                                  /* WallSound: a loudness per road point */
        "ComCarPace",
    };
    if (size >= 4 && (memcmp(data, ".RTS", 4) == 0 || memcmp(data, "PACK", 4) == 0))
        return RR_KIND_TEXTURES;
    if (size >= 4 && memcmp(data, ".RCS", 4) == 0)
        return RR_KIND_PALETTES;
    if (size >= 4 && memcmp(data, ".RCO", 4) == 0)
        return RR_KIND_MODEL;
    if (size >= 4 && memcmp(data, "SWG", 4) == 0)
        return RR_KIND_SWG;
    if (strcmp(package, "DB") == 0)
        return RR_KIND_DATABASE;
    if (strcmp(package, "StreamCommon") == 0 || starts(package, "SoundCommonHD")
        || strcmp(package, "EngineSoundData") == 0 || strcmp(name, "Hd") == 0)
        return RR_KIND_SOUND_HEADER;
    if (starts(package, "MenuDj_"))
        return RR_KIND_SOUND_DATA;              /* TITLE, S_VOICE, S_BGM: sound banks */
    if (starts(package, "SoundCarGet") || strcmp(package, "RallyX_BGM") == 0)
        return RR_KIND_STREAM;
    if (starts(package, "SoundCommonBD") || strcmp(name, "Bd") == 0
        || strcmp(name, "RaceBd") == 0)
        return RR_KIND_SOUND_DATA;
    if (one_of(name, raw, RR_COUNT(raw)))
        return RR_KIND_RAW;
    if (strcmp(name, "TexVram") == 0 || strcmp(name, "TexMem") == 0)
        return RR_KIND_TEXTURES;                /* pack files of textures */
    if (starts(package, "Course"))
        return strcmp(name, "Model") == 0 ? RR_KIND_COURSE_MODEL : RR_KIND_COURSE;
    return RR_KIND_RAW;         /* the cars' Hit and Dyn records: numbers only */
}

static const void *convert(RrConv *c, const RrcFile *f)
{
    switch (f->kind) {
    case RR_KIND_TEXTURES:      return rrc_conv_textures(c, f);
    case RR_KIND_PALETTES:      return rrc_conv_palettes(c, f);
    case RR_KIND_MODEL:         return rrc_conv_model(c, f);
    case RR_KIND_COURSE_MODEL:  return rrc_conv_course_model(c, f);
    case RR_KIND_COURSE:        return rrc_conv_course(c, f);
    case RR_KIND_SWG:           return SwgData_Convert(c, f);
    case RR_KIND_SOUND_HEADER:
    case RR_KIND_SOUND_DATA:    return rrc_conv_sound(c, f);
    case RR_KIND_STREAM:        return rrc_conv_stream(c, f);
    default:                    return rrc_memdup(c, f->data, f->size, 64);
    }
}

static void convert_archive(RrConv *c)
{
    c->entries = xalloc(c, sizeof *c->entries * (size_t)c->file_count);
    for (int i = 0; i < c->package_count; i++) {
        const DiscPackage *p = &c->packages[i];
        rrc_progress(c, RRC_ARCHIVE, i, c->package_count, p->name);
        for (int j = p->first; j < p->last; j++) {
            Entry *e = &c->entries[j];
            RrcFile f;
            archive_file(c, i, j, &f);
            snprintf(e->package, sizeof e->package, "%s", f.package);
            snprintf(e->name, sizeof e->name, "%s", f.name);
            e->kind = f.kind;
            e->disc_size = f.size;
            e->body = PACK_NO_BODY;
            if (f.kind == RR_KIND_STREAM && c->no_media)
                continue;
            begin(c, e);
            rrc_file_end(c, convert(c, &f));
        }
        free_packages(c);
    }
}

/* ---- the output ---- */

static void open_output(RrConv *c, const char *path)
{
    size_t n = strlen(path) + 16;
    PackHeader head = {0};
    c->out_path = xalloc(c, n);
    c->tmp_path = xalloc(c, n);
    snprintf(c->out_path, n, "%s", path);
    snprintf(c->tmp_path, n, "%s.part", path);
    c->out = open_file(c->tmp_path, "wb");
    if (!c->out)
        rrc_fail(c, "%s cannot be written", c->tmp_path);
    write_out(c, &head, sizeof head);
    md5_begin(&c->sum);
}

/* Writes the entries that belong to one package and returns how many there are. */
static int put_entries(RrConv *c, PackEntry *out, const Entry *in, int n, const char *package)
{
    int count = 0;
    for (int i = 0; i < n; i++) {
        if (package && strcmp(in[i].package, package) != 0)
            continue;
        out[count].package = add_string(c, in[i].package);
        out[count].name = add_string(c, in[i].name);
        out[count].kind = in[i].kind;
        out[count].disc_size = in[i].disc_size;
        out[count].body = in[i].body;
        count++;
    }
    return count;
}

static void finish_output(RrConv *c)
{
    PackHeader h;
    int extra = (int)c->extra.n, total = c->file_count + extra;
    PackPackage *packages = xalloc(c, sizeof *packages * (size_t)(c->package_count + extra));
    PackEntry *entries = xalloc(c, sizeof *entries * (size_t)total);
    int npackages = c->package_count, nentries;
    int n;

    rrc_progress(c, RRC_WRITING, 0, 1, NULL);
    end_bodies(c);
    memset(&h, 0, sizeof h);
    memcpy(h.magic, PACK_MAGIC, 8);
    h.version = PACK_VERSION;
    h.layout = PACK_LAYOUT;
    h.mapped = c->mapped;

    for (int i = 0; i < c->package_count; i++) {
        packages[i].name = add_string(c, c->packages[i].name);
        packages[i].first = c->packages[i].first;
        packages[i].last = c->packages[i].last;
    }
    nentries = put_entries(c, entries, c->entries, c->file_count, NULL);
    for (int i = 0; i < extra; i++) {
        const char *name = c->extra.v[i].package;
        int seen = 0;
        for (int j = 0; j < i; j++)
            seen |= strcmp(c->extra.v[j].package, name) == 0;
        if (seen)
            continue;
        packages[npackages].name = add_string(c, name);
        packages[npackages].first = nentries;
        nentries += put_entries(c, entries + nentries, c->extra.v, extra, name);
        packages[npackages].last = nentries;
        npackages++;
    }

    h.packages = (uint32_t)npackages;
    h.files = (uint32_t)total;
    h.bodies = (uint32_t)c->bodies.n;
    h.blobs = (uint32_t)c->blobs.n;
    h.package_table = c->at;
    write_out(c, packages, sizeof *packages * (size_t)npackages);
    pad_out(c, PACK_ALIGN);
    h.file_table = c->at;
    write_out(c, entries, sizeof *entries * (size_t)total);
    pad_out(c, PACK_ALIGN);
    h.body_table = c->at;
    write_out(c, c->bodies.v, sizeof *c->bodies.v * c->bodies.n);
    pad_out(c, PACK_ALIGN);
    h.relocs = c->at;
    h.reloc_count = c->relocs.n;
    write_out(c, c->relocs.v, 4 * c->relocs.n);
    pad_out(c, PACK_ALIGN);
    h.strings = c->at;
    h.strings_size = c->strings.n;
    write_out(c, c->strings.v, c->strings.n);
    pad_out(c, PACK_ALIGN);
    h.blob_table = c->at;
    write_out(c, c->blobs.v, sizeof *c->blobs.v * c->blobs.n);
    pad_out(c, PACK_ALIGN);

    /* the header last, so that a build that stopped half way is never taken for a whole one */
    h.size = c->at;
    h.complete = 1;
    md5_add(&c->sum, &h, sizeof h);
    md5_end(&c->sum, c->job->md5);
    c->job->size = c->at;
    if (seek64(c->out, 0) != 0 || fwrite(&h, sizeof h, 1, c->out) != 1 || fflush(c->out) != 0)
        rrc_fail(c, "%s cannot be written: is the disk full?", c->tmp_path);
    n = fclose(c->out);
    c->out = NULL;
    if (n != 0)
        rrc_fail(c, "%s cannot be written: is the disk full?", c->tmp_path);
    if (!rename_file(c->tmp_path, c->out_path))
        rrc_fail(c, "%s cannot be renamed to %s", c->tmp_path, c->out_path);
    free(packages);
    free(entries);
}

/* ---- the whole ---- */

static void release(RrConv *c)
{
    if (c->iso)
        fclose(c->iso);
    font_forget();
    free_packages(c);
    for (size_t i = 0; i < c->chunks.n; i++)
        free(c->chunks.v[i].memory);
    free(c->kept);
    free(c->boot);
    free(c->out_path);
    free(c->tmp_path);
    free(c->packages);
    free(c->files);
    free(c->unpacked.v);
    free(c->entries);
    free(c->extra.v);
    free(c->bodies.v);
    free(c->hashes.v);
    free(c->blobs.v);
    free(c->relocs.v);
    free(c->strings.v);
    free(c->chunks.v);
    free(c->slots.v);
    free(c);
}

/* What a converter was holding when rrc_fail left it is not given back: it is little, and the next step is the
   end of the program or another try. */
int rrc_convert(RrcJob *job)
{
    RrConv *c = calloc(1, sizeof *c);

    job->error[0] = job->summary[0] = 0;
    if (!c) {
        snprintf(job->error, sizeof job->error, "out of memory");
        return 0;
    }
    c->job = job;
    c->no_media = job->no_media;
    if (setjmp(c->stop)) {
        remove_output(c);
        release(c);
        return 0;
    }
    open_disc(c, job->disc);
    open_output(c, job->out);
    convert_archive(c);
    rrc_conv_tables(c);
    if (!c->no_media) {
        rrc_conv_streams(c);
        rrc_conv_movies(c);
    }
    finish_output(c);
    snprintf(job->summary, sizeof job->summary, "%d files in %d packages, %zu different, %zu blobs, %.1f MB, %d warnings",
             c->file_count, c->package_count, c->bodies.n, c->blobs.n, (double)c->at / 1e6, c->warnings);
    release(c);
    return 1;
}

int rrc_check_disc(const char *disc, char *error, size_t n)
{
    RrcJob job = { 0 };
    RrConv *c = calloc(1, sizeof *c);

    if (!c)
        return 0;
    c->job = &job;
    if (setjmp(c->stop)) {
        snprintf(error, n, "%s", job.error);
        release(c);
        return 0;
    }
    open_disc(c, disc);
    release(c);
    return 1;
}

/* ---- the disc's files, kept ---- */

int rrc_keep_disc(RrcJob *job)
{
    enum { PART = 1 << 20 };
    static const uint8_t zero[PACK_ALIGN];
    RrConv *c = calloc(1, sizeof *c);
    KeptHead h = { KEPT_MAGIC };
    uint64_t from[RR_COUNT(kept_paths)] = { 0 };
    uint8_t *volatile buf = malloc(PART);
    uint64_t at = (sizeof h + PACK_ALIGN - 1) & ~(uint64_t)(PACK_ALIGN - 1);

    job->error[0] = job->summary[0] = 0;
    if (!c || !buf) {
        snprintf(job->error, sizeof job->error, "out of memory");
        free(c);
        free(buf);
        return 0;
    }
    c->job = job;
    if (setjmp(c->stop)) {
        remove_output(c);
        release(c);
        free(buf);
        return 0;
    }
    open_disc(c, job->disc);
    for (int i = 0; i < RR_COUNT(kept_paths); i++) {
        DiscKept *f = &h.file[i];
        snprintf(f->path, sizeof f->path, "%s", kept_paths[i]);
        if (!rrc_disc_find(c, f->path, &from[i], &f->size))
            rrc_fail(c, "the disc has no %s", f->path);
        f->offset = at;
        at += (f->size + PACK_ALIGN - 1) & ~(uint64_t)(PACK_ALIGN - 1);
    }
    job->size = at;
    if (job->out) {
        size_t n = strlen(job->out) + 1;
        c->tmp_path = xalloc(c, n);             /* (its folder has another name until all is there) */
        memcpy(c->tmp_path, job->out, n);
        c->out = open_file(c->tmp_path, "wb");
        if (!c->out)
            rrc_fail(c, "%s cannot be written", c->tmp_path);
    }
    md5_begin(&c->sum);
#define PUT(p, n) (c->out ? write_out(c, (p), (n)) : (md5_add(&c->sum, (p), (n)), (void)(c->at += (n))))
    PUT(&h, sizeof h);
    PUT(zero, (size_t)(-c->at & (PACK_ALIGN - 1)));
    for (int i = 0; i < RR_COUNT(kept_paths); i++) {
        for (uint64_t done = 0; done < h.file[i].size;) {
            size_t n = h.file[i].size - done < PART ? (size_t)(h.file[i].size - done) : PART;
            rrc_progress(c, RRC_KEEPING, (int)(c->at >> 20), (int)(at >> 20) + 1, NULL);
            if (rrc_disc_read(c, from[i] + done, buf, n) != n)
                rrc_fail(c, "the disc image ends inside %s", h.file[i].path);
            PUT(buf, n);
            done += n;
        }
        PUT(zero, (size_t)(-c->at & (PACK_ALIGN - 1)));
    }
#undef PUT
    if (c->out) {
        int bad = fclose(c->out);
        c->out = NULL;
        if (bad)
            rrc_fail(c, "%s cannot be written: is the disk full?", c->tmp_path);
    }
    md5_end(&c->sum, job->md5);
    release(c);
    free(buf);
    return 1;
}

#if !defined(RRC_LIBRARY)

static void show(void *ctx, int stage, int i, int n, const char *name)
{
    static const char *const what[] = { "package", "music", "movie", "writing", "reading" };
    (void)ctx;
    printf("\r%s %4d of %d  %-40s", what[stage], i + 1, n, name ? name : "");
    fflush(stdout);
}

/* identity.c: what the game checks a player's data by. The disc's files as they are kept go to OUT.disc and the data
   to OUT; both are converted and read again as at a player's first launch. */
static int identity(const char *disc, const char *out, const char *source)
{
    char kept[2048], a[33], b[33];
    RrcJob keep = { .disc = disc, .out = kept, .progress = show }, make = { .disc = kept, .out = out, .progress = show };
    FILE *f;

    snprintf(kept, sizeof kept, "%s.disc", out);
    if (!rrc_keep_disc(&keep) || !rrc_convert(&make)) {
        fprintf(stderr, "\nrrconvert: %s%s\n", keep.error, make.error);
        return 1;
    }
    md5_hex(keep.md5, a);
    md5_hex(make.md5, b);
    f = fopen(source, "w");
    if (!f || fprintf(f, "/* made by rrconvert --identity: the sizes and MD5s of a player's data (setup/setup.h) */\n"
                         "#include \"setup.h\"\n"
                         "const uint64_t setup_kept_size = %lluu, setup_pack_size = %lluu;\n"
                         "const char setup_kept_md5[33] = \"%s\", setup_pack_md5[33] = \"%s\";\n",
                      (unsigned long long)keep.size, (unsigned long long)make.size, a, b) < 0 || fclose(f) != 0) {
        fprintf(stderr, "rrconvert: %s cannot be written\n", source);
        return 1;
    }
    printf("\r%70s\r%s: %s, MD5 %s; kept %llu bytes, MD5 %s\n", "", out, make.summary, b, (unsigned long long)keep.size, a);
    return 0;
}

int main(int argc, char **argv)
{
    RrcJob job = { .progress = show };

    if (argc == 5 && strcmp(argv[1], "--identity") == 0)
        return identity(argv[2], argv[3], argv[4]);
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--no-media") == 0)
            job.no_media = 1;
        else if (!job.disc)
            job.disc = argv[i];
        else if (!job.out)
            job.out = argv[i];
        else
            job.disc = job.out = NULL, i = argc;
    }
    if (!job.disc || !job.out) {
        fprintf(stderr, "usage: rrconvert DISC.iso OUT/rrdata.bin [--no-media]\n"
                        "DISC.iso is an image of your own disc of Ridge Racer for the USA (ULUS-10001).\n"
                        "--no-media leaves the music and the movies out.\n");
        return 2;
    }
    if (!rrc_convert(&job)) {
        fprintf(stderr, "\nrrconvert: %s\n", job.error);
        return 1;
    }
    printf("\r%70s\r%s: %s\n", "", job.out, job.summary);
    return 0;
}

#endif
