/*
 * Fast inverse square root, popularized by Quake III Arena.
 *
 * Computes 1/sqrt(x) by reinterpreting the bits of a float as an integer to
 * get a rough initial guess, then refining it with one Newton-Raphson step.
 * The worst-case relative error is about 0.175%. main() verifies this by
 * testing every positive normal float (about 2^31 values, so expect a few
 * seconds of runtime).
 *
 * Requires C11 and IEEE 754 binary32 floats (checked at compile time).
 * Link with -lm.
 */
#include <float.h>
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

_Static_assert(sizeof(float) == sizeof(uint32_t), "float must be 32 bits");
_Static_assert(FLT_RADIX == 2 && FLT_MANT_DIG == 24 && FLT_MAX_EXP == 128,
               "float must be IEEE 754 binary32");

#define RSQRT_MAGIC 0x5f3759dfU
#define MAX_REL_ERR 2.0e-3  /* documented bound, with headroom over ~1.75e-3 */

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

    const float half = 0.5F * x;
    uint32_t i = RSQRT_MAGIC - (float_to_bits(x) >> 1);  /* magic initial guess */
    float y = bits_to_float(i);

    return y * (1.5F - half * y * y);                    /* one Newton-Raphson step */
}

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
     * are contiguous from FLT_MIN to FLT_MAX, so iterating over the bits
     * visits each one exactly once. Subnormals, infinity, and NaN are
     * excluded.
     *
     * The loop bound is inclusive, so it must not be a uint32_t that could
     * wrap. FLT_MAX's bit pattern is below 0xFFFFFFFF, so b <= last is safe
     * here, but the loop is kept as-is for clarity.
     */
    const uint32_t first = float_to_bits(FLT_MIN);
    const uint32_t last  = float_to_bits(FLT_MAX);

    double max_rel = 0.0;
    float  worst_x = 0.0F;
    float  worst_approx = 0.0F;

    for (uint32_t b = first; b <= last; b++) {
        const float  x      = bits_to_float(b);
        const float  approx = Q_rsqrt(x);
        const double rel    = fabs(rel_error(x, approx));

        if (rel > max_rel) {
            max_rel    = rel;
            worst_x    = x;
            worst_approx = approx;
        }
    }

    printf("\nmax relative error over all positive normal floats: %.4e (%.4f%%)\n",
           max_rel, max_rel * 100.0);
    printf("worst case: x = %.9g, Q_rsqrt(x) = %.9g, 1/sqrt(x) = %.9g\n",
           (double)worst_x, (double)worst_approx, 1.0 / sqrt((double)worst_x));

    if (max_rel > MAX_REL_ERR) {
        fprintf(stderr, "FAIL: maximum error exceeds bound of %.1e\n", MAX_REL_ERR);
        return EXIT_FAILURE;
    }

    printf("PASS: maximum error is within the bound of %.1e\n", MAX_REL_ERR);
    return EXIT_SUCCESS;
}
