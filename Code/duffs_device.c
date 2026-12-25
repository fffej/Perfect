/*
 * Duff's device (Tom Duff, 1983).
 *
 * duff_copy() copies `count` shorts from `from` to `to`, unrolled eight ways.
 * The switch jumps into the middle of the do-while, so the leftover
 * (count % 8) copies run first, then the loop runs full passes of eight.
 * The ranges must not overlap, which `restrict` expresses.
 */
#include <stddef.h>
#include <stdio.h>

#define UNROLL   8
#define SENTINEL ((short)-1)

static void duff_copy(short *restrict to, const short *restrict from, size_t count)
{
    /* Required: with count == 0 the do-while would run once, and --passes
     * would wrap around to SIZE_MAX. */
    if (count == 0)
        return;

    /* Passes through the unrolled loop, rounded up. Written this way rather
     * than (count + UNROLL - 1) / UNROLL so that it cannot overflow. */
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

/* Copies n shorts and returns the number of mismatches or stray writes. */
static int check_copy(const short *from, size_t n)
{
    enum { PAD = 8, BUF = 40 + PAD };
    short to[BUF];
    int failures = 0;

    for (size_t i = 0; i < BUF; i++)
        to[i] = SENTINEL;   /* detects writes past the end */

    duff_copy(to, from, n);

    for (size_t i = 0; i < n; i++) {
        if (to[i] != from[i]) {
            fprintf(stderr, "count %zu: to[%zu] = %hd, expected %hd\n",
                    n, i, to[i], from[i]);
            failures++;
        }
    }

    for (size_t i = n; i < BUF; i++) {
        if (to[i] != SENTINEL) {
            fprintf(stderr, "count %zu: wrote past end at index %zu\n", n, i);
            failures++;
        }
    }

    return failures;
}

int main(void)
{
    enum { MAX = 40 };
    short from[MAX];
    int failures = 0;

    for (size_t i = 0; i < MAX; i++)
        from[i] = (short)((int)i * 3 - 50);

    /* Test every count from 0 to MAX so that all eight remainders are hit. */
    for (size_t n = 0; n <= MAX; n++)
        failures += check_copy(from, n);

    if (failures == 0)
        printf("all copy sizes 0..%d passed\n", MAX);

    return failures == 0 ? 0 : 1;
}
