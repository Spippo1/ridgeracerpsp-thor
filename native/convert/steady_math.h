/* steady_math.h: sin, cos, log2, exp2 and pow that give the same bits on every system.
 *
 * Each system's own differ in a last bit here and there, which is enough for a sample of the music, or a FLAC frame, to
 * come out otherwise. The converted data is checked by one MD5 everywhere, so the converter, and FFmpeg's decoder as
 * tools/toolchains/atrac3p.sh compiles it, take these. They use only + - * / and floor, which IEEE 754 fixes to the bit
 * (-ffp-contract=off keeps the compiler from joining two), and are good to about the last place of a double. */
#ifndef RR_STEADY_MATH_H
#define RR_STEADY_MATH_H
#include <math.h>
#include <stdint.h>
#include <string.h>

/* the sine and the cosine of |x| <= pi/4 */
static inline double steady_sin_part(double x)
{
    double q = x * x, s = 0;
    for (int n = 21; n >= 3; n -= 2)
        s = (1 + s) * -q / (n * (n - 1));
    return x + x * s;
}

static inline double steady_cos_part(double x)
{
    double q = x * x, s = 0;
    for (int n = 22; n >= 2; n -= 2)
        s = (1 + s) * -q / (n * (n - 1));
    return 1 + s;
}

/* x less the nearest multiple of pi/2, which is that many times it. The first piece of pi/2 has zeros at its end, so
   the products with it are exact for any x met here */
static inline double steady_turn(double x, int *quarter)
{
    double n = floor(x * 0.63661977236758134308 + 0.5);
    *quarter = (int)((int64_t)n & 3);
    return ((x - n * 1.57079632673412561417e+00) - n * 6.07710050630396597660e-11) - n * 2.02226624879595063154e-21;
}

static inline double steady_sin(double x)
{
    int q;
    double r = steady_turn(x, &q), v = q & 1 ? steady_cos_part(r) : steady_sin_part(r);
    return q & 2 ? -v : v;
}

static inline double steady_cos(double x)
{
    int q;
    double r = steady_turn(x, &q), v = q & 1 ? steady_sin_part(r) : steady_cos_part(r);
    return q == 1 || q == 2 ? -v : v;
}

/* 2 to the x, which lies in a normal double's range */
static inline double steady_exp2(double x)
{
    double n = floor(x + 0.5), f = (x - n) * 0.69314718055994530942, s = 1, p;
    uint64_t bits;
    if (n < -1022)
        return 0;
    if (n > 1023)
        return HUGE_VAL;
    for (int i = 18; i >= 1; i--)
        s = 1 + s * f / i;
    bits = (uint64_t)((int64_t)n + 1023) << 52;
    memcpy(&p, &bits, 8);
    return s * p;
}

/* x > 0 and normal */
static inline double steady_log2(double x)
{
    uint64_t bits;
    int e;
    double t, q, s = 0;
    memcpy(&bits, &x, 8);
    e = (int)(bits >> 52) - 1023;
    bits = (bits & 0xfffffffffffffull) | 1023ull << 52;
    memcpy(&x, &bits, 8);
    if (x > 1.41421356237309504880) {
        x *= 0.5;
        e++;
    }
    t = (x - 1) / (x + 1);
    q = t * t;
    for (int n = 25; n >= 1; n -= 2)
        s = s * q + 1.0 / n;
    return e + s * t * 2.88539008177792681472;
}

static inline double steady_pow(double x, double y) { return y == 0 ? 1 : x == 0 ? 0 : steady_exp2(y * steady_log2(x)); }

#ifdef STEADY_MATH_FOR_ALL              /* (FFmpeg's decoder: what it calls by the usual names) */
#define sin(x)      steady_sin(x)
#define cos(x)      steady_cos(x)
#define sinf(x)     ((float)steady_sin(x))
#define cosf(x)     ((float)steady_cos(x))
#define exp2(x)     steady_exp2(x)
#define exp2f(x)    ((float)steady_exp2(x))
#define log2(x)     steady_log2(x)
#define log2f(x)    ((float)steady_log2(x))
#define pow(x, y)   steady_pow(x, y)
#define powf(x, y)  ((float)steady_pow(x, y))
#endif
#endif
