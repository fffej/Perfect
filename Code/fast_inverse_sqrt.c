/*
 * Fast inverse square root, popularized by Quake III Arena.
 *
 * Computes 1/sqrt(x) by reinterpreting the bits of a float as an integer to
 * get a rough initial guess, then refining it with one Newton-Raphson step.
 * The worst-case relative error is about 0.175%. main() checks this by
 * testing every positive normal float (about 2^31 values; expect tens of
 * seconds at -O2).
 *
 * Requires C11 and IEEE 754 binary32 floats (checked at compile time).
 *
 * Build: cc -std=c11 -O2 -Wall -Wextra -Wpedantic -o rsqrt rsqrt.c -lm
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
 * Magic constant for the initial guess. The original Quake value is
 * 0x5f3759df. Lomont's refined value, 0x5f375a86, yields a smaller error
 * after one step. Define RSQRT_MAGIC on the compiler command line to compare.
 */
#ifndef RSQRT_MAGIC
#define RSQRT_MAGIC  UINT32_C(0x5f3759df)
#endif

/* Documented bound, with headroom over the measured worst case of ~1.75e-3. */
#define MAX_REL_ERR  2.0e-3

/* Positive normal floats: bit patterns 0x00800000..0x7F7FFFFF inclusive. */
#define NORMAL_COUNT UINT64_C(0x7F000000)

/* A progress dot is printed to stderr every 2^PROGRESS_SHIFT values. */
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
    const uint32_t i    = RSQRT_MAGIC - (float_to_bits(x) >> 1);  /* magic initial guess */
    const float    y    = bits_to_float(i);

    return y * (1.5F - half * y * y);                             /* one Newton-Raphson step */
}

/* Signed relative error of approx against the exact value, computed in double. */
static double rel_error(float x, float approx)
{
    const double exact = 1.0 / sqrt((double)x);
    return ((double)approx - exact) / exact;
}

int main(void)
{
    static const float samples[] = {
        0.01F, 0.25F, 1.0F, 2.0F, 4.0F, 100.0F, 1.0e6F
    };
    const size_t n = sizeof samples / sizeof samples[0];

    printf("%12s %14s %14s %12s\n", "x", "Q_rsqrt(x)", "1/sqrt(x)", "rel. error");
    for (size_t k = 0; k < n; k++) {
        const float  x      = samples[k];
        const double exact  = 1.0 / sqrt((double)x);
        const float  approx = Q_rsqrt(x);

        printf("%12.6g %14.8f %14.8f %+12.4e\n",
               (double)x, (double)approx, exact, rel_error(x, approx));
    }

    /*
     * Exhaustive sweep over all positive normal floats. Their bit patterns
     * are contiguous from FLT_MIN to FLT_MAX, so stepping through the bits
     * visits each one exactly once. Subnormals, infinity, and NaN are
     * excluded.
     *
     * The loop breaks after testing `last` rather than using `b <= last`,
     * so it cannot wrap even if `last` were ever 0xFFFFFFFF.
     */
    const uint32_t first = float_to_bits(FLT_MIN);
    const uint32_t last  = float_to_bits(FLT_MAX);

    double   max_rel    = 0.0;
    uint32_t worst_bits = first;
    uint64_t tested     = 0;

    fprintf(stderr, "sweeping");
    uint32_t b = first;
    for (;;) {
        const float  x   = bits_to_float(b);
        const double rel = fabs(rel_error(x, Q_rsqrt(x)));

        tested++;
        if (rel > max_rel) {
            max_rel    = rel;
            worst_bits = b;
        }
        if ((tested & ((UINT64_C(1) << PROGRESS_SHIFT) - 1)) == 0)
            fputc('.', stderr);

        if (b == last)
            break;
        b++;
    }
    fputc('\n', stderr);

    if (tested != NORMAL_COUNT) {
        fprintf(stderr, "internal error: tested %" PRIu64 " values, expected %" PRIu64 "\n",
                tested, NORMAL_COUNT);
        return EXIT_FAILURE;
    }

    const float worst_x      = bits_to_float(worst_bits);
    const float worst_approx = Q_rsqrt(worst_x);

    printf("\ntested %" PRIu64 " positive normal floats\n", tested);
    printf("max relative error: %.4e (%.4f%%)\n", max_rel, max_rel * 100.0);
    printf("worst case: x = %.9g (bits 0x%08" PRIx32 "), "
           "Q_rsqrt(x) = %.9g, 1/sqrt(x) = %.9g\n",
           (double)worst_x, worst_bits,
           (double)worst_approx, 1.0 / sqrt((double)worst_x));

    if (max_rel > MAX_REL_ERR) {
        fprintf(stderr, "FAIL: maximum error exceeds bound of %.1e\n", MAX_REL_ERR);
        return EXIT_FAILURE;
    }

    printf("PASS: maximum error is within the bound of %.1e\n", MAX_REL_ERR);
    return EXIT_SUCCESS;
}
