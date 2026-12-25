/*
 * Duff's device (Tom Duff, 1983).
 *
 * duff_copy() copies `count` shorts from `from` to `to`, unrolled eight ways.
 * A switch on count % UNROLL jumps into the middle of a do-while loop. The
 * leftover copies run first, then the loop runs full passes of UNROLL copies.
 * The source and destination ranges must not overlap, which `restrict` states.
 *
 * The test copies every length in [0, MAX_LEN] from every source offset in
 * [0, UNROLL) to every destination offset in [0, UNROLL):
 *
 *   - Each destination sits between sentinel words, so any write outside the
 *     destination range is caught.
 *   - Source values are all distinct, so a copy from the wrong place fails.
 *   - Each source is a separate heap block of exactly soff + n shorts, so any
 *     read past the copied range is out of bounds. Value checks cannot see
 *     overreads, but AddressSanitizer can. Build with -fsanitize=address -g.
 *   - After each copy, the source is checked for modification.
 */
#include <assert.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>

enum {
    UNROLL      = 8,
    MAX_LEN     = 40,
    GUARD       = 8,                                /* sentinel words on each side */
    BUF_LEN     = GUARD + UNROLL + MAX_LEN + GUARD, /* room for every dst offset */
    SRC_MAX     = (UNROLL - 1) + MAX_LEN,           /* longest source block */
    MAX_REPORTS = 20,                               /* diagnostics printed at most */

    SRC_STEP    = 3,
    SRC_OFFSET  = -50,
    SENTINEL    = 12345
};

/* The case labels in duff_copy() are written for exactly UNROLL == 8. */
static_assert(UNROLL == 8, "duff_copy's case labels assume UNROLL == 8");

/* The sentinel must be above every source value, so it can never be
 * mistaken for copied data. */
static_assert(SENTINEL > SRC_STEP * (SRC_MAX - 1) + SRC_OFFSET,
              "SENTINEL must be above the source range");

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

static size_t reports_left = MAX_REPORTS;

/* Prints a diagnostic to stderr, at most MAX_REPORTS in total. */
static void PRINTF_LIKE(1, 2) report(const char *fmt, ...)
{
    if (reports_left == 0)
        return;
    reports_left--;

    va_list ap;
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
}

/* Source value i is SRC_STEP * i + SRC_OFFSET. The values are distinct,
 * and they fit in a short. */
static short source_value(size_t i)
{
    return (short)(SRC_STEP * (int)i + SRC_OFFSET);
}

static void duff_copy(short *restrict to, const short *restrict from, size_t count)
{
    /* Zero is handled first. Otherwise the do-while body would run once,
     * and the pass counter would wrap around. */
    if (count == 0)
        return;

    const size_t rem = count % UNROLL;

    /* Number of passes through the loop, counting a partial pass as one.
     * Written this way rather than (count + UNROLL - 1) / UNROLL so that it
     * cannot overflow. */
    size_t passes = count / UNROLL + (rem != 0);

    /* Every case falls through on purpose. Entering at case rem performs the
     * rem leftover copies. Each remaining pass performs UNROLL copies. */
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
static bool source_intact(const short *src, size_t n)
{
    for (size_t i = 0; i < n; i++) {
        if (src[i] != source_value(i)) {
            report("source[%zu] was modified: %hd, expected %hd\n",
                   i, src[i], source_value(i));
            return false;
        }
    }
    return true;
}

/* Returns true if buf holds the expected copy of n shorts at index head,
 * with SENTINEL everywhere else. The expected copy is source values
 * soff .. soff+n-1. */
static bool destination_ok(const short *buf, size_t head,
                           size_t soff, size_t n, size_t doff)
{
    for (size_t i = 0; i < BUF_LEN; i++) {
        if (i >= head && i < head + n) {
            const size_t k = i - head;
            const short expected = source_value(soff + k);
            if (buf[i] != expected) {
                report("src offset %zu, count %zu, dst offset %zu: "
                       "dst[%zu] = %hd, expected %hd\n",
                       soff, n, doff, k, buf[i], expected);
                return false;
            }
        } else if (buf[i] != SENTINEL) {
            report("src offset %zu, count %zu, dst offset %zu: %s (buf[%zu])\n",
                   soff, n, doff,
                   i < head ? "wrote before start" : "wrote past end",
                   i);
            return false;
        }
    }
    return true;
}

/* Copies n shorts from source offset soff to destination offset doff, then
 * checks the result. Returns false and reports the first problem found. */
static bool check_copy(size_t soff, size_t n, size_t doff)
{
    /* The heap block ends exactly where the copy's input ends. */
    const size_t src_len = soff + n;

    /* Allocate at least one element, so an empty block is never a NULL
     * pointer. */
    short *src_mem = malloc((src_len ? src_len : 1) * sizeof *src_mem);
    if (src_mem == NULL) {
        report("out of memory\n");
        return false;
    }

    for (size_t i = 0; i < src_len; i++)
        src_mem[i] = source_value(i);

    const short *src = src_mem + soff;

    short buf[BUF_LEN];
    const size_t head = GUARD + doff;   /* index of dst[0] within buf */
    short *dst = buf + head;

    for (size_t i = 0; i < BUF_LEN; i++)
        buf[i] = SENTINEL;

    duff_copy(dst, src, n);

    bool ok = destination_ok(buf, head, soff, n, doff)
           && source_intact(src_mem, src_len);

    free(src_mem);
    return ok;
}

int main(void)
{
    size_t failures = 0;
    size_t total = 0;

    /* Every length at every source and destination offset. Each length gets
     * all UNROLL remainders with several passes, and alignment varies on
     * both sides. */
    for (size_t soff = 0; soff < UNROLL; soff++) {
        for (size_t n = 0; n <= MAX_LEN; n++) {
            for (size_t doff = 0; doff < UNROLL; doff++) {
                total++;
                if (!check_copy(soff, n, doff))
                    failures++;
            }
        }
    }

    if (failures == 0) {
        printf("duff_copy: all %zu cases passed "
               "(source offsets 0..%d, sizes 0..%d, destination offsets 0..%d)\n",
               total, UNROLL - 1, MAX_LEN, UNROLL - 1);
        return EXIT_SUCCESS;
    }

    fprintf(stderr, "duff_copy: %zu of %zu cases failed", failures, total);
    if (failures > MAX_REPORTS)
        fprintf(stderr, " (only the first %d diagnostics are shown)", MAX_REPORTS);
    fprintf(stderr, "\n");
    return EXIT_FAILURE;
}
