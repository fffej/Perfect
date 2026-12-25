/*
 * Duff's device (Tom Duff, 1983) and an exhaustive test of it.
 *
 * duff_copy() copies `count` shorts from `from` to `to`, unrolled UNROLL ways.
 * A switch on count % UNROLL jumps into the middle of a do-while loop. The
 * first pass copies the remainder, or a full UNROLL when the remainder is
 * zero. Every later pass copies a full UNROLL. The source and destination
 * ranges must not overlap; `restrict` promises this.
 *
 * The test runs every length in [0, MAX_LEN] from every source offset in
 * [0, UNROLL) to every destination offset in [0, UNROLL), for a total of
 * UNROLL * (MAX_LEN + 1) * UNROLL cases.
 *
 *   - The destination lives in a heap buffer surrounded by sentinel words.
 *     Writes outside the destination range but inside the buffer are caught by
 *     value checks. Writes outside the buffer are caught by AddressSanitizer.
 *   - Source values are all distinct, so a copy from the wrong place fails.
 *   - Each source is its own heap block of exactly soff + n shorts, so any read
 *     past the copied range is out of bounds. Value checks cannot see overreads,
 *     but AddressSanitizer can.
 *   - After each copy, the whole source block is checked for modification.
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
    GUARD       = 8,                           /* sentinel shorts on each side of dst */
    MAX_HEAD    = GUARD + UNROLL - 1,          /* largest index of dst[0] within buf */
    BUF_LEN     = MAX_HEAD + MAX_LEN + GUARD,  /* fits the largest head + count + guard */
    SRC_MAX     = UNROLL - 1 + MAX_LEN,        /* upper bound on soff + n */
    MAX_REPORTS = 20,                          /* diagnostics printed at most */
    TOTAL_CASES = UNROLL * (MAX_LEN + 1) * UNROLL,

    SRC_STEP    = 3,                           /* source value i is SRC_STEP * i + SRC_OFFSET */
    SRC_OFFSET  = -50,
    SRC_TOP     = SRC_STEP * (SRC_MAX - 1) + SRC_OFFSET,  /* largest source value */
    SENTINEL    = 12345
};

/* The case labels in duff_copy() are written out for exactly UNROLL == 8. */
static_assert(UNROLL == 8, "duff_copy's case labels assume UNROLL == 8");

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

static size_t diagnostics_left = MAX_REPORTS;
static size_t diagnostics_dropped = 0;

/* Prints a diagnostic for one case to stderr, at most MAX_REPORTS in total.
 * Later diagnostics are counted so the summary can mention them. */
static void PRINTF_LIKE(2, 3) report_case(const copy_case *c, const char *fmt, ...)
{
    if (diagnostics_left == 0) {
        diagnostics_dropped++;
        return;
    }
    diagnostics_left--;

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
 * The switch enters the loop at case count % UNROLL, so the first pass copies
 * the remainder. When the remainder is zero it enters at case 0, so the first
 * pass copies a full UNROLL. Every later pass copies a full UNROLL.
 *
 * The fall-throughs are intentional. The case labels sit inside the do-while
 * body, which is why they are not indented like ordinary switch cases. */
static void duff_copy(short *restrict to, const short *restrict from, size_t count)
{
    /* Zero is handled first. Otherwise the do-while body would run once. */
    if (count == 0)
        return;

    const size_t rem = count % UNROLL;

    /* Number of passes through the loop, counting a partial pass as one.
     * Computed this way rather than as (count + UNROLL - 1) / UNROLL so that
     * it cannot overflow. */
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

/* Returns true if src[0..n) still holds its original values. */
static bool source_intact(const short *src, size_t n, const copy_case *c)
{
    for (size_t i = 0; i < n; i++) {
        const short expected = source_value(i);
        if (src[i] != expected) {
            report_case(c, "source[%zu] was modified: %hd, expected %hd\n",
                        i, src[i], expected);
            return false;
        }
    }
    return true;
}

/* Returns true if buf holds the expected copy of c->n shorts starting at
 * index head, with SENTINEL everywhere else. The expected copy is the source
 * values at indices c->soff .. c->soff + c->n - 1. */
static bool destination_ok(const short *buf, size_t head, const copy_case *c)
{
    const size_t end = head + c->n;

    for (size_t i = 0; i < BUF_LEN; i++) {
        if (i >= head && i < end) {
            const size_t k = i - head;
            const short expected = source_value(c->soff + k);
            if (buf[i] != expected) {
                report_case(c, "dst[%zu] = %hd, expected %hd\n",
                            k, buf[i], expected);
                return false;
            }
        } else if (buf[i] != SENTINEL) {
            report_case(c, "%s: buf[%zu] = %hd, expected sentinel %d\n",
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
static bool run_case(const copy_case *c)
{
    /* The source block ends exactly where the copy's input ends. */
    const size_t src_len = c->soff + c->n;

    /* Index of dst[0] within buf. */
    const size_t head = GUARD + c->doff;

    /* Allocate at least one element. malloc(0) may return NULL, which would
     * be mistaken for an allocation failure. */
    short *src_mem = malloc((src_len ? src_len : 1) * sizeof *src_mem);
    short *buf = malloc(BUF_LEN * sizeof *buf);
    bool ok = false;

    if (src_mem == NULL || buf == NULL) {
        report_case(c, "out of memory\n");
    } else {
        for (size_t i = 0; i < src_len; i++)
            src_mem[i] = source_value(i);

        for (size_t i = 0; i < BUF_LEN; i++)
            buf[i] = SENTINEL;

        duff_copy(buf + head, src_mem + c->soff, c->n);

        /* Both checks run unconditionally so that each failure is reported. */
        const bool dst_ok = destination_ok(buf, head, c);
        const bool src_ok = source_intact(src_mem, src_len, c);
        ok = dst_ok && src_ok;
    }

    free(src_mem);
    free(buf);
    return ok;
}

int main(void)
{
    size_t failures = 0;
    size_t total = 0;

    /* Every length at every source and destination offset. Each length covers
     * all UNROLL remainders over several passes, and alignment varies on
     * both sides. */
    for (size_t soff = 0; soff < UNROLL; soff++) {
        for (size_t n = 0; n <= MAX_LEN; n++) {
            for (size_t doff = 0; doff < UNROLL; doff++) {
                const copy_case c = { .soff = soff, .n = n, .doff = doff };
                total++;
                if (!run_case(&c))
                    failures++;
            }
        }
    }

    assert(total == (size_t)TOTAL_CASES);

    if (failures == 0) {
        printf("duff_copy: all %zu cases passed "
               "(source offsets 0..%d, sizes 0..%d, destination offsets 0..%d)\n",
               total, UNROLL - 1, MAX_LEN, UNROLL - 1);
        return EXIT_SUCCESS;
    }

    fprintf(stderr, "duff_copy: %zu of %zu cases failed\n", failures, total);
    if (diagnostics_dropped > 0)
        fprintf(stderr, "(%zu further diagnostics not shown)\n", diagnostics_dropped);
    return EXIT_FAILURE;
}
