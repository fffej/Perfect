/* The fast inverse square root trick made famous by Quake III Arena.
 * Approximates 1/sqrt(x) for positive, normal, finite floats.
 * Zero, negative, subnormal, infinite and NaN inputs give meaningless results.
 * Assumes float is a 32-bit IEEE 754 value with the same byte order as uint32_t.
 *
 * For illustration: on modern hardware, 1.0f / sqrtf(x) or a dedicated
 * reciprocal square root instruction is usually the better choice.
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

    /* Shifting roughly halves the exponent; subtracting from the magic
     * constant negates it, giving a first guess at 1/sqrt(number). */
    bits = UINT32_C(0x5f3759df) - (bits >> 1);
    memcpy(&y, &bits, sizeof y);

    /* One Newton-Raphson step: relative error is then below about 0.18%. */
    y *= 1.5F - half * y * y;

    return y;
}

int main(void)
{
    static const float inputs[] = {0.01F, 0.25F, 1.0F, 2.0F, 4.0F, 100.0F};

    printf("%8s %12s %12s %10s\n", "x", "approx", "exact", "error");

    for (size_t i = 0; i < sizeof inputs / sizeof inputs[0]; i++) {
        const float x = inputs[i];
        const float approx = Q_rsqrt(x);
        const float exact = 1.0F / sqrtf(x);
        const float error = fabsf(approx - exact) / exact;

        printf("%8g %12.6f %12.6f %9.4f%%\n", x, approx, exact, 100.0F * error);
    }

    return 0;
}
