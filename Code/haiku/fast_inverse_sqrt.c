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
 * With the original constant 0x5f3759df, the worst-case relative error over
 * all positive normal floats is about 0.175%. This program checks special
 * cases, prints sample values, then exhaustively tests every positive normal
 * float (2,130,706,432 values; typically tens of seconds).
 *
 * Requirements:
 *   - C11 with IEEE 754 binary32 floats and FLT_EVAL_METHOD == 0.
 *   - Do not build with -ffast-math or -ffinite-math-only. Both assume no
 *     NaNs or infinities, which would break the special-case checks.
 *
 * Build:
 *   cc -std=c11 -O2 -Wall -Wextra -Wpedantic -o rsqrt rsqrt.c -lm
 *
 * Testing another magic constant:
 *   cc ... -DRSQRT_MAGIC=0x5f375a86 ...
 *   The program reports the maximum error for that constant and exits with
 *   failure if it exceeds MAX_REL_ERR.
 */

#include <assert.h>
#include <float.h>
#include <inttypes.h>
#include <math.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#if defined(__FAST_MATH__)
#  error "Do not compile this program with -ffast-math"
#endif

#if defined(__FINITE_MATH_ONLY__)
#  error "Do not compile this program with -ffinite-math-only"
#endif

static_assert(sizeof(float) == sizeof(uint32_t), "float must be 32 bits");
static_assert(FLT_RADIX == 2 && FLT_MANT_DIG == 24 && FLT_MAX_EXP == 128,
              "float must be IEEE 754 binary32");
static_assert(FLT_EVAL_METHOD == 0,
              "float arithmetic must not use extended precision");

#define ARRAY_SIZE(a) (sizeof(a) / sizeof((a)[0]))

/* Magic constant for the initial guess. Override with -DRSQRT_MAGIC=... */
#ifndef RSQRT_MAGIC
#  define RSQRT_MAGIC 0x5f3759dfU
#endif
static const uint32_t magic = (uint32_t)RSQRT_MAGIC;

/* Pass threshold, with headroom over the measured worst case (~1.75e-3). */
#define MAX_REL_ERR 2.0e-3

/* Positive normal floats occupy bit patterns FIRST_NORMAL_BITS..LAST_NORMAL_BITS. */
#define FIRST_NORMAL_BITS UINT32_C(0x00800000)
#define LAST_NORMAL_BITS  UINT32_C(0x7F7FFFFF)
#define NORMAL_COUNT      ((uint64_t)LAST_NORMAL_BITS - FIRST_NORMAL_BITS + 1)
static_assert(NORMAL_COUNT == UINT64_C(2130706432), "unexpected normal count");

/* A progress dot is written to stderr every 2^PROGRESS_SHIFT values. */
#define PROGRESS_SHIFT 24
#define PROGRESS_MASK  ((UINT32_C(1) << PROGRESS_SHIFT) - 1)

static inline uint32_t float_to_bits(float f)
{
    uint32_t u;
    memcpy(&u, &f, sizeof u);
    return u;
}

static inline float bits_to_float(uint32_t u)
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
 * Subnormal inputs are accepted, but the error bound is verified only for
 * normal floats.
 */
static float Q_rsqrt(float x)
{
    /* Written as !(x >= 0) so that NaN is rejected along with negatives. */
    if (!(x >= 0.0F))
        return NAN;

    /* The bit trick does not map 0 or +inf to the right answer. */
    if (x == 0.0F)
        return INFINITY;
    if (isinf(x))
        return 0.0F;

    const float    half = 0.5F * x;
    const uint32_t i    = magic - (float_to_bits(x) >> 1);
    const float    y    = bits_to_float(i);

    /* One Newton-Raphson step. */
    return y * (1.5F - half * y * y);
}

/* Reference 1/sqrt(x), computed in double precision. */
static double exact_rsqrt(double x)
{
    return 1.0 / sqrt(x);
}

/* Signed relative error of an approximation against the exact value. */
static double rel_error(double approx, double exact)
{
    return (approx - exact) / exact;
}

/*
 * Prints msg to stderr if cond is false. Returns cond unchanged.
 * Callers combine results with &=, so every check runs even after a failure.
 */
static bool check(bool cond, const char *msg)
{
    if (!cond)
        fprintf(stderr, "FAIL: %s\n", msg);
    return cond;
}

/* Verifies the documented special-case behavior and subnormal sanity. */
static bool check_special_cases(void)
{
    bool ok = true;

    ok &= check(isnan(Q_rsqrt(NAN)),        "Q_rsqrt(NaN) is not NaN");
    ok &= check(isnan(Q_rsqrt(-1.0F)),      "Q_rsqrt(-1) is not NaN");
    ok &= check(isnan(Q_rsqrt(-INFINITY)),  "Q_rsqrt(-inf) is not NaN");
    ok &= check(Q_rsqrt(0.0F) == INFINITY,  "Q_rsqrt(+0) is not +inf");
    ok &= check(Q_rsqrt(-0.0F) == INFINITY, "Q_rsqrt(-0) is not +inf");
    ok &= check(Q_rsqrt(INFINITY) == 0.0F,  "Q_rsqrt(+inf) is not 0");

    /* Subnormals are outside the verified range but should not blow up. */
    const float sub = Q_rsqrt(FLT_TRUE_MIN);
    ok &= check(isfinite(sub) && sub > 0.0F,
                "Q_rsqrt(smallest subnormal) is not a positive finite value");

    return ok;
}

/* Prints a few hand-picked values so the approximation can be eyeballed. */
static void print_samples(void)
{
    static const float samples[] = {
        0.01F, 0.25F, 1.0F, 2.0F, 4.0F, 100.0F, 1.0e6F, FLT_MIN, FLT_MAX
    };

    printf("%12s %14s %14s %12s\n",
           "x", "Q_rsqrt(x)", "1/sqrt(x)", "rel. error");

    for (size_t k = 0; k < ARRAY_SIZE(samples); k++) {
        const float  x      = samples[k];
        const double approx = (double)Q_rsqrt(x);
        const double exact  = exact_rsqrt((double)x);

        printf("%12.6g %14.9g %14.9g %+12.4e\n",
               (double)x, approx, exact, rel_error(approx, exact));
    }
}

typedef struct {
    uint64_t count;        /* inputs visited                                  */
    uint64_t nonfinite;    /* inputs whose error was NaN or infinite          */
    uint64_t finite;       /* inputs whose error was finite                   */
    float    worst_x;      /* finite input with the largest |relative error|  */
    float    worst_approx; /* Q_rsqrt(worst_x)                                */
    double   worst_rel;    /* signed relative error at worst_x                */
    double   max_abs_rel;  /* |worst_rel|                                     */
    double   min_rel;      /* most negative signed error seen                 */
    double   max_rel;      /* most positive signed error seen                 */
    double   seconds;      /* CPU time spent in the sweep                     */
} SweepResult;

/*
 * Exhaustive sweep over all positive normal floats. Their bit patterns are
 * contiguous, so iterating over the integer range visits each exactly once.
 * The loop bound is LAST_NORMAL_BITS rather than UINT32_MAX, so bits++ never
 * wraps.
 */
static SweepResult sweep(void)
{
    SweepResult r = {
        .worst_x      = NAN,
        .worst_approx = NAN,
        .worst_rel    = NAN,
        .min_rel      = INFINITY,
        .max_rel      = -INFINITY,
    };

    const clock_t start = clock();

    fputs("sweeping", stderr);

    for (uint32_t bits = FIRST_NORMAL_BITS; bits <= LAST_NORMAL_BITS; bits++) {
        const float  x      = bits_to_float(bits);
        const float  approx = Q_rsqrt(x);
        const double rel    = rel_error((double)approx, exact_rsqrt((double)x));

        r.count++;

        /*
         * NaN or infinite errors would compare unpredictably against the
         * extremes, so they are counted separately and excluded from the
         * statistics.
         */
        if (isfinite(rel)) {
            r.finite++;

            if (rel < r.min_rel)
                r.min_rel = rel;
            if (rel > r.max_rel)
                r.max_rel = rel;
            if (fabs(rel) > r.max_abs_rel) {
                r.max_abs_rel  = fabs(rel);
                r.worst_rel    = rel;
                r.worst_x      = x;
                r.worst_approx = approx;
            }
        } else {
            r.nonfinite++;
        }

        if (((bits - FIRST_NORMAL_BITS) & PROGRESS_MASK) == 0)
            fputc('.', stderr);
    }

    fputc('\n', stderr);
    r.seconds = (double)(clock() - start) / CLOCKS_PER_SEC;
    return r;
}

int main(void)
{
    /* Confirm the hard-coded bit layout matches this platform's float format. */
    if (float_to_bits(FLT_MIN) != FIRST_NORMAL_BITS ||
        float_to_bits(FLT_MAX) != LAST_NORMAL_BITS ||
        float_to_bits(1.0F)    != UINT32_C(0x3F800000)) {
        fprintf(stderr, "internal error: unexpected float encoding\n");
        return EXIT_FAILURE;
    }

    if (!check_special_cases())
        return EXIT_FAILURE;

    printf("magic: 0x%08" PRIx32 "\n\n", magic);
    print_samples();

    const SweepResult r = sweep();

    printf("\ntested %" PRIu64 " positive normal floats in %.1f s\n",
           r.count, r.seconds);
    printf("max relative error: %.4e (%.4f%%), signed at worst point: %+.4e\n",
           r.max_abs_rel, r.max_abs_rel * 100.0, r.worst_rel);
    printf("signed error range: [%+.4e, %+.4e]\n", r.min_rel, r.max_rel);
    printf("worst case: x = %.9g (bits 0x%08" PRIx32 "), "
           "Q_rsqrt(x) = %.9g, 1/sqrt(x) = %.9g\n",
           (double)r.worst_x, float_to_bits(r.worst_x),
           (double)r.worst_approx, exact_rsqrt((double)r.worst_x));

    bool ok = true;

    ok &= check(r.count == NORMAL_COUNT, "did not visit every normal float");

    ok &= check(r.nonfinite == 0, "some inputs produced NaN or infinity");
    if (r.nonfinite != 0)
        fprintf(stderr, "      %" PRIu64 " inputs affected\n", r.nonfinite);

    ok &= check(r.finite > 0, "no finite errors were measured");

    ok &= check(r.max_abs_rel <= MAX_REL_ERR, "maximum error exceeds bound");
    if (r.max_abs_rel > MAX_REL_ERR)
        fprintf(stderr, "      error %.4e exceeds bound of %.1e\n",
                r.max_abs_rel, MAX_REL_ERR);

    if (!ok)
        return EXIT_FAILURE;

    printf("PASS: maximum error is within the bound of %.1e\n", MAX_REL_ERR);
    return EXIT_SUCCESS;
}
