/*
 * Duff's device (Tom Duff, 1983).
 *
 * duff_copy() copies `count` shorts from `from` to `to`, unrolled UNROLL ways.
 * The switch jumps into the middle of the do-while, so the leftover
 * (count % UNROLL) copies run first, then the loop runs full passes of UNROLL.
 * The two ranges must not overlap; `restrict` tells the compiler so.
 *
 * The test copies every length in [0, MAX_LEN] to every destination offset in
 * [0, UNROLL) inside a buffer ringed by guard words. For each copy it checks
 * the copied values and that no word outside the destination changed. After
 * all copies it checks that the source was not modified.
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>

enum {
    UNROLL  = 8,
    MAX_LEN = 40,
    GUARD   = 8,                                /* sentinel words on each side */
    BUF_LEN = GUARD + UNROLL + MAX_LEN + GUARD  /* room for every offset */
};

/* The case labels in duff_copy() are written for exactly UNROLL == 8. */
_Static_assert(UNROLL == 8, "duff_copy's case labels assume UNROLL == 8");

/* Source value i is SRC_STEP * i + SRC_OFFSET, for i in [0, MAX_LEN). */
#define SRC_STEP   3
#define SRC_OFFSET (-50)
#define SRC_MAX    (SRC_STEP * (MAX_LEN - 1) + SRC_OFFSET)

/* Must fit in a short and lie above every source value. */
#define SENTINEL ((short)12345)
_Static_assert(SENTINEL > SRC_MAX, "SENTINEL must be above the source range");

#if defined(__GNUC__) || defined(__clang__)
#define FALL_THROUGH __attribute__((fallthrough))
#else
#define FALL_THROUGH ((void)0)
#endif

/* One unrolled copy step. */
#define STEP (*to++ = *from++)

static short source_value(size_t i)
{
    return (short)((int)i * SRC_STEP + SRC_OFFSET);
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

/* Copies n shorts from src to dst = buf + GUARD + off, where buf is guarded on
 * both sides. The offset is in shorts relative to buf, so the destination's
 * address modulo any alignment boundary varies with off.
 * Reports the first problem found and returns false on failure. */
static bool check_copy(const short *src, size_t n, size_t off)
{
    short buf[BUF_LEN];
    const size_t head = GUARD + off;   /* words before the destination */
    short *dst = buf + head;

    for (size_t i = 0; i < BUF_LEN; i++)
        buf[i] = SENTINEL;

    duff_copy(dst, src, n);

    for (size_t i = 0; i < BUF_LEN; i++) {
        if (i >= head && i < head + n) {
            size_t k = i - head;
            if (buf[i] != src[k]) {
                fprintf(stderr, "count %zu, offset %zu: dst[%zu] = %hd, expected %hd\n",
                        n, off, k, buf[i], src[k]);
                return false;
            }
        } else if (buf[i] != SENTINEL) {
            fprintf(stderr, "count %zu, offset %zu: %s (buf[%zu])\n",
                    n, off,
                    i < head ? "wrote before start" : "wrote past end",
                    i);
            return false;
        }
    }

    return true;
}

static bool source_intact(const short *src)
{
    for (size_t i = 0; i < MAX_LEN; i++) {
        if (src[i] != source_value(i)) {
            fprintf(stderr, "source[%zu] was modified: %hd, expected %hd\n",
                    i, src[i], source_value(i));
            return false;
        }
    }
    return true;
}

int main(void)
{
    short source[MAX_LEN];
    size_t failures = 0;
    size_t total = 0;

    for (size_t i = 0; i < MAX_LEN; i++)
        source[i] = source_value(i);

    /* Every length at every offset, so all UNROLL remainders are hit with
     * several passes each. */
    for (size_t n = 0; n <= MAX_LEN; n++) {
        for (size_t off = 0; off < UNROLL; off++) {
            total++;
            if (!check_copy(source, n, off))
                failures++;
        }
    }

    if (!source_intact(source))
        failures++;

    if (failures == 0) {
        printf("duff_copy: all %zu cases (sizes 0..%d, offsets 0..%d) passed\n",
               total, MAX_LEN, UNROLL - 1);
        return EXIT_SUCCESS;
    }

    fprintf(stderr, "duff_copy: %zu of %zu cases failed\n", failures, total);
    return EXIT_FAILURE;
}
