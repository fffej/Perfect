/*
 * Fast inverse square root, popularized by Quake III Arena.
 *
 * Computes 1/sqrt(x) by reinterpreting the float's bits to get a rough
 * initial guess, then refining it with one Newton-Raphson iteration.
 * Maximum relative error is about 0.175%.
 */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static float Q_rsqrt(float number)
{
    const float threehalfs = 1.5F;
    float x2, y;
    uint32_t i;

    if (!(number > 0.0F))
        return (number == 0.0F) ? INFINITY : NAN;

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
    size_t n = sizeof samples / sizeof samples[0];

    printf("%12s %14s %14s %12s\n", "x", "Q_rsqrt(x)", "1/sqrt(x)", "rel. error");
    for (size_t k = 0; k < n; k++) {
        float x      = samples[k];
        double exact = 1.0 / sqrt((double)x);
        double approx = (double)Q_rsqrt(x);
        printf("%12.4f %14.8f %14.8f %11.4e\n",
               x, approx, exact, (approx - exact) / exact);
    }

    return 0;
}
