/*
 * Fast inverse square root, popularized by Quake III Arena.
 *
 * Computes 1/sqrt(x) by reinterpreting the bits of a float as an integer to
 * get a rough initial guess, then refining it with one Newton-Raphson step:
 *
 *     i  = MAGIC - (bits(x) >> 1)
 *     y0 = float_from_bits(i)
 *     y1 = y0 * (1.5 - 0.5 * x * y0 * y0)
 *
 * The worst-case relative error over all positive normal floats is about
 * 0.175%. main() checks the special-case behavior, then exhaustively tests
 * every positive normal float (about 2.1 billion values; this takes tens of
 * seconds on a typical machine).
 *
 * Requires C11 and IEEE 754 binary32 floats (checked at compile time).
 *
 * Build:   cc -std=c11 -O2 -Wall -Wextra -Wpedantic -o rsqrt rsqrt.c -lm
 * Compare: cc ... -DRSQRT_MAGIC=0x5f375a86 ...
 */
#include <assert.h>
#include <float.h>
#include <inttypes.h>
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static_assert(sizeof(float) == sizeof(uint32_t), "float must be 32 bits");
static_assert(FLT_RADIX == 2 && FLT_MANT_DIG == 24 && FLT_MAX_EXP == 128,
              "float must be IEEE 754 binary32");

/*
 * Magic constant for the initial guess. Quake used 0x5f3759df. Lomont's
 * refined value, 0x5f375a86, gives a smaller worst-case error after one step.
 */
#ifndef RSQRT_MAGIC
#define RSQRT_MAGIC UINT32_C(0x5f3759df)
#endif

/* Documented bound, with headroom over the measured worst case (~1.75e-3). */
#define MAX_REL_ERR 2.0e-3

/* Positive normal floats occupy bit patterns FIRST_NORMAL_BITS..LAST_NORMAL_BITS. */
#define FIRST_NORMAL_BITS UINT32_C(0x00800000)
#define LAST_NORMAL_BITS  UINT32_C(0x7F7FFFFF)
#define NORMAL_COUNT      (UINT64_C(LAST_NORMAL_BITS) - FIRST_NORMAL_BITS + 1)

/* A progress dot is written to stderr every 2^PROGRESS_SHIFT values. */
#define PROGRESS_SHIFT 24

static uint32_t float_to_bits(float f)
{
    uint32_t u;
    memcpy(&u, &f, sizeof u);
    return u;
}

static float bits_to_float(uint32_t u)
{
    float f;
    memcpy(&f, &u, sizeof f);
    return f;
}

/*
 * Approximates 1/sqrt(x).
 *
 * Special cases:
 *   - NaN and negative inputs return NaN.
 *   - Zero (including -0.0) returns +infinity.
 *   - +infinity returns 0.
 *
 * Subnormal inputs are accepted, but the error bound is only verified for
 * normal floats.
 */
static float Q_rsqrt(float x)
{
    if (isnan(x) || x < 0.0F)
        return NAN;
    if (x == 0.0F)
        return INFINITY;
    if (isinf(x))
        return 0.0F;

    const float    half = 0.5F * x;
    const uint32_t i    = RSQRT_MAGIC - (float_to_bits(x) >> 1);
    const float    y    = bits_to_float(i);

    return y * (1.5F - half * y * y);
}

/* Signed relative error of approx against the exact value, computed in double. */
static double rel_error(float x, float approx)
{
    const double exact = 1.0 / sqrt((double)x);
    return ((double)approx - exact) / exact;
}

/* Returns 1 on success. On failure, prints a message and returns 0. */
#define CHECK(cond, msg)                          \
    do {                                          \
        if (!(cond)) {                            \
            fprintf(stderr, "FAIL: %s\n", (msg)); \
            return 0;                             \
        }                                         \
    } while (0)

/* Verifies the documented special-case behavior of Q_rsqrt. */
static int check_special_cases(void)
{
    CHECK(isnan(Q_rsqrt(NAN)),        "Q_rsqrt(NaN) is not NaN");
    CHECK(isnan(Q_rsqrt(-1.0F)),      "Q_rsqrt(-1) is not NaN");
    CHECK(isnan(Q_rsqrt(-INFINITY)),  "Q_rsqrt(-inf) is not NaN");
    CHECK(Q_rsqrt(0.0F) == INFINITY,  "Q_rsqrt(+0) is not +inf");
    CHECK(Q_rsqrt(-0.0F) == INFINITY, "Q_rsqrt(-0) is not +inf");
    CHECK(Q_rsqrt(INFINITY) == 0.0F,  "Q_rsqrt(+inf) is not 0");
    return 1;
}

/* Prints a few hand-picked values so the approximation can be eyeballed. */
static void print_samples(void)
{
    static const float samples[] = {
        0.01F, 0.25F, 1.0F, 2.0F, 4.0F, 100.0F, 1.0e6F
    };
    const size_t n = sizeof samples / sizeof samples[0];

    printf("%12s %14s %14s %12s\n",
           "x", "Q_rsqrt(x)", "1/sqrt(x)", "rel. error");
    for (size_t k = 0; k < n; k++) {
        const float  x      = samples[k];
        const double exact  = 1.0 / sqrt((double)x);
        const float  approx = Q_rsqrt(x);

        printf("%12.6g %14.8f %14.8f %+12.4e\n",
               (double)x, (double)approx, exact, rel_error(x, approx));
    }
}

/*
 * Exhaustive sweep over all positive normal floats. Their bit patterns are
 * contiguous from FIRST_NORMAL_BITS to LAST_NORMAL_BITS, so the loop visits
 * each one exactly once. The loop variable is tested against the last
 * pattern before incrementing, so it never overflows.
 */
static void sweep(double *max_rel_out, uint32_t *worst_bits_out)
{
    double   max_rel    = 0.0;
    uint32_t worst_bits = FIRST_NORMAL_BITS;

    fprintf(stderr, "sweeping");
    for (uint32_t b = FIRST_NORMAL_BITS; ; b++) {
        const float  x   = bits_to_float(b);
        const double rel = fabs(rel_error(x, Q_rsqrt(x)));

        if (rel > max_rel) {
            max_rel    = rel;
            worst_bits = b;
        }
        if ((b & ((UINT32_C(1) << PROGRESS_SHIFT) - 1)) == 0)
            fputc('.', stderr);
        if (b == LAST_NORMAL_BITS)
            break;
    }
    fputc('\n', stderr);

    *max_rel_out    = max_rel;
    *worst_bits_out = worst_bits;
}

int main(void)
{
    if (!check_special_cases())
        return EXIT_FAILURE;

    /* Confirm the hard-coded bit boundaries match this platform's float format. */
    if (float_to_bits(FLT_MIN) != FIRST_NORMAL_BITS ||
        float_to_bits(FLT_MAX) != LAST_NORMAL_BITS) {
        fprintf(stderr, "internal error: unexpected float encoding\n");
        return EXIT_FAILURE;
    }

    printf("magic: 0x%08" PRIx32 "\n\n", (uint32_t)RSQRT_MAGIC);
    print_samples();

    double   max_rel;
    uint32_t worst_bits;
    sweep(&max_rel, &worst_bits);

    const float worst_x      = bits_to_float(worst_bits);
    const float worst_approx = Q_rsqrt(worst_x);

    printf("\ntested %" PRIu64 " positive normal floats\n",
           (uint64_t)NORMAL_COUNT);
    printf("max relative error: %.4e (%.4f%%)\n", max_rel, max_rel * 100.0);
    printf("worst case: x = %.9g (bits 0x%08" PRIx32 "), "
           "Q_rsqrt(x) = %.9g, 1/sqrt(x) = %.9g\n",
           (double)worst_x, worst_bits,
           (double)worst_approx, 1.0 / sqrt((double)worst_x));

    if (max_rel > MAX_REL_ERR) {
        fprintf(stderr, "FAIL: maximum error exceeds bound of %.1e\n",
                MAX_REL_ERR);
        return EXIT_FAILURE;
    }

    printf("PASS: maximum error is within the bound of %.1e\n", MAX_REL_ERR);
    return EXIT_SUCCESS;
}
