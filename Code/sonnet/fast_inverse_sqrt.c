/* The fast inverse square root trick made famous by Quake III Arena.
 * Approximates 1/sqrt(x) for positive, normal, finite floats.
 * Zero, negative, subnormal, infinite and NaN inputs are not supported by the
 * approximations.
 * Assumes float is an IEEE 754 binary32 value with the same byte order as
 * uint32_t.
 *
 * Two variants of the trick are compared: the classic Quake III constants, and
 * a retuned set (due to Jan Kadlec) with a worst error about 2.7 times smaller
 * for the same number of arithmetic operations. The straightforward
 * 1.0f / sqrtf(x) is included as a baseline for accuracy.
 *
 * Errors are reported with their sign: positive means the result is too large,
 * negative means it is too small.
 *
 * For illustration: on modern hardware, 1.0f / sqrtf(x) or a dedicated
 * reciprocal square root estimate instruction is usually the better choice.
 *
 * Build: cc -std=c11 -O2 -Wall -Wextra rsqrt.c -lm
 */
#include <float.h>
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define ARRAY_LEN(a) (sizeof (a) / sizeof (a)[0])

_Static_assert(sizeof(float) == sizeof(uint32_t), "float must be 32 bits");
_Static_assert(FLT_RADIX == 2 && FLT_MANT_DIG == 24 && FLT_MAX_EXP == 128,
               "float must be IEEE 754 binary32");

/* A positive float's bit pattern is roughly a scaled and offset log2 of its
 * value. Halving and negating that logarithm, with the magic constant
 * correcting the offset, gives a first guess at 1/sqrt(x). */
static inline float initial_guess(float x, uint32_t magic)
{
    uint32_t bits;
    float y;

    /* Reinterpret the float's bits without breaking strict aliasing. */
    memcpy(&bits, &x, sizeof bits);
    bits = magic - (bits >> 1);
    memcpy(&y, &bits, sizeof y);

    return y;
}

/* The original: a first guess followed by one Newton-Raphson step. In exact
 * arithmetic this step never yields more than 1/sqrt(x), whatever positive
 * guess it starts from, so the errors lean to one side. */
static inline float q_rsqrt(float x)
{
    const float y = initial_guess(x, UINT32_C(0x5f3759df));

    return y * (1.5F - 0.5F * x * y * y);
}

/* Same structure, but the magic number and the coefficients of the
 * refinement step are tuned together to reduce the worst-case error. */
static inline float tuned_rsqrt(float x)
{
    const float y = initial_guess(x, UINT32_C(0x5f1ffff9));

    return y * (0.703952253F * (2.38924456F - x * y * y));
}

/* The baseline: a square root and a division in single precision. */
static inline float library_rsqrt(float x)
{
    return 1.0F / sqrtf(x);
}

/* The functions to compare. Both reports below are driven by this table. */
static const struct variant {
    const char *name;
    float (*rsqrt)(float);
} variants[] = {
    {"classic", q_rsqrt},
    {"tuned", tuned_rsqrt},
    {"sqrtf", library_rsqrt},
};

static double reference_rsqrt(float x)
{
    return 1.0 / sqrt((double)x);
}

/* Signed error of an approximation relative to a double-precision reference. */
static double relative_error(float approx, float x)
{
    const double exact = reference_rsqrt(x);

    return ((double)approx - exact) / exact;
}

static void print_samples(void)
{
    static const float inputs[] = {0.01F, 0.25F, 1.0F, 2.0F, 4.0F, 100.0F};

    printf("%8s %12s", "x", "exact");
    for (size_t v = 0; v < ARRAY_LEN(variants); v++) {
        printf(" %8s error", variants[v].name);
    }
    putchar('\n');

    for (size_t i = 0; i < ARRAY_LEN(inputs); i++) {
        const float x = inputs[i];

        printf("%8g %12.6f", x, reference_rsqrt(x));
        for (size_t v = 0; v < ARRAY_LEN(variants); v++) {
            const float approx = variants[v].rsqrt(x);

            /* %g keeps very small errors from being shown as zero. */
            printf(" %+13.4g%%", 100.0 * relative_error(approx, x));
        }
        putchar('\n');
    }
}

/* For the approximations, the relative error repeats each time x is multiplied
 * by 4 (apart from rounding effects at the extremes), so testing every float
 * in [1, 4) covers the whole pattern.
 *
 * "Worst" and "mean" refer to the size of the error, ignoring its sign. The
 * range shows the most negative and most positive errors.
 *
 * The mean gives each float equal weight. Floats are twice as dense in [1, 2)
 * as in [2, 4), so this differs from a mean over evenly spaced values of x. */
static void print_error_summary(const struct variant *variant)
{
    double lowest = INFINITY;
    double highest = -INFINITY;
    double worst = 0.0;
    double total = 0.0;
    float worst_x = 1.0F;
    size_t count = 0;

    for (float x = 1.0F; x < 4.0F; x = nextafterf(x, 4.0F)) {
        const double error = relative_error(variant->rsqrt(x), x);
        const double magnitude = fabs(error);

        total += magnitude;
        count++;

        if (magnitude > worst) {
            worst = magnitude;
            worst_x = x;
        }
        if (error < lowest) {
            lowest = error;
        }
        if (error > highest) {
            highest = error;
        }
    }

    printf("%-8s worst %.4g%% (at x = %.9g), mean %.4g%%, "
           "range %+.4g%% to %+.4g%%\n",
           variant->name, 100.0 * worst, worst_x,
           100.0 * total / (double)count,
           100.0 * lowest, 100.0 * highest);
}

int main(void)
{
    print_samples();

    printf("\nRelative error over every float in [1, 4):\n");
    for (size_t v = 0; v < ARRAY_LEN(variants); v++) {
        print_error_summary(&variants[v]);
    }

    return 0;
}
