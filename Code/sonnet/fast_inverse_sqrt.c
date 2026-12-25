/* The fast inverse square root trick made famous by Quake III Arena.
 * Approximates 1/sqrt(x) for positive, normal, finite floats.
 * Zero, negative, subnormal, infinite and NaN inputs give meaningless results.
 * Assumes float is a 32-bit IEEE 754 value with the same byte order as uint32_t.
 *
 * For illustration: on modern hardware, 1.0f / sqrtf(x) or a dedicated
 * reciprocal square root instruction is usually the better choice.
 *
 * Build: cc -std=c11 -O2 -Wall -Wextra rsqrt.c -lm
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

static inline float Q_rsqrt(float number)
{
    const float half = number * 0.5F;
    uint32_t bits;
    float y;

    /* Reinterpret the float's bits without breaking strict aliasing. */
    memcpy(&bits, &number, sizeof bits);

    /* A float's bit pattern is roughly a scaled and offset log2 of its value.
     * Halving and negating that logarithm, with the magic constant correcting
     * the offset, gives a first guess at 1/sqrt(number). */
    bits = UINT32_C(0x5f3759df) - (bits >> 1);
    memcpy(&y, &bits, sizeof y);

    /* One Newton-Raphson step refines the guess. */
    y *= 1.5F - half * y * y;

    return y;
}

/* Error of the approximation relative to a double-precision reference. */
static double relative_error(float x)
{
    const double exact = 1.0 / sqrt((double)x);

    return fabs((double)Q_rsqrt(x) - exact) / exact;
}

int main(void)
{
    static const float inputs[] = {0.01F, 0.25F, 1.0F, 2.0F, 4.0F, 100.0F};

    printf("%8s %12s %12s %10s\n", "x", "approx", "exact", "error");

    for (size_t i = 0; i < sizeof inputs / sizeof inputs[0]; i++) {
        const float x = inputs[i];

        printf("%8g %12.6f %12.6f %9.4f%%\n",
               x, Q_rsqrt(x), 1.0 / sqrt((double)x), 100.0 * relative_error(x));
    }

    /* The relative error repeats each time x is multiplied by 4 (apart from
     * rounding effects at the extremes), so testing every float in [1, 4)
     * measures the worst case. */
    double worst_error = 0.0;
    float worst_x = 1.0F;

    for (float x = 1.0F; x < 4.0F; x = nextafterf(x, 4.0F)) {
        const double error = relative_error(x);

        if (error > worst_error) {
            worst_error = error;
            worst_x = x;
        }
    }

    printf("\nWorst error in [1, 4): %.4f%% at x = %.9g\n",
           100.0 * worst_error, worst_x);

    return 0;
}
