/* The fast inverse square root trick made famous by Quake III Arena.
 * Approximates 1/sqrt(x) for positive, normal, finite floats.
 * Assumes float is a 32-bit IEEE 754 value.
 */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

_Static_assert(sizeof(float) == sizeof(uint32_t), "float must be 32 bits");

static float Q_rsqrt(float number)
{
    const float half = number * 0.5F;
    float y = number;
    uint32_t bits;

    /* Reinterpret the float's bits without breaking strict aliasing. */
    memcpy(&bits, &y, sizeof bits);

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
    printf("%f\n", Q_rsqrt(4.0F));
    return 0;
}
