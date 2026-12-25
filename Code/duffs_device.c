/*
 * Duff's device (Tom Duff, 1983), with an exhaustive test.
 *
 * duff_copy() copies `count` shorts from `from` to `to`, unrolled UNROLL ways.
 * A switch on count % UNROLL jumps into the middle of a do-while loop. The
 * first pass copies the remainder, or a full UNROLL when the remainder is
 * zero. Every later pass copies a full UNROLL. The source and destination
 * ranges must not overlap, as the `restrict` qualifiers promise.
 *
 * The test runs every length in [0, MAX_LEN] from every source offset in
 * [0, UNROLL) to every destination offset in [0, UNROLL): TOTAL_CASES cases.
 *
 *   - The destination lives in a heap buffer surrounded by sentinel shorts,
 *     so stray writes inside the buffer are caught by value checks.
 *   - Source values are all distinct, so a copy from the wrong place fails.
 *   - Each source is a separate heap block of exactly soff + n shorts, so any
 *     overread of a non-empty source is out of bounds. Value checks cannot see
 *     overreads; AddressSanitizer can. An empty source (soff == 0, n == 0) gets
 *     one spare short, because malloc(0) may return NULL. Overreads of an
 *     empty source are therefore not detectable.
 *   - After each copy, the source is checked for modification.
 *   - Before the real run, deliberately broken copies must each be rejected in
 *     exactly the cases where they are wrong, and accepted everywhere else.
 *     This shows that the harness can fail, and that it fails in the right
 *     places. Each mismatch is reported case by case.
 *
 * Build and run:
 *   cc -std=c11 -Wall -Wextra -Werror -g -fsanitize=address,undefined duff_test.c -o duff_test
 *   ./duff_test
 */
#include <assert.h>
#include <limits.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>

enum {
    UNROLL      = 8,
    MAX_LEN     = 40,                          /* largest count tested */
    GUARD       = 8,                           /* sentinel shorts before and after dst, at least */
    MAX_HEAD    = GUARD + UNROLL - 1,          /* largest index of dst[0] within buf */
    BUF_LEN     = MAX_HEAD + MAX_LEN + GUARD,  /* holds the largest head, count, and trailing guard */
    SRC_MAX     = UNROLL - 1 + MAX_LEN,        /* largest soff + n, which is also one past the last source index */
    MAX_REPORTS = 20,                          /* diagnostics printed per category per suite */
    TOTAL_CASES = UNROLL * (MAX_LEN + 1) * UNROLL,

    SRC_STEP    = 3,                           /* source value i is SRC_STEP * i + SRC_OFFSET */
    SRC_OFFSET  = -50,
    SRC_TOP     = SRC_STEP * (SRC_MAX - 1) + SRC_OFFSET,  /* largest source value */
    SENTINEL    = 12345,                       /* marks untouched destination slots */
    CLOBBER     = 0                            /* value written by the broken copies */
};

/* duff_copy()'s case labels are written out for exactly UNROLL == 8. */
static_assert(UNROLL == 8, "duff_copy's case labels are written for UNROLL == 8");

/* Lengths of at least two full passes must be tested, so the loop body runs
 * more than once for some remainders. */
static_assert(MAX_LEN >= 2 * UNROLL, "MAX_LEN must cover several passes");

/* Source values must be distinct, so the step must be positive. */
static_assert(SRC_STEP > 0, "source values must be distinct");

/* Source values must fit in a short. */
static_assert(SRC_OFFSET >= SHRT_MIN && SRC_TOP <= SHRT_MAX,
              "source values must fit in a short");

/* The sentinel must fit in a short and lie above every source value, so it
 * can never be mistaken for copied data. */
static_assert(SENTINEL <= SHRT_MAX && SENTINEL > SRC_TOP,
              "SENTINEL must fit in a short and lie above the source range");

/* CLOBBER must fit in a short, differ from the sentinel, and fall in a residue
 * class modulo SRC_STEP that no source value occupies. Source values are all
 * congruent to SRC_OFFSET modulo SRC_STEP, so a clobber from another class can
 * never be mistaken for copied data. */
static_assert(CLOBBER >= SHRT_MIN && CLOBBER <= SHRT_MAX,
              "CLOBBER must fit in a short");
static_assert(CLOBBER != SENTINEL,
              "CLOBBER must differ from SENTINEL, or a clobber would go unseen");
static_assert((CLOBBER - SRC_OFFSET) % SRC_STEP != 0,
              "CLOBBER must not equal any source value");

#if defined(__has_attribute)
#  if __has_attribute(fallthrough)
#    define FALL_THROUGH __attribute__((fallthrough))
#  endif
#endif
#ifndef FALL_THROUGH
#  define FALL_THROUGH ((void)0)
#endif

#if defined(__GNUC__) || defined(__clang__)
#  define PRINTF_LIKE(f, a) __attribute__((format(printf, f, a)))
#else
#  define PRINTF_LIKE(f, a)
#endif

/* Detects AddressSanitizer, so main() can warn when overreads of the source
 * would go undetected. */
#if defined(__SANITIZE_ADDRESS__)
#  define HAVE_ASAN 1
#elif defined(__has_feature)
#  if __has_feature(address_sanitizer)
#    define HAVE_ASAN 1
#  endif
#endif

#define ARRAY_LEN(a) (sizeof(a) / sizeof((a)[0]))

/* One test case: copy n shorts from source offset soff to destination offset doff. */
typedef struct {
    size_t soff;
    size_t n;
    size_t doff;
} copy_case;

/* A copy routine under test. */
typedef void (*copy_fn)(short *restrict to, const short *restrict from, size_t count);

/* Says whether the harness must reject a case. */
typedef bool (*reject_pred)(const copy_case *c);

/* Controls diagnostic output for one category. Passed explicitly, so there is
 * no global state. */
typedef struct {
    bool enabled;
    size_t left;      /* diagnostics that may still be printed */
    size_t dropped;   /* diagnostics suppressed after the limit */
} diag_state;

/* Outcome of one suite run. */
typedef struct {
    size_t rejected;    /* cases where the harness rejected the copy */
    size_t mismatches;  /* cases where the outcome differed from the prediction */
} suite_result;

/* A broken copy routine, paired with the predicate that says where it is wrong. */
typedef struct {
    const char *name;
    copy_fn copy;
    reject_pred should_reject;
} mutant;

/* Prints a diagnostic for one case to stderr, at most MAX_REPORTS per category.
 * Later diagnostics are counted so the summary can mention them. */
static void PRINTF_LIKE(3, 4) report(diag_state *d, const copy_case *c,
                                     const char *fmt, ...)
{
    if (!d->enabled)
        return;

    if (d->left == 0) {
        d->dropped++;
        return;
    }
    d->left--;

    fprintf(stderr, "src offset %zu, count %zu, dst offset %zu: ",
            c->soff, c->n, c->doff);

    va_list ap;
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
}

/* Prints how many diagnostics were suppressed, if any. */
static void report_dropped(const diag_state *d, const char *what)
{
    if (d->enabled && d->dropped > 0)
        fprintf(stderr, "(%zu further %s not shown)\n", d->dropped, what);
}

/* Value stored at index i of the source. Exits if i is out of range. This is
 * an explicit check rather than assert(), so it holds under NDEBUG too. */
static short source_value(size_t i)
{
    if (i >= SRC_MAX) {
        fprintf(stderr, "internal error: source index %zu out of range\n", i);
        exit(EXIT_FAILURE);
    }
    return (short)(SRC_STEP * (int)i + SRC_OFFSET);
}

/* Copies count shorts from `from` to `to`.
 *
 * The switch jumps to case count % UNROLL, so the first pass copies the
 * remainder. If the remainder is zero, it jumps to case 0, so the first pass
 * copies a full UNROLL. Every later pass copies a full UNROLL.
 *
 * The fall-throughs are intentional. The case labels sit inside the do-while
 * body, which is why they are not indented like ordinary switch cases. */
static void duff_copy(short *restrict to, const short *restrict from, size_t count)
{
    /* Zero is handled first. Otherwise the do-while body would copy a full
     * UNROLL. */
    if (count == 0)
        return;

    const size_t rem = count % UNROLL;

    /* Number of passes through the loop, counting a partial pass as one.
     * Computed this way rather than as (count + UNROLL - 1) / UNROLL, which
     * can overflow. */
    size_t passes = count / UNROLL + (rem != 0);

    switch (rem) {
    case 0:
        do {
            *to++ = *from++; FALL_THROUGH;
    case 7:
            *to++ = *from++; FALL_THROUGH;
    case 6:
            *to++ = *from++; FALL_THROUGH;
    case 5:
            *to++ = *from++; FALL_THROUGH;
    case 4:
            *to++ = *from++; FALL_THROUGH;
    case 3:
            *to++ = *from++; FALL_THROUGH;
    case 2:
            *to++ = *from++; FALL_THROUGH;
    case 1:
            *to++ = *from++;
        } while (--passes > 0);
    }
}

/* Broken copy: drops the last short. Wrong exactly when count >= 1. */
static void drop_last_short(short *restrict to, const short *restrict from, size_t count)
{
    if (count > 0)
        duff_copy(to, from, count - 1);
}

/* Broken copy: mishandles only the zero-remainder path, which enters at case 0.
 * Wrong exactly when count is a nonzero multiple of UNROLL. */
static void zero_remainder_drops_one(short *restrict to, const short *restrict from, size_t count)
{
    if (count > 0 && count % UNROLL == 0)
        duff_copy(to, from, count - 1);
    else
        duff_copy(to, from, count);
}

/* Broken copy: mishandles only counts that need a partial pass after at least
 * one full pass. Wrong exactly when count > UNROLL and count % UNROLL != 0.
 * Single-pass counts are correct, so only the multi-pass tests can catch it. */
static void partial_after_full_drops_one(short *restrict to, const short *restrict from, size_t count)
{
    if (count > UNROLL && count % UNROLL != 0)
        duff_copy(to, from, count - 1);
    else
        duff_copy(to, from, count);
}

/* Broken copy: writes one short just past the end of the destination. Wrong in
 * every case, including count == 0. */
static void write_past_end(short *restrict to, const short *restrict from, size_t count)
{
    duff_copy(to, from, count);
    to[count] = CLOBBER;
}

/* Broken copy: writes one short just before the destination. Wrong in every
 * case. */
static void write_before_dst(short *restrict to, const short *restrict from, size_t count)
{
    duff_copy(to, from, count);
    to[-1] = CLOBBER;
}

/* Predicate: the real copy must never be rejected. */
static bool never_rejected(const copy_case *c)
{
    (void)c;
    return false;
}

/* Predicate: the broken copy must be rejected in every case. */
static bool always_rejected(const copy_case *c)
{
    (void)c;
    return true;
}

/* Predicate: drop_last_short must be rejected exactly when it copies data. */
static bool rejected_when_data_copied(const copy_case *c)
{
    return c->n >= 1;
}

/* Predicate: zero_remainder_drops_one must be rejected exactly when the count
 * is a nonzero multiple of UNROLL. */
static bool rejected_when_full_passes(const copy_case *c)
{
    return c->n > 0 && c->n % UNROLL == 0;
}

/* Predicate: partial_after_full_drops_one must be rejected exactly when the
 * count needs a partial pass after at least one full pass. */
static bool rejected_when_partial_after_full(const copy_case *c)
{
    return c->n > UNROLL && c->n % UNROLL != 0;
}

/* Returns true if src[0..n) still holds its original values. */
static bool source_intact(diag_state *d, const short *src, size_t n, const copy_case *c)
{
    for (size_t i = 0; i < n; i++) {
        const short expected = source_value(i);
        if (src[i] != expected) {
            report(d, c, "source[%zu] was modified: %hd, expected %hd\n",
                   i, src[i], expected);
            return false;
        }
    }
    return true;
}

/* Returns true if buf holds the expected copy of c->n shorts starting at
 * index head, with SENTINEL everywhere else. The expected copy is the source
 * values at indices c->soff .. c->soff + c->n - 1. */
static bool destination_ok(diag_state *d, const short *buf, size_t head, const copy_case *c)
{
    const size_t end = head + c->n;

    for (size_t i = 0; i < BUF_LEN; i++) {
        if (i >= head && i < end) {
            const size_t k = i - head;
            const short expected = source_value(c->soff + k);
            if (buf[i] != expected) {
                report(d, c, "dst[%zu] = %hd, expected %hd\n",
                       k, buf[i], expected);
                return false;
            }
        } else if (buf[i] != SENTINEL) {
            report(d, c, "%s: buf[%zu] = %hd, expected sentinel %d\n",
                   i < head ? "wrote before dst" : "wrote past dst",
                   i, buf[i], SENTINEL);
            return false;
        }
    }
    return true;
}

/* Runs one copy in fresh heap blocks, then checks the destination and the
 * source. Both checks always run, so one case can report a problem in each.
 * Returns true only if both pass.
 *
 * Each case gets fresh blocks on purpose. The source block must be exactly
 * sized for AddressSanitizer to catch an overread. */
static bool run_case(diag_state *d, const copy_case *c, copy_fn copy)
{
    /* Exact extent of the copy's input. */
    const size_t src_len = c->soff + c->n;

    /* malloc(0) may return NULL, which would look like an allocation failure,
     * so an empty source gets one spare short. Its overreads are not
     * detectable. */
    const size_t src_alloc = src_len ? src_len : 1;

    /* Index of dst[0] within buf. */
    const size_t head = GUARD + c->doff;

    short *src_mem = malloc(src_alloc * sizeof *src_mem);
    short *buf = malloc(BUF_LEN * sizeof *buf);

    /* Running out of memory says nothing about the copy, so stop the run
     * rather than count it as a rejection. */
    if (src_mem == NULL || buf == NULL) {
        fprintf(stderr, "out of memory\n");
        free(src_mem);
        free(buf);
        exit(EXIT_FAILURE);
    }

    for (size_t i = 0; i < src_len; i++)
        src_mem[i] = source_value(i);

    for (size_t i = 0; i < BUF_LEN; i++)
        buf[i] = SENTINEL;

    copy(buf + head, src_mem + c->soff, c->n);

    const bool dst_ok = destination_ok(d, buf, head, c);
    const bool src_ok = source_intact(d, src_mem, src_len, c);

    free(src_mem);
    free(buf);
    return dst_ok && src_ok;
}

/* Runs every case through copy. A case counts as a mismatch when its outcome
 * (rejected or accepted) differs from should_reject(case). Rejection reasons
 * go to d, if enabled. Mismatches are always reported, so a failed self-check
 * shows exactly where the harness went wrong. */
static suite_result run_suite(copy_fn copy, reject_pred should_reject, diag_state *d)
{
    suite_result res = { .rejected = 0, .mismatches = 0 };
    diag_state mismatch = { .enabled = true, .left = MAX_REPORTS, .dropped = 0 };
    size_t total = 0;

    d->left = MAX_REPORTS;
    d->dropped = 0;

    /* Every source offset, every length, and every destination offset. The
     * lengths cover every remainder mod UNROLL, and the longer ones cover
     * several passes through the loop. */
    for (size_t soff = 0; soff < UNROLL; soff++) {
        for (size_t n = 0; n <= MAX_LEN; n++) {
            for (size_t doff = 0; doff < UNROLL; doff++) {
                const copy_case c = { .soff = soff, .n = n, .doff = doff };
                const bool passed = run_case(d, &c, copy);
                const bool expect_reject = should_reject(&c);

                total++;
                if (!passed)
                    res.rejected++;

                if (passed == expect_reject) {
                    res.mismatches++;
                    report(&mismatch, &c, "%s, but it must be %s\n",
                           passed ? "accepted" : "rejected",
                           expect_reject ? "rejected" : "accepted");
                }
            }
        }
    }

    /* Catches an edit to the loop bounds that would silently change coverage. */
    if (total != (size_t)TOTAL_CASES) {
        fprintf(stderr, "internal error: ran %zu cases, expected %zu\n",
                total, (size_t)TOTAL_CASES);
        exit(EXIT_FAILURE);
    }

    report_dropped(d, "rejection diagnostics");
    report_dropped(&mismatch, "mismatches");

    return res;
}

int main(void)
{
    static const mutant mutants[] = {
        { "drop_last_short",              drop_last_short,              rejected_when_data_copied },
        { "zero_remainder_drops_one",     zero_remainder_drops_one,     rejected_when_full_passes },
        { "partial_after_full_drops_one", partial_after_full_drops_one, rejected_when_partial_after_full },
        { "write_past_end",               write_past_end,               always_rejected },
        { "write_before_dst",             write_before_dst,             always_rejected },
    };

#ifndef HAVE_ASAN
    fprintf(stderr, "warning: built without AddressSanitizer; "
                    "source overreads will not be detected\n");
#endif

    /* Self-checks: each broken copy must be rejected in exactly the cases where
     * it is wrong, and accepted everywhere else. Rejection reasons stay quiet
     * because rejection is expected. Mismatches are always printed. */
    for (size_t m = 0; m < ARRAY_LEN(mutants); m++) {
        diag_state quiet = { .enabled = false };
        const suite_result check =
            run_suite(mutants[m].copy, mutants[m].should_reject, &quiet);

        if (check.mismatches != 0) {
            fprintf(stderr,
                    "harness self-check failed: %s was accepted or rejected wrongly in %zu cases\n",
                    mutants[m].name, check.mismatches);
            return EXIT_FAILURE;
        }

        printf("harness self-check: %s rejected in exactly the %zu cases where it is wrong\n",
               mutants[m].name, check.rejected);
    }

    diag_state loud = { .enabled = true };
    const suite_result real = run_suite(duff_copy, never_rejected, &loud);

    if (real.mismatches == 0) {
        printf("duff_copy: all %zu cases passed "
               "(source offsets 0..%d, sizes 0..%d, destination offsets 0..%d)\n",
               (size_t)TOTAL_CASES, UNROLL - 1, MAX_LEN, UNROLL - 1);
        return EXIT_SUCCESS;
    }

    fprintf(stderr, "duff_copy: %zu of %zu cases failed\n",
            real.mismatches, (size_t)TOTAL_CASES);
    return EXIT_FAILURE;
}
