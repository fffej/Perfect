/*
 * Fast inverse square root, popularized by Quake III Arena.
 *
 * Computes 1/sqrt(x) by reinterpreting the float's bits to get a rough
 * initial guess, then refining it with one Newton-Raphson iteration.
 * The maximum relative error is about 0.175%, which main() verifies
 * with a sweep over a wide range of inputs.
 *
 * Assumes float is a 32-bit IEEE 754 type (checked at compile time).
 */
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

_Static_assert(sizeof(float) == sizeof(uint32_t), "float must be 32 bits");

static float Q_rsqrt(float number)
{
    const float threehalfs = 1.5F;
    float x2, y;
    uint32_t i;

    if (isnan(number) || number < 0.0F)
        return NAN;
    if (number == 0.0F)
        return INFINITY;
    if (isinf(number))
        return 0.0F;

    x2 = number * 0.5F;
    y  = number;

    memcpy(&i, &y, sizeof i);            /* reinterpret float bits without UB */
    i = 0x5f3759dfU - (i >> 1);          /* magic initial guess */
    memcpy(&y, &i, sizeof y);

    y = y * (threehalfs - x2 * y * y);   /* one Newton-Raphson step */
    return y;
}

int main(void)
{
    const float samples[] = { 0.25F, 1.0F, 2.0F, 4.0F, 100.0F };
    const size_t n = sizeof samples / sizeof samples[0];

    printf("%12s %14s %14s %12s\n", "x", "Q_rsqrt(x)", "1/sqrt(x)", "rel. error");
    for (size_t k = 0; k < n; k++) {
        float  x      = samples[k];
        double exact  = 1.0 / sqrt((double)x);
        double approx = (double)Q_rsqrt(x);
        printf("%12.4f %14.8f %14.8f %11.4e\n",
               (double)x, approx, exact, (approx - exact) / exact);
    }

    /* Sweep a wide range to find the worst-case relative error. */
    double max_rel = 0.0;
    float  worst_x = 0.0F;

    for (double x = 1.0e-6; x < 1.0e6; x *= 1.0001) {
        float  xf    = (float)x;
        double exact = 1.0 / sqrt((double)xf);
        double rel   = fabs(((double)Q_rsqrt(xf) - exact) / exact);

        if (rel > max_rel) {
            max_rel = rel;
            worst_x = xf;
        }
    }

    printf("\nmax relative error over [1e-6, 1e6): %.4e (%.3f%%) at x = %g\n",
           max_rel, max_rel * 100.0, (double)worst_x);

    return 0;
}
