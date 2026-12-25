/*
 * Duff's device (Tom Duff, 1983), with an exhaustive test.
 *
 * duff_copy() copies `count` shorts from `from` to `to`, unrolled UNROLL ways.
 * A switch on count % UNROLL jumps into the middle of a do-while loop. The
 * first pass copies the remainder, or a full UNROLL when the remainder is
 * zero. Every later pass copies a full UNROLL. The source and destination
 * ranges must not overlap, which the `restrict` qualifiers promise.
 *
 * The test runs every length in [0, MAX_LEN] from every source offset in
 * [0, UNROLL) to every destination offset in [0, UNROLL), for a total of
 * UNROLL * (MAX_LEN + 1) * UNROLL cases.
 *
 *   - The destination lives in a heap buffer with sentinel shorts around it.
 *     Stray writes inside the buffer are caught by value checks. Writes outside
 *     the buffer are caught by AddressSanitizer.
 *   - Source values are all distinct, so a copy from the wrong place fails.
 *   - Each source is its own heap block of exactly soff + n shorts, so any
 *     overread is out of bounds. Value checks cannot see overreads, but
 *     AddressSanitizer can.
 *   - After each copy, the whole source block is checked for modification.
 *   - Before the real run, a deliberately broken copy must be rejected in
 *     exactly the cases where it is wrong. This shows the harness can fail.
 *
 * The test uses assert() for internal consistency checks, so do not define
 * NDEBUG when building it.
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
    GUARD       = 8,                           /* minimum sentinel shorts on each side of dst */
    MAX_HEAD    = GUARD + UNROLL - 1,          /* largest index of dst[0] within buf */
    BUF_LEN     = MAX_HEAD + MAX_LEN + GUARD,  /* fits the largest head, count, and trailing guard */
    SRC_MAX     = UNROLL - 1 + MAX_LEN,        /* upper bound on soff + n */
    MAX_REPORTS = 20,                          /* diagnostics printed per suite */
    TOTAL_CASES = UNROLL * (MAX_LEN + 1) * UNROLL,

    SRC_STEP    = 3,                           /* source value i is SRC_STEP * i + SRC_OFFSET */
    SRC_OFFSET  = -50,
    SRC_TOP     = SRC_STEP * (SRC_MAX - 1) + SRC_OFFSET,  /* largest source value */
    SENTINEL    = 12345
};

/* The case labels in duff_copy() are written out for exactly UNROLL == 8. */
static_assert(UNROLL == 8, "duff_copy's case labels are written for UNROLL == 8");

/* Source values must be distinct, so the step must be positive. */
static_assert(SRC_STEP > 0, "source values must be distinct");

/* Source values must fit in a short. */
static_assert(SRC_OFFSET >= SHRT_MIN && SRC_TOP <= SHRT_MAX,
              "source values must fit in a short");

/* The sentinel must fit in a short and lie above every source value, so it
 * can never be mistaken for copied data. */
static_assert(SENTINEL <= SHRT_MAX && SENTINEL > SRC_TOP,
              "SENTINEL must fit in a short and lie above the source range");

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

/* One test case: copy n shorts from source offset soff to destination offset doff. */
typedef struct {
    size_t soff;
    size_t n;
    size_t doff;
} copy_case;

/* A copy routine under test. */
typedef void (*copy_fn)(short *restrict to, const short *restrict from, size_t count);

/* Controls diagnostic output for one suite. Passed explicitly, so there is no
 * global state. */
typedef struct {
    bool enabled;
    size_t left;      /* diagnostics that may still be printed */
    size_t dropped;   /* diagnostics suppressed after the limit */
} diag_state;

/* Prints a diagnostic for one case to stderr, at most MAX_REPORTS per suite.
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

/* Value stored at index i of the source. i must be below SRC_MAX. */
static short source_value(size_t i)
{
    assert(i < SRC_MAX);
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
    /* Zero is handled first. Otherwise the do-while body would run once. */
    if (count == 0)
        return;

    const size_t rem = count % UNROLL;

    /* Passes through the loop, counting a partial pass as one. Computed this
     * way rather than as (count + UNROLL - 1) / UNROLL, which can overflow. */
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

/* A deliberately wrong copy that drops the last short. The harness must
 * reject every case with count >= 1 and accept count == 0. */
static void drop_last_short(short *restrict to, const short *restrict from, size_t count)
{
    if (count > 0)
        duff_copy(to, from, count - 1);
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

/* Runs one copy, then checks the destination and the source. Both checks
 * always run, so one case can report a problem in each. Returns true only if
 * both pass. */
static bool run_case(diag_state *d, const copy_case *c, copy_fn copy)
{
    /* The source block ends exactly where the copy's input ends. */
    const size_t src_len = c->soff + c->n;

    /* Index of dst[0] within buf. */
    const size_t head = GUARD + c->doff;

    /* malloc(0) may return NULL, which would look like an allocation failure,
     * so always request at least one element. */
    short *src_mem = malloc((src_len ? src_len : 1) * sizeof *src_mem);
    short *buf = malloc(BUF_LEN * sizeof *buf);

    if (src_mem == NULL || buf == NULL) {
        report(d, c, "out of memory\n");
        free(src_mem);
        free(buf);
        return false;
    }

    for (size_t i = 0; i < src_len; i++)
        src_mem[i] = source_value(i);

    for (size_t i = 0; i < BUF_LEN; i++)
        buf[i] = (short)SENTINEL;

    copy(buf + head, src_mem + c->soff, c->n);

    /* Both checks run unconditionally, so one case can report both kinds of
     * failure. */
    const bool dst_ok = destination_ok(d, buf, head, c);
    const bool src_ok = source_intact(d, src_mem, src_len, c);

    free(src_mem);
    free(buf);
    return dst_ok && src_ok;
}

/* Runs every case through copy and returns the number of failing cases. */
static size_t run_suite(copy_fn copy, diag_state *d)
{
    size_t failures = 0;
    size_t total = 0;

    d->left = MAX_REPORTS;
    d->dropped = 0;

    /* Every length at every source and destination offset. Each length covers
     * all UNROLL remainders over several passes, and alignment varies on
     * both sides. */
    for (size_t soff = 0; soff < UNROLL; soff++) {
        for (size_t n = 0; n <= MAX_LEN; n++) {
            for (size_t doff = 0; doff < UNROLL; doff++) {
                const copy_case c = { .soff = soff, .n = n, .doff = doff };
                total++;
                if (!run_case(d, &c, copy))
                    failures++;
            }
        }
    }

    assert(total == (size_t)TOTAL_CASES);

    if (d->enabled && d->dropped > 0)
        fprintf(stderr, "(%zu further diagnostics not shown)\n", d->dropped);

    return failures;
}

int main(void)
{
    /* Self-check: the harness must reject drop_last_short in every case with
     * count >= 1. Diagnostics stay off because rejection is expected. */
    diag_state quiet = { .enabled = false };
    const size_t expected_rejections = (size_t)UNROLL * MAX_LEN * UNROLL;
    const size_t rejected = run_suite(drop_last_short, &quiet);

    if (rejected != expected_rejections) {
        fprintf(stderr,
                "harness self-check failed: broken copy rejected in %zu cases, expected %zu\n",
                rejected, expected_rejections);
        return EXIT_FAILURE;
    }

    diag_state loud = { .enabled = true };
    const size_t failures = run_suite(duff_copy, &loud);

    if (failures == 0) {
        printf("harness self-check: broken copy rejected in all %zu cases that copy data\n",
               expected_rejections);
        printf("duff_copy: all %zu cases passed "
               "(source offsets 0..%d, sizes 0..%d, destination offsets 0..%d)\n",
               (size_t)TOTAL_CASES, UNROLL - 1, MAX_LEN, UNROLL - 1);
        return EXIT_SUCCESS;
    }

    fprintf(stderr, "duff_copy: %zu of %zu cases failed\n",
            failures, (size_t)TOTAL_CASES);
    return EXIT_FAILURE;
}
