/* The fast inverse square root trick made famous by Quake III Arena, which
 * approximates 1/sqrt(x) without a division or a square root. It gets a first
 * guess by doing integer arithmetic on the bits of x, then refines it with
 * Newton-Raphson steps.
 *
 * This program measures the accuracy of the original and a few variants, with
 * 1.0f / sqrtf(x) as a baseline. Worst relative errors are roughly:
 *
 *     guess       first guess only                   3.4%
 *     classic     original (one step)                0.175%
 *     lomont      one step with Lomont's magic       0.175%
 *     tuned       one step with tuned constants      0.065%
 *     classic2    two steps                          0.0005%
 *
 * The approximations support only positive, normal, finite floats. For real
 * work on modern hardware, 1.0f / sqrtf(x) or a dedicated reciprocal square
 * root estimate instruction is usually the better choice.
 *
 * Build:
 *
 *     cc -std=c11 -O2 -ffp-contract=off -Wall -Wextra -Wpedantic \
 *         rsqrt.c -o rsqrt -lm
 *
 * Fused multiply-add or extra intermediate precision would change the last
 * digits of the results. Hence -ffp-contract=off, and on 32-bit x86 also add
 * -msse2 -mfpmath=sse. Do not use -ffast-math or -ffinite-math-only, because
 * input validation and the statistics rely on infinities and NaNs.
 *
 * Usage: ./rsqrt --help
 */
#include <float.h>
#include <inttypes.h>
#include <math.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(__FAST_MATH__) || \
    (defined(__FINITE_MATH_ONLY__) && __FINITE_MATH_ONLY__)
#error "build without -ffast-math or -ffinite-math-only"
#endif

#if FLT_EVAL_METHOD != 0
#error "float arithmetic must use float precision (try -msse2 -mfpmath=sse)"
#endif

/* Clang fuses by default. GCC would warn about this pragma. */
#ifdef __clang__
#pragma STDC FP_CONTRACT OFF
#endif

#define ARRAY_LEN(a) (sizeof (a) / sizeof (a)[0])

/* Exit status for invalid arguments, distinct from EXIT_FAILURE. */
#define EXIT_USAGE 2

/* Large enough for any float written by format_float. */
#define FLOAT_TEXT_SIZE 32

/* Widths of report columns. FLOAT_WIDTH fits the longest text that
 * format_float writes for a supported input, such as 1.17549435e-38. */
#define NAME_WIDTH 8
#define FLOAT_WIDTH 14
#define EXACT_WIDTH 11

/* Measurements over at least PROGRESS_THRESHOLD floats report their progress,
 * dividing the work into PROGRESS_PARTS nearly equal parts. */
#define PROGRESS_THRESHOLD (UINT32_C(1) << 28)
#define PROGRESS_PARTS 10

/* The magic number of the original first guess. */
#define QUAKE_MAGIC UINT32_C(0x5f3759df)

/* The magic number proposed by Chris Lomont as an improvement. */
#define LOMONT_MAGIC UINT32_C(0x5f375a86)

/* Jan Kadlec's magic number and step coefficients. */
#define TUNED_MAGIC UINT32_C(0x5f1ffff9)
#define TUNED_SCALE 0.703952253F
#define TUNED_OFFSET 2.38924456F

_Static_assert(sizeof(float) == sizeof(uint32_t), "float must be 32 bits");
_Static_assert(FLT_RADIX == 2 && FLT_MANT_DIG == 24 &&
               FLT_MIN_EXP == -125 && FLT_MAX_EXP == 128,
               "float must be IEEE 754 binary32");
_Static_assert(DBL_MANT_DIG >= 53,
               "double is too imprecise to serve as the reference");

typedef float (*rsqrt_fn)(float);

/* The name that usage, progress and error messages refer to the program by. */
static const char *program_name = "rsqrt";

/* memcpy reinterprets the bits without breaking strict aliasing. */
static inline uint32_t float_bits(float x)
{
    uint32_t bits;

    memcpy(&bits, &x, sizeof bits);

    return bits;
}

static inline float float_from_bits(uint32_t bits)
{
    float x;

    memcpy(&x, &bits, sizeof x);

    return x;
}

/* Checks what the static assertions cannot: that floats and uint32_t store
 * the sign, exponent and significand in the expected places. */
static bool float_layout_is_supported(void)
{
    return float_bits(1.0F) == UINT32_C(0x3f800000) &&
           float_bits(-2.5F) == UINT32_C(0xc0200000);
}

/* Read as an integer, a positive, normal float x is roughly
 * 2^23 * (log2(x) + 127). Since log2(1/sqrt(x)) = -log2(x) / 2, the bits of
 * the result are roughly 0x5f400000 (1.5 * 127 * 2^23) minus half the bits of
 * x. The magic numbers are somewhat smaller, to make up for approximating the
 * logarithm by a straight line between powers of 2. */
static inline float initial_guess(float x, uint32_t magic)
{
    return float_from_bits(magic - (float_bits(x) >> 1));
}

/* One Newton-Raphson step on f(y) = 1/(y*y) - x. In exact arithmetic the
 * result never exceeds 1/sqrt(x) for a positive y, so errors lean one way.
 *
 * x * y * y is evaluated before halving: it is close to 1 for a good guess,
 * whereas 0.5F * x would be subnormal for the smallest inputs. */
static inline float newton_step(float x, float y)
{
    return y * (1.5F - 0.5F * (x * y * y));
}

static float guess_rsqrt(float x)
{
    return initial_guess(x, QUAKE_MAGIC);
}

static float classic_rsqrt(float x)
{
    return newton_step(x, guess_rsqrt(x));
}

/* Its worst error is only slightly below that of the original, so there is
 * little to gain from the magic number alone. */
static float lomont_rsqrt(float x)
{
    return newton_step(x, initial_guess(x, LOMONT_MAGIC));
}

/* A second step roughly squares the relative error, until float rounding
 * starts to matter. */
static float classic2_rsqrt(float x)
{
    return newton_step(x, classic_rsqrt(x));
}

/* As many arithmetic operations as the original, but tuning the magic number
 * and step coefficients together makes the worst error about 2.7 times
 * smaller. */
static float tuned_rsqrt(float x)
{
    const float y = initial_guess(x, TUNED_MAGIC);

    return y * (TUNED_SCALE * (TUNED_OFFSET - x * y * y));
}

static float library_rsqrt(float x)
{
    return 1.0F / sqrtf(x);
}

/* The name, function and description of every variant, in report order. */
#define VARIANT_LIST(X)                                                      \
    X("guess", guess_rsqrt, "Quake III first guess, unrefined")              \
    X("classic", classic_rsqrt, "Quake III, one Newton-Raphson step")        \
    X("lomont", lomont_rsqrt, "Chris Lomont's magic number, one step")       \
    X("classic2", classic2_rsqrt, "Quake III, two Newton-Raphson steps")     \
    X("tuned", tuned_rsqrt, "Jan Kadlec's constants, one tuned step")        \
    X("sqrtf", library_rsqrt, "1.0f / sqrtf(x), the accuracy baseline")

/* A longer name would push the report columns out of line. */
#define CHECK_NAME(name, function, description)                              \
    _Static_assert(sizeof name - 1 <= NAME_WIDTH,                            \
                   "variant name is too long: " name);
VARIANT_LIST(CHECK_NAME)
#undef CHECK_NAME

/* Drives all reports and the list of variants. */
static const struct variant {
    const char *name;
    rsqrt_fn rsqrt;
    const char *description;
} variants[] = {
#define VARIANT_ENTRY(name, function, description)                           \
    { name, function, description },
    VARIANT_LIST(VARIANT_ENTRY)
#undef VARIANT_ENTRY
};

#define VARIANT_COUNT ARRAY_LEN(variants)

/* The rounding errors of double are negligible at float precision. */
static double reference_rsqrt(float x)
{
    return 1.0 / sqrt((double)x);
}

/* Signed error of an approximation relative to the reference value. */
static double relative_error(float approx, double exact)
{
    return ((double)approx - exact) / exact;
}

static double to_percent(double fraction)
{
    return 100.0 * fraction;
}

/* Writes a float with at least FLT_DIG significant digits, adding more only
 * if needed to tell it apart from its neighbors. Returns text. */
static const char *format_float(float x, char text[FLOAT_TEXT_SIZE])
{
    for (int digits = FLT_DIG; digits <= FLT_DECIMAL_DIG; digits++) {
        snprintf(text, FLOAT_TEXT_SIZE, "%.*g", digits, x);
        if (strtof(text, NULL) == x) {
            break;
        }
    }

    return text;
}

/* Explains the short names used in the report headings and rows, followed by
 * a blank line. */
static void print_variants(void)
{
    puts("Variants compared:");
    for (size_t v = 0; v < VARIANT_COUNT; v++) {
        printf("  %-*s  %s\n", NAME_WIDTH, variants[v].name,
               variants[v].description);
    }
    putchar('\n');
}

static void print_sample_header(void)
{
    puts("Signed relative error in percent at each input, where exact is "
         "1/sqrt(x):");
    printf("%*s %*s", FLOAT_WIDTH, "x", EXACT_WIDTH, "exact");
    for (size_t v = 0; v < VARIANT_COUNT; v++) {
        printf(" %*s", NAME_WIDTH, variants[v].name);
    }
    putchar('\n');
}

static void print_sample(float x)
{
    const double exact = reference_rsqrt(x);
    char text[FLOAT_TEXT_SIZE];

    printf("%*s %*.6g", FLOAT_WIDTH, format_float(x, text),
           EXACT_WIDTH, exact);
    for (size_t v = 0; v < VARIANT_COUNT; v++) {
        const float approx = variants[v].rsqrt(x);

        /* %g keeps very small errors from being shown as zero. Two digits
         * keep the table within 80 columns. */
        printf(" %+*.2g", NAME_WIDTH,
               to_percent(relative_error(approx, exact)));
    }
    putchar('\n');
}

static void print_default_samples(void)
{
    /* Spread over the whole supported range, to show that the errors do not
     * grow with the size of the input. The rows for 1 and 4 show that
     * multiplying x by 4 leaves the relative errors unchanged. */
    static const float inputs[] = {
        FLT_MIN, 1e-20F, 0.01F, 0.5F, 1.0F, 2.0F, 4.0F, 100.0F, 1e20F, FLT_MAX
    };

    print_sample_header();
    for (size_t i = 0; i < ARRAY_LEN(inputs); i++) {
        print_sample(inputs[i]);
    }
}

/* Converts a whole string to a supported input. Returns NULL on success.
 * Otherwise, returns a description of the problem and leaves *x unchanged. */
static const char *parse_input(const char *text, float *x)
{
    char *end;
    const float value = strtof(text, &end);

    /* Tell a mistyped or misplaced option apart from a negative number. */
    if (end == text && text[0] == '-') {
        return "unknown or misused option";
    }
    if (end == text || *end != '\0' || isnan(value)) {
        return "not a number";
    }
    /* The sign bit also catches negative inputs rounded to negative zero. */
    if (signbit(value)) {
        return "negative numbers are not supported";
    }
    /* This includes positive inputs that strtof rounds to zero. */
    if (value < FLT_MIN) {
        return "zero or too small for a normal float";
    }
    if (isinf(value)) {
        return "infinite or too large for a float";
    }
    *x = value;

    return NULL;
}

/* Like parse_input, but also reports the problem on failure. */
static bool read_input(const char *text, float *x)
{
    const char *problem = parse_input(text, x);

    if (problem != NULL) {
        fprintf(stderr, "%s: %s: '%s'\n", program_name, problem, text);
    }

    return problem == NULL;
}

struct error_stats {
    double lowest;        /* minimum signed error */
    double highest;       /* maximum signed error */
    double total;         /* sum of error magnitudes */
    double total_squared; /* sum of squared errors */
    double worst;         /* largest error magnitude */
    float worst_x;        /* first input with the largest magnitude */
};

/* Includes the signed error found at x, which must not be a NaN. */
static inline void add_error(struct error_stats *stats, float x, double error)
{
    const double magnitude = fabs(error);

    stats->total += magnitude;
    stats->total_squared += error * error;
    if (magnitude > stats->worst) {
        stats->worst = magnitude;
        stats->worst_x = x;
    }
    /* Calls to fmin and fmax would add up over billions of inputs. */
    if (error < stats->lowest) {
        stats->lowest = error;
    }
    if (error > stats->highest) {
        stats->highest = error;
    }
}

/* Fills one element of stats per variant with the errors over the count
 * consecutive floats starting at first. The count must not be zero, and all
 * of those floats must be positive, normal and finite, so that their bit
 * patterns are consecutive too. */
static void measure_errors(float first, uint32_t count,
                           struct error_stats *stats)
{
    const uint32_t begin = float_bits(first);
    /* A step of count means that a short measurement never reports. */
    const uint32_t step = count >= PROGRESS_THRESHOLD
                              ? count / PROGRESS_PARTS + 1
                              : count;

    for (size_t v = 0; v < VARIANT_COUNT; v++) {
        stats[v] = (struct error_stats){
            .lowest = INFINITY,
            .highest = -INFINITY,
            .worst_x = first,
        };
    }

    for (uint32_t i = 0; i < count; i++) {
        const float x = float_from_bits(begin + i);
        const double exact = reference_rsqrt(x);

        for (size_t v = 0; v < VARIANT_COUNT; v++) {
            add_error(&stats[v], x,
                      relative_error(variants[v].rsqrt(x), exact));
        }

        if (i > 0 && i % step == 0) {
            /* 64 bits, because 100 * i can overflow 32 bits. */
            fprintf(stderr, "%s: measured %" PRIu64 "%% of the floats\n",
                    program_name, UINT64_C(100) * i / count);
        }
    }
}

static void print_summary_header(void)
{
    printf("%-*s %9s %4s %*s %8s %8s %8s %8s\n",
           NAME_WIDTH, "variant", "worst", "bits", FLOAT_WIDTH, "worst at x",
           "mean", "RMS", "lowest", "highest");
}

/* Prints one row of the summary, for statistics gathered over count inputs. */
static void print_summary_row(const char *name,
                              const struct error_stats *stats, uint32_t count)
{
    char worst_text[FLOAT_TEXT_SIZE];

    /* Two digits in the last four columns keep rows within 80 columns. */
    printf("%-*s %9.4g %4.1f %*s %8.2g %8.2g %+8.2g %+8.2g\n",
           NAME_WIDTH, name, to_percent(stats->worst), -log2(stats->worst),
           FLOAT_WIDTH, format_float(stats->worst_x, worst_text),
           to_percent(stats->total / count),
           to_percent(sqrt(stats->total_squared / count)),
           to_percent(stats->lowest), to_percent(stats->highest));
}

/* Summarizes the errors over every float from first to last, inclusive. Both
 * must be positive, normal and finite, with first <= last.
 *
 * The mean and RMS errors give each float equal weight. Floats are twice as
 * dense in [1, 2) as in [2, 4), for example, so these differ from averages
 * over evenly spaced values of x. */
static void print_error_summaries(float first, float last)
{
    const uint32_t count = float_bits(last) - float_bits(first) + 1;
    struct error_stats stats[VARIANT_COUNT];
    char first_text[FLOAT_TEXT_SIZE];
    char last_text[FLOAT_TEXT_SIZE];

    printf("Relative error in percent over every float from %s to %s\n"
           "(%" PRIu32 " in total):\n",
           format_float(first, first_text), format_float(last, last_text),
           count);
    /* Show the heading before the slow part. If it cannot be written, skip
     * the measurement; finish_output reports the failure. */
    if (fflush(stdout) == EOF) {
        return;
    }
    measure_errors(first, count, stats);

    print_summary_header();
    for (size_t v = 0; v < VARIANT_COUNT; v++) {
        print_summary_row(variants[v].name, &stats[v], count);
    }
}

static void print_usage(void)
{
    char min_text[FLOAT_TEXT_SIZE];
    char max_text[FLOAT_TEXT_SIZE];

    printf("Usage: %s [X...]\n"
           "       %s -r|--range A B\n"
           "       %s -a|--all\n"
           "       %s -h|--help\n",
           program_name, program_name, program_name, program_name);
    puts("Measure the accuracy of the fast inverse square root.\n"
         "\n"
         "  (no arguments)   compare at sample inputs and summarize the "
         "errors\n"
         "                   over every float from 1 up to, but not "
         "including, 4\n"
         "  X...             compare at the given inputs only\n"
         "  -r, --range A B  summarize the errors over every float from "
         "A to B\n"
         "  -a, --all        summarize the errors over all 2.1 billion "
         "inputs (slow)\n"
         "  -h, --help       show this usage, ignoring other arguments\n");
    printf("Each X, A and B must be a positive, normal, finite float\n"
           "(%s to %s), written in decimal or hexadecimal,\n"
           "and A must not exceed B.\n",
           format_float(FLT_MIN, min_text), format_float(FLT_MAX, max_text));
    printf("\nExamples:\n"
           "  %s 2 10 0x1p-4\n"
           "  %s --range 1 2\n"
           "  %s --all\n\n",
           program_name, program_name, program_name);
    print_variants();
    puts("Errors are relative to 1/sqrt(x) computed in double precision, and "
         "shown in\n"
         "percent. A positive signed error means the result is too large.\n"
         "\n"
         "Summary columns:\n"
         "  worst       largest error magnitude\n"
         "  bits        -log2 of the worst error as a fraction (inf if no "
         "error)\n"
         "  worst at x  first input with the worst error\n"
         "  mean        average error magnitude\n"
         "  RMS         root mean square error\n"
         "  lowest      minimum signed error\n"
         "  highest     maximum signed error\n"
         "\n"
         "Long measurements report their progress on standard error.\n");
    printf("Exit status: %d on success, %d if the output could not be written "
           "or the\n"
           "float format is unsupported, %d for invalid arguments.\n",
           EXIT_SUCCESS, EXIT_FAILURE, EXIT_USAGE);
}

static bool is_option(const char *arg, const char *short_name,
                      const char *long_name)
{
    return strcmp(arg, short_name) == 0 || strcmp(arg, long_name) == 0;
}

/* Whether any argument is a request for help. */
static bool wants_help(int argc, char *const *argv)
{
    for (int i = 1; i < argc; i++) {
        if (is_option(argv[i], "-h", "--help")) {
            return true;
        }
    }

    return false;
}

/* Compares the variants at the inputs given as text. Every input is checked
 * first, to report all the bad ones and avoid a partial report. Returns false
 * if any of them is unsupported. */
static bool print_given_samples(int count, char *const *texts)
{
    bool all_valid = true;

    for (int i = 0; i < count; i++) {
        float unused;

        /* Read first, so that an earlier failure does not skip the check. */
        all_valid = read_input(texts[i], &unused) && all_valid;
    }
    if (!all_valid) {
        return false;
    }

    print_variants();
    print_sample_header();
    /* Stop early if the output fails; finish_output reports it. */
    for (int i = 0; i < count && !ferror(stdout); i++) {
        float x = 0.0F;

        /* This cannot fail, because every input was checked above. */
        (void)parse_input(texts[i], &x);
        print_sample(x);
    }

    return true;
}

/* Summarizes the errors between two bounds given as text. Returns false, after
 * describing the problem, if the bounds do not form a supported range. */
static bool print_given_range(const char *first_text, const char *last_text)
{
    float first = 0.0F;
    float last = 0.0F;
    /* Read both before returning, so that every bad bound is reported. */
    const bool first_valid = read_input(first_text, &first);
    const bool last_valid = read_input(last_text, &last);

    if (!first_valid || !last_valid) {
        return false;
    }
    if (first > last) {
        fprintf(stderr, "%s: empty range: '%s' exceeds '%s'\n",
                program_name, first_text, last_text);
        return false;
    }

    print_variants();
    print_error_summaries(first, last);

    return true;
}

static void print_default_report(void)
{
    print_variants();
    print_default_samples();
    putchar('\n');
    /* The approximations' relative errors repeat each time x is multiplied by
     * 4 (apart from rounding effects at the extremes), so [1, 4) covers the
     * whole pattern. */
    print_error_summaries(1.0F, nextafterf(4.0F, 0.0F));
}

/* Carries out the request made by the arguments. Returns false, after
 * describing the problem, if they are invalid. */
static bool run(int argc, char *const *argv)
{
    if (argc <= 1) {
        print_default_report();
        return true;
    }

    /* Help takes priority, so it can be added to a partly typed command. */
    if (wants_help(argc, argv)) {
        print_usage();
        return true;
    }

    const bool all = is_option(argv[1], "-a", "--all");
    const bool range = is_option(argv[1], "-r", "--range");

    if (!all && !range) {
        return print_given_samples(argc - 1, argv + 1);
    }

    /* The number of arguments that must follow the option. */
    const int expected = range ? 2 : 0;
    const int given = argc - 2;

    if (given != expected) {
        fprintf(stderr, "%s: wrong number of arguments for '%s': "
                "expected %d, got %d\n",
                program_name, argv[1], expected, given);
        return false;
    }

    if (range) {
        return print_given_range(argv[2], argv[3]);
    }
    print_variants();
    print_error_summaries(FLT_MIN, FLT_MAX);

    return true;
}

/* Closes standard output, so that even a write failure reported only at close
 * reaches the caller. Nothing may be written to it afterwards. */
static int finish_output(void)
{
    const bool write_failed = ferror(stdout) != 0;
    const bool close_failed = fclose(stdout) == EOF;

    if (write_failed || close_failed) {
        /* An earlier write may have failed, so errno cannot be trusted. */
        fprintf(stderr, "%s: error writing to standard output\n",
                program_name);
        return EXIT_FAILURE;
    }

    return EXIT_SUCCESS;
}

int main(int argc, char **argv)
{
    if (argc > 0 && argv[0][0] != '\0') {
        program_name = argv[0];
    }

    if (!float_layout_is_supported()) {
        fprintf(stderr, "%s: unsupported float representation\n",
                program_name);
        return EXIT_FAILURE;
    }

    if (!run(argc, argv)) {
        /* A short hint keeps the error messages from scrolling away. */
        fprintf(stderr, "Try '%s --help' for more information.\n",
                program_name);
        return EXIT_USAGE;
    }

    return finish_output();
}
