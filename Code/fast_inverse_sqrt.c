/*
 * Fast inverse square root, popularized by Quake III Arena.
 *
 * Computes 1/sqrt(x) by reinterpreting the bits of a float as an integer to
 * get a rough initial guess, then refining it with one Newton-Raphson step.
 * The relative error is about 0.175% at worst. main() checks this exhaustively
 * over every positive normal float.
 *
 * Requires IEEE 754 binary32 floats; this is checked at compile time.
 */
#include <float.h>
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

_Static_assert(sizeof(float) == sizeof(uint32_t), "float must be 32 bits");
_Static_assert(FLT_RADIX == 2 && FLT_MANT_DIG == 24 && FLT_MAX_EXP == 128,
               "float must be IEEE 754 binary32");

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

static float Q_rsqrt(float number)
{
    const float threehalfs = 1.5F;
    uint32_t i;
    float y;

    if (isnan(number) || number < 0.0F)
        return NAN;
    if (number == 0.0F)
        return INFINITY;
    if (isinf(number))
        return 0.0F;

    const float half = number * 0.5F;

    i = float_to_bits(number);
    i = 0x5f3759dfU - (i >> 1);          /* magic initial guess */
    y = bits_to_float(i);

    y = y * (threehalfs - half * y * y); /* one Newton-Raphson step */
    return y;
}

int main(void)
{
    static const float samples[] = { 0.25F, 1.0F, 2.0F, 4.0F, 100.0F };
    const size_t n = sizeof samples / sizeof samples[0];

    printf("%12s %14s %14s %12s\n", "x", "Q_rsqrt(x)", "1/sqrt(x)", "rel. error");
    for (size_t k = 0; k < n; k++) {
        const float  x      = samples[k];
        const double exact  = 1.0 / sqrt((double)x);
        const double approx = (double)Q_rsqrt(x);

        printf("%12.4f %14.8f %14.8f %+11.4e\n",
               (double)x, approx, exact, (approx - exact) / exact);
    }

    /*
     * Exhaustive sweep over all positive normal floats. Their bit patterns
     * are contiguous from FLT_MIN (0x00800000) to FLT_MAX (0x7F7FFFFF), so
     * iterating over the bits visits each one exactly once. Subnormals,
     * infinity, and NaN are excluded.
     */
    const uint32_t first = 0x00800000U;  /* FLT_MIN */
    const uint32_t last  = 0x7F7FFFFFU;  /* FLT_MAX */

    double max_rel = 0.0;
    float  worst_x = 0.0F;

    for (uint32_t b = first; b <= last; b++) {
        const float  x     = bits_to_float(b);
        const double exact = 1.0 / sqrt((double)x);
        const double rel   = fabs(((double)Q_rsqrt(x) - exact) / exact);

        if (rel > max_rel) {
            max_rel = rel;
            worst_x = x;
        }
    }

    printf("\nmax relative error over all positive normal floats: %.4e (%.4f%%) at x = %.9g\n",
           max_rel, max_rel * 100.0, (double)worst_x);

    return 0;
}
