/*
 * Duff's device (Tom Duff, 1983).
 *
 * duff_copy() copies `count` shorts from `from` to `to`, unrolled eight ways.
 * The switch jumps into the middle of the do-while, so the leftover
 * (count % UNROLL) copies run first, then the loop runs full passes of UNROLL.
 * The ranges must not overlap, which `restrict` expresses.
 */
#include <stddef.h>
#include <stdio.h>

enum {
    UNROLL  = 8,
    MAX_LEN = 40,
    GUARD   = 8,                    /* sentinel words on each side of the destination */
    BUF_LEN = GUARD + MAX_LEN + GUARD
};

#define SENTINEL ((short)0x5A5A)    /* outside the source value range below */

static void duff_copy(short *restrict to, const short *restrict from, size_t count)
{
    /* With count == 0 the do-while would run once, and --passes would wrap. */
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

static short source[MAX_LEN];

/* Copies n shorts into the middle of a guarded buffer and returns the number
 * of mismatches or stray writes. */
static int check_copy(size_t n)
{
    short buf[BUF_LEN];
    short *to = buf + GUARD;
    int failures = 0;

    for (size_t i = 0; i < BUF_LEN; i++)
        buf[i] = SENTINEL;

    duff_copy(to, source, n);

    for (size_t i = 0; i < n; i++) {
        if (to[i] != source[i]) {
            fprintf(stderr, "count %zu: to[%zu] = %hd, expected %hd\n",
                    n, i, to[i], source[i]);
            failures++;
        }
    }

    for (size_t i = 0; i < GUARD; i++) {
        if (buf[i] != SENTINEL) {
            fprintf(stderr, "count %zu: wrote before start at offset %zu\n",
                    n, i);
            failures++;
        }
    }

    for (size_t i = GUARD + n; i < BUF_LEN; i++) {
        if (buf[i] != SENTINEL) {
            fprintf(stderr, "count %zu: wrote past end at offset %zu\n",
                    n, i - GUARD);
            failures++;
        }
    }

    return failures;
}

int main(void)
{
    int failures = 0;

    for (size_t i = 0; i < MAX_LEN; i++)
        source[i] = (short)((int)i * 3 - 50);

    /* Test every count from 0 to MAX_LEN so that all eight remainders
     * are hit, with multiple passes for each. */
    for (size_t n = 0; n <= MAX_LEN; n++)
        failures += check_copy(n);

    if (failures == 0)
        printf("all copy sizes 0..%d passed\n", MAX_LEN);
    else
        fprintf(stderr, "%d failure(s)\n", failures);

    return failures == 0 ? 0 : 1;
}
