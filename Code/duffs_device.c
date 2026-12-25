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

/* The case labels in duff_copy() are written for exactly UNROLL == 8. */
_Static_assert(UNROLL == 8, "duff_copy's case labels assume UNROLL == 8");

/* Source value i is SRC_STEP * i + SRC_OFFSET, for i in [0, MAX_LEN). */
#define SRC_STEP   3
#define SRC_OFFSET (-50)
#define SRC_MAX    (SRC_STEP * (MAX_LEN - 1) + SRC_OFFSET)

/* Must fit in a short and lie outside the range of source values. */
#define SENTINEL ((short)12345)
_Static_assert(SENTINEL > SRC_MAX, "SENTINEL must be above the source range");

static short source[MAX_LEN];

static void duff_copy(short *restrict to, const short *restrict from, size_t count)
{
    /* Must be checked first: the do-while body would otherwise run once,
     * and passes would wrap around. */
    if (count == 0)
        return;

    /* Passes through the unrolled loop, rounded up. Written this way rather
     * than (count + UNROLL - 1) / UNROLL so it cannot overflow. */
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

/* Copies n shorts into the middle of a guarded buffer. Reports the first
 * problem found and returns 1, or returns 0 if the copy is correct. */
static int check_length(size_t n)
{
    short buf[BUF_LEN];
    short *dst = buf + GUARD;

    for (size_t i = 0; i < BUF_LEN; i++)
        buf[i] = SENTINEL;

    duff_copy(dst, source, n);

    for (size_t i = 0; i < BUF_LEN; i++) {
        if (i < GUARD) {
            if (buf[i] != SENTINEL) {
                fprintf(stderr, "count %zu: wrote before start (guard offset %zu)\n",
                        n, i);
                return 1;
            }
        } else if (i < GUARD + n) {
            size_t k = i - GUARD;
            if (buf[i] != source[k]) {
                fprintf(stderr, "count %zu: dst[%zu] = %hd, expected %hd\n",
                        n, k, buf[i], source[k]);
                return 1;
            }
        } else if (buf[i] != SENTINEL) {
            fprintf(stderr, "count %zu: wrote past end (offset %zu)\n",
                    n, i - GUARD - n);
            return 1;
        }
    }

    return 0;
}

int main(void)
{
    int failing_lengths = 0;

    fill_source();

    /* Every length from 0 to MAX_LEN, so all UNROLL remainders are hit,
     * each with several passes. */
    for (size_t n = 0; n <= MAX_LEN; n++)
        failing_lengths += check_length(n);

    if (failing_lengths == 0) {
        printf("duff_copy: all copy sizes 0..%d passed\n", MAX_LEN);
        return EXIT_SUCCESS;
    }

    fprintf(stderr, "duff_copy: %d of %d sizes failed\n",
            failing_lengths, MAX_LEN + 1);
    return EXIT_FAILURE;
}
