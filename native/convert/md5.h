/* md5.h: MD5 (RFC 1321): the disc and the data are checked by it, and FLAC has one of its samples. */
#ifndef RR_MD5_H
#define RR_MD5_H
#include <stddef.h>
#include <stdint.h>

typedef struct Md5 { uint32_t h[4]; uint64_t n; uint8_t part[64]; } Md5;
void md5_begin(Md5 *m);
void md5_add(Md5 *m, const void *p, size_t n);
void md5_end(Md5 *m, uint8_t out[16]);
void md5_hex(const uint8_t d[16], char out[33]);
#endif
