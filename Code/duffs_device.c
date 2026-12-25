/*
 * Duff's device (Tom Duff, 1983).
 *
 * duff_copy() copies `count` shorts from `from` to `to`, unrolled UNROLL ways.
 * A switch on count % UNROLL jumps into the middle of a do-while loop. The
 * leftover copies run first, then the loop runs full passes of UNROLL copies.
 * The source and destination ranges must not overlap; `restrict` tells the
 * compiler so.
 *
 * The test copies every length in [0, MAX_LEN] from every source offset in
 * [0, UNROLL) to every destination offset in [0, UNROLL). Each destination is
 * surrounded by sentinel words, so any write outside the destination is
 * caught. Source values are all distinct, so a copy from the wrong place
 * cannot pass. After each copy the test also checks that the source was not
 * modified. Overreads of the source are not visible to value checks; run the
 * test under AddressSanitizer to catch them.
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
    SRC_LEN     = UNROLL + MAX_LEN,                 /* room for every src offset */
    MAX_REPORTS = 20,                               /* diagnostics printed at most */

    SRC_STEP    = 3,
    SRC_OFFSET  = -50,
    SENTINEL    = 12345
};

/* The case labels in duff_copy() are written for exactly UNROLL == 8. */
static_assert(UNROLL == 8, "duff_copy's case labels assume UNROLL == 8");

/* The sentinel must be above every source value so it can never be
 * mistaken for copied data. */
static_assert(SENTINEL > SRC_STEP * (SRC_LEN - 1) + SRC_OFFSET,
              "SENTINEL must be above the source range");

#if defined(__has_attribute)
#  if __has_attribute(fallthrough)
#    define FALL_THROUGH __attribute__((fallthrough))
#  endif
#endif
#ifndef FALL_THROUGH
#  define FALL_THROUGH ((void)0)
#endif

static size_t reports_left = MAX_REPORTS;

/* Prints a diagnostic, up to MAX_REPORTS in total. */
static void report(const char *fmt, ...)
{
    if (reports_left == 0)
        return;
    reports_left--;

    va_list ap;
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
}

/* Source value i is SRC_STEP * i + SRC_OFFSET. The values are distinct and
 * fit in a short. */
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

    /* Passes through the loop, counting a partial pass as one. Written this
     * way rather than (count + UNROLL - 1) / UNROLL so it cannot overflow. */
    size_t passes = count / UNROLL + (rem != 0);

    /* Every case falls through on purpose. Entering at case rem performs the
     * rem leftover copies. The first pass then ends, and the remaining passes
     * each perform UNROLL copies. */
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

/* Returns true if the source buffer still holds its original values. */
static bool source_intact(const short *src_buf)
{
    for (size_t i = 0; i < SRC_LEN; i++) {
        if (src_buf[i] != source_value(i)) {
            report("source[%zu] was modified: %hd, expected %hd\n",
                   i, src_buf[i], source_value(i));
            return false;
        }
    }
    return true;
}

/* Copies n shorts from src_buf + soff to the destination at doff, inside a
 * buffer guarded on both sides by SENTINEL. Varying soff and doff varies the
 * alignment of source and destination. Reports the first problem found and
 * returns false on failure. */
static bool check_copy(const short *src_buf, size_t soff, size_t n, size_t doff)
{
    short buf[BUF_LEN];
    const size_t head = GUARD + doff;   /* index of dst[0] within buf */
    short *dst = buf + head;
    const short *src = src_buf + soff;

    for (size_t i = 0; i < BUF_LEN; i++)
        buf[i] = SENTINEL;

    duff_copy(dst, src, n);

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

    return source_intact(src_buf);
}

int main(void)
{
    short src_buf[SRC_LEN];
    size_t failures = 0;
    size_t total = 0;

    for (size_t i = 0; i < SRC_LEN; i++)
        src_buf[i] = source_value(i);

    /* Every length at every source and destination offset. Each length gets
     * all UNROLL remainders with several passes, and alignment varies on
     * both sides. */
    for (size_t soff = 0; soff < UNROLL; soff++) {
        for (size_t n = 0; n <= MAX_LEN; n++) {
            for (size_t doff = 0; doff < UNROLL; doff++) {
                total++;
                if (!check_copy(src_buf, soff, n, doff))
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
