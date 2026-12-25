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
 * Build:   cc -std=c11 -O2 -Wall -Wextra -Wpedantic -o rsqrt rsqrt.c -lm
 * Compare: cc ... -DRSQRT_MAGIC=0x5f375a86 ...
 *          Reports the error for the chosen constant and exits with failure
 *          if it exceeds MAX_REL_ERR.
 */

#include <assert.h>   /* static_assert is a macro in C11's <assert.h> */
#include <float.h>
#include <inttypes.h>
#include <math.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(__FAST_MATH__)
#error "Do not compile this program with -ffast-math"
#endif

#if defined(__FINITE_MATH_ONLY__)
#error "Do not compile this program with -ffinite-math-only"
#endif

static_assert(sizeof(float) == sizeof(uint32_t), "float must be 32 bits");
static_assert(FLT_RADIX == 2 && FLT_MANT_DIG == 24 && FLT_MAX_EXP == 128,
              "float must be IEEE 754 binary32");
static_assert(FLT_EVAL_METHOD == 0,
              "float arithmetic must not use extended precision");

/* Magic constant for the initial guess. Override with -DRSQRT_MAGIC=... */
#ifndef RSQRT_MAGIC
#define RSQRT_MAGIC UINT32_C(0x5f3759df)
#endif
static const uint32_t magic = RSQRT_MAGIC;

/* Pass threshold, with headroom over the measured worst case (~1.75e-3). */
#define MAX_REL_ERR 2.0e-3

/* Positive normal floats occupy bit patterns FIRST_NORMAL_BITS..LAST_NORMAL_BITS. */
#define FIRST_NORMAL_BITS UINT32_C(0x00800000)
#define LAST_NORMAL_BITS  UINT32_C(0x7F7FFFFF)
#define NORMAL_COUNT      ((uint64_t)LAST_NORMAL_BITS - FIRST_NORMAL_BITS + 1)
static_assert(NORMAL_COUNT == UINT64_C(2130706432), "unexpected normal count");

/* A progress dot is written to stderr every 2^PROGRESS_SHIFT values. */
#define PROGRESS_SHIFT 24
#define PROGRESS_MASK  ((UINT64_C(1) << PROGRESS_SHIFT) - 1)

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
    if (isnan(x) || x < 0.0F)
        return NAN;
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

/* Exact 1/sqrt(x), computed in double precision. */
static double exact_rsqrt(double x)
{
    return 1.0 / sqrt(x);
}

/* Signed relative error of approx against the exact value of 1/sqrt(x). */
static double rel_error(float x, float approx)
{
    const double exact = exact_rsqrt((double)x);
    return ((double)approx - exact) / exact;
}

/* Prints msg to stderr if ok is false. Returns ok unchanged. */
static bool check(bool ok, const char *msg)
{
    if (!ok)
        fprintf(stderr, "FAIL: %s\n", msg);
    return ok;
}

/*
 * Verifies the documented special-case behavior. Reports every failure:
 * check() runs before the && so it is always evaluated.
 */
static bool check_special_cases(void)
{
    bool ok = true;

    ok = check(isnan(Q_rsqrt(NAN)),        "Q_rsqrt(NaN) is not NaN")       && ok;
    ok = check(isnan(Q_rsqrt(-1.0F)),      "Q_rsqrt(-1) is not NaN")        && ok;
    ok = check(isnan(Q_rsqrt(-INFINITY)),  "Q_rsqrt(-inf) is not NaN")      && ok;
    ok = check(Q_rsqrt(0.0F) == INFINITY,  "Q_rsqrt(+0) is not +inf")       && ok;
    ok = check(Q_rsqrt(-0.0F) == INFINITY, "Q_rsqrt(-0) is not +inf")       && ok;
    ok = check(Q_rsqrt(INFINITY) == 0.0F,  "Q_rsqrt(+inf) is not 0")        && ok;

    return ok;
}

/* Prints a few hand-picked values so the approximation can be eyeballed. */
static void print_samples(void)
{
    static const float samples[] = {
        0.01F, 0.25F, 1.0F, 2.0F, 4.0F, 100.0F, 1.0e6F
    };
    const size_t n = sizeof samples / sizeof samples[0];

    printf("%12s %14s %14s %12s\n",
           "x", "Q_rsqrt(x)", "1/sqrt(x)", "rel. error");
    for (size_t k = 0; k < n; k++) {
        const float  x      = samples[k];
        const float  approx = Q_rsqrt(x);
        const double exact  = exact_rsqrt((double)x);
        const double err    = rel_error(x, approx);

        printf("%12.6g %14.9g %14.9g %+12.4e\n",
               (double)x, (double)approx, exact, err);
    }
}

typedef struct {
    uint32_t worst_bits;   /* bit pattern of the finite input with the largest |error| */
    double   worst_rel;    /* signed relative error at worst_bits                      */
    double   max_abs_rel;  /* |worst_rel|                                              */
    double   max_pos_rel;  /* largest (most positive) signed error seen                */
    double   min_neg_rel;  /* most negative signed error seen                          */
    uint64_t nonfinite;    /* number of inputs whose error was NaN or infinite         */
} SweepResult;

/*
 * Exhaustive sweep over all positive normal floats. Their bit patterns are
 * contiguous from FIRST_NORMAL_BITS to LAST_NORMAL_BITS, so each is visited
 * exactly once.
 */
static SweepResult sweep(void)
{
    SweepResult r = {
        .worst_bits  = FIRST_NORMAL_BITS,
        .worst_rel   = 0.0,
        .max_abs_rel = 0.0,
        .max_pos_rel = 0.0,
        .min_neg_rel = 0.0,
        .nonfinite   = 0,
    };

    fputs("sweeping", stderr);

    for (uint64_t i = 0; i < NORMAL_COUNT; i++) {
        const uint32_t bits = (uint32_t)(FIRST_NORMAL_BITS + i);
        const float    x    = bits_to_float(bits);
        const double   rel  = rel_error(x, Q_rsqrt(x));

        /*
         * A NaN or infinite error compares unpredictably against the extremes,
         * so count those inputs separately rather than letting them skip the
         * comparisons.
         */
        if (!isfinite(rel)) {
            r.nonfinite++;
        } else {
            if (rel > r.max_pos_rel)
                r.max_pos_rel = rel;
            if (rel < r.min_neg_rel)
                r.min_neg_rel = rel;
            if (fabs(rel) > r.max_abs_rel) {
                r.max_abs_rel = fabs(rel);
                r.worst_rel   = rel;
                r.worst_bits  = bits;
            }
        }

        if ((i & PROGRESS_MASK) == 0)
            fputc('.', stderr);
    }

    fputc('\n', stderr);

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
    const float worst_x = bits_to_float(r.worst_bits);

    printf("\ntested %" PRIu64 " positive normal floats\n", NORMAL_COUNT);
    printf("max relative error: %.4e (%.4f%%), signed at worst point: %+.4e\n",
           r.max_abs_rel, r.max_abs_rel * 100.0, r.worst_rel);
    printf("signed error range: [%+.4e, %+.4e]\n",
           r.min_neg_rel, r.max_pos_rel);
    printf("worst case: x = %.9g (bits 0x%08" PRIx32 "), "
           "Q_rsqrt(x) = %.9g, 1/sqrt(x) = %.9g\n",
           (double)worst_x, r.worst_bits,
           (double)Q_rsqrt(worst_x), exact_rsqrt((double)worst_x));

    if (r.nonfinite != 0) {
        fprintf(stderr, "FAIL: %" PRIu64 " inputs produced NaN or infinity\n",
                r.nonfinite);
        return EXIT_FAILURE;
    }

    if (r.max_abs_rel > MAX_REL_ERR) {
        fprintf(stderr, "FAIL: maximum error %.4e exceeds bound of %.1e\n",
                r.max_abs_rel, MAX_REL_ERR);
        return EXIT_FAILURE;
    }

    printf("PASS: maximum error is within the bound of %.1e\n", MAX_REL_ERR);
    return EXIT_SUCCESS;
}
