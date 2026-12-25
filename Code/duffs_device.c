/*
 * Duff's device (Tom Duff, 1983).
 *
 * duff_copy() copies `count` shorts from `from` to `to`, unrolled UNROLL ways.
 * The switch jumps into the middle of the do-while, so the leftover
 * (count % UNROLL) copies run first, then the loop runs full passes of UNROLL.
 * The two ranges must not overlap; `restrict` tells the compiler so.
 *
 * The test copies every length from 0 to MAX_LEN into the middle of a buffer
 * surrounded by guard words, then checks the copied values and that no
 * guard word was touched.
 */
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>

enum {
    UNROLL  = 8,
    MAX_LEN = 40,
    GUARD   = 8,                    /* sentinel words on each side of the destination */
    BUF_LEN = GUARD + MAX_LEN + GUARD
};

/* The case labels in duff_copy() are written for exactly UNROLL copies per pass. */
_Static_assert(UNROLL == 8, "duff_copy's case labels assume UNROLL == 8");

/* Source value i is SRC_STEP * i + SRC_OFFSET, for i in [0, MAX_LEN). */
#define SRC_STEP   3
#define SRC_OFFSET (-50)

/* Must fit in a short and lie outside the range of source values. */
#define SENTINEL ((short)12345)
#define SRC_MAX  (SRC_STEP * (MAX_LEN - 1) + SRC_OFFSET)
_Static_assert(SENTINEL > SRC_MAX, "SENTINEL must be outside the source range");

static short source[MAX_LEN];

static void duff_copy(short *restrict to, const short *restrict from, size_t count)
{
    /* With count == 0 the do-while would still run once, and --passes would wrap. */
    if (count == 0)
        return;

    /* Full passes through the unrolled loop, rounded up. Written this way
     * rather than (count + UNROLL - 1) / UNROLL so it cannot overflow. */
    size_t passes = count / UNROLL + (count % UNROLL != 0);

    /* Every case falls through on purpose. */
    switch (count % UNROLL) {
    case 0: do { *to++ = *from++;
    case 7:      *to++ = *from++;
    case 6:      *to++ = *from++;
    case 5:      *to++ = *from++;
    case 4:      *to++ = *from++;
    case 3:      *to++ = *from++;
    case 2:      *to++ = *from++;
    case 1:      *to++ = *from++;
            } while (--passes > 0);
    }
}

static void fill_source(void)
{
    for (size_t i = 0; i < MAX_LEN; i++)
        source[i] = (short)((int)i * SRC_STEP + SRC_OFFSET);
}

/* Copies n shorts into the middle of a guarded buffer and returns the number
 * of mismatches or stray writes. */
static int check_copy(size_t n)
{
    short buf[BUF_LEN];
    short *dst = buf + GUARD;
    int failures = 0;

    for (size_t i = 0; i < BUF_LEN; i++)
        buf[i] = SENTINEL;

    duff_copy(dst, source, n);

    for (size_t i = 0; i < BUF_LEN; i++) {
        if (i < GUARD) {
            if (buf[i] != SENTINEL) {
                fprintf(stderr, "count %zu: wrote before start at offset %zu\n",
                        n, i);
                failures++;
            }
        } else if (i < GUARD + n) {
            size_t k = i - GUARD;
            if (buf[i] != source[k]) {
                fprintf(stderr, "count %zu: dst[%zu] = %hd, expected %hd\n",
                        n, k, buf[i], source[k]);
                failures++;
            }
        } else {
            if (buf[i] != SENTINEL) {
                fprintf(stderr, "count %zu: wrote past end at offset %zu\n",
                        n, i - GUARD - n);
                failures++;
            }
        }
    }

    return failures;
}

int main(void)
{
    int failures = 0;

    fill_source();

    /* Every length from 0 to MAX_LEN, so all UNROLL remainders are hit,
     * each with several passes. */
    for (size_t n = 0; n <= MAX_LEN; n++)
        failures += check_copy(n);

    if (failures == 0) {
        printf("all copy sizes 0..%d passed\n", MAX_LEN);
        return EXIT_SUCCESS;
    }

    fprintf(stderr, "%d failure(s)\n", failures);
    return EXIT_FAILURE;
}
