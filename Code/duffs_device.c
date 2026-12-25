/*
 * Duff's device (Tom Duff, 1983).
 *
 * duff_copy() copies `count` shorts from `from` to `to`, unrolled UNROLL ways.
 * The switch jumps into the middle of the do-while, so the leftover
 * (count % UNROLL) copies run first, then the loop runs full passes of UNROLL.
 * The two ranges must not overlap; `restrict` tells the compiler so.
 *
 * The test runs every length in [0, MAX_LEN] with every source offset and every
 * destination offset in [0, UNROLL). Each destination sits in a buffer ringed by
 * sentinel words, so any write outside the destination is caught. After each
 * copy the test also checks that the source was not modified.
 */
#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>

enum {
    UNROLL  = 8,
    MAX_LEN = 40,
    GUARD   = 8,                                 /* sentinel words on each side */
    BUF_LEN = GUARD + UNROLL + MAX_LEN + GUARD,  /* room for every dst offset */
    SRC_LEN = UNROLL + MAX_LEN                   /* room for every src offset */
};

/* The case labels in duff_copy() are written for exactly UNROLL == 8. */
static_assert(UNROLL == 8, "duff_copy's case labels assume UNROLL == 8");

/* Source value i is SRC_STEP * i + SRC_OFFSET, for i in [0, SRC_LEN). */
#define SRC_STEP   3
#define SRC_OFFSET (-50)
#define SRC_MAX    (SRC_STEP * (SRC_LEN - 1) + SRC_OFFSET)

/* Must fit in a short and lie above every source value. */
#define SENTINEL ((short)12345)
static_assert(SENTINEL > SRC_MAX, "SENTINEL must be above the source range");

#if defined(__GNUC__) || defined(__clang__)
#define FALL_THROUGH __attribute__((fallthrough))
#else
#define FALL_THROUGH ((void)0)
#endif

/* One unrolled copy step. */
#define STEP (*to++ = *from++)

static short source_value(size_t i)
{
    return (short)(SRC_STEP * (long)i + SRC_OFFSET);
}

static void duff_copy(short *restrict to, const short *restrict from, size_t count)
{
    /* Must be checked first: the do-while body would otherwise run once,
     * and passes would wrap around. */
    if (count == 0)
        return;

    /* Full passes through the unrolled loop, rounded up. Written this way
     * rather than (count + UNROLL - 1) / UNROLL so it cannot overflow. */
    size_t passes = count / UNROLL + (count % UNROLL != 0);

    /* Every case falls through on purpose. Entering at case r performs the
     * r leftover copies; the first pass of the do-while then finishes them. */
    switch (count % UNROLL) {
    case 0:
        do {
            STEP;
            FALL_THROUGH;
    case 7:
            STEP;
            FALL_THROUGH;
    case 6:
            STEP;
            FALL_THROUGH;
    case 5:
            STEP;
            FALL_THROUGH;
    case 4:
            STEP;
            FALL_THROUGH;
    case 3:
            STEP;
            FALL_THROUGH;
    case 2:
            STEP;
            FALL_THROUGH;
    case 1:
            STEP;
        } while (--passes > 0);
    }
}

/* Checks that the source buffer still holds its original values. */
static bool source_intact(const short *src_buf)
{
    for (size_t i = 0; i < SRC_LEN; i++) {
        if (src_buf[i] != source_value(i)) {
            fprintf(stderr, "source[%zu] was modified: %hd, expected %hd\n",
                    i, src_buf[i], source_value(i));
            return false;
        }
    }
    return true;
}

/* Copies n shorts from src = src_buf + soff into dst = buf + GUARD + doff,
 * where buf is guarded on both sides. The destination's address modulo any
 * alignment boundary varies with doff, and the source's varies with soff.
 * Reports the first problem found and returns false on failure. */
static bool check_copy(const short *src_buf, size_t soff, size_t n, size_t doff)
{
    short buf[BUF_LEN];
    const short *src = src_buf + soff;
    const size_t head = GUARD + doff;   /* words before the destination */
    short *dst = buf + head;

    for (size_t i = 0; i < BUF_LEN; i++)
        buf[i] = SENTINEL;

    duff_copy(dst, src, n);

    for (size_t i = 0; i < BUF_LEN; i++) {
        if (i >= head && i < head + n) {
            size_t k = i - head;
            short expected = source_value(soff + k);
            if (buf[i] != expected) {
                fprintf(stderr,
                        "src offset %zu, count %zu, dst offset %zu: "
                        "dst[%zu] = %hd, expected %hd\n",
                        soff, n, doff, k, buf[i], expected);
                return false;
            }
        } else if (buf[i] != SENTINEL) {
            fprintf(stderr, "src offset %zu, count %zu, dst offset %zu: %s (buf[%zu])\n",
                    soff, n, doff,
                    i < head ? "wrote before start" : "wrote past end",
                    i);
            return false;
        }
    }

    if (!source_intact(src_buf))
        return false;

    return true;
}

int main(void)
{
    short src_buf[SRC_LEN];
    size_t failures = 0;
    size_t total = 0;

    for (size_t i = 0; i < SRC_LEN; i++)
        src_buf[i] = source_value(i);

    /* Every length at every source and destination offset, so all UNROLL
     * remainders are hit with several passes each, and alignment varies on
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
        printf("duff_copy: all %zu cases (source offsets 0..%d, sizes 0..%d, "
               "destination offsets 0..%d) passed\n",
               total, UNROLL - 1, MAX_LEN, UNROLL - 1);
        return EXIT_SUCCESS;
    }

    fprintf(stderr, "duff_copy: %zu of %zu cases failed\n", failures, total);
    return EXIT_FAILURE;
}
