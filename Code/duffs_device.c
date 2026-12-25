/*
 * Duff's device (Tom Duff, 1983).
 *
 * duff_copy() copies `count` shorts from `from` to `to`, unrolling the loop
 * eight ways. The switch jumps into the middle of the do-while, so the
 * leftover (count % 8) copies run first, and the loop then runs full passes
 * of eight. The ranges must not overlap, which `restrict` expresses.
 */
#include <stddef.h>
#include <stdio.h>

static void duff_copy(short *restrict to, const short *restrict from, size_t count)
{
    /* Required guard: with count == 0 the do-while would run once and
     * --passes would wrap around to SIZE_MAX. */
    if (count == 0)
        return;

    /* Passes through the unrolled loop, rounded up. Written this way rather
     * than (count + 7) / 8 so that it cannot overflow for large counts. */
    size_t passes = count / 8 + (count % 8 != 0);

    /* Every case falls through on purpose. */
    switch (count % 8) {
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

int main(void)
{
    enum { MAX = 40, PAD = 8 };
    short from[MAX];
    short to[MAX + PAD];
    int failures = 0;

    for (size_t i = 0; i < MAX; i++)
        from[i] = (short)((int)i * 3 - 50);

    /* Test every count from 0 to MAX so that all eight remainders are hit. */
    for (size_t n = 0; n <= MAX; n++) {
        for (size_t i = 0; i < MAX + PAD; i++)
            to[i] = -1;   /* sentinel: detects writes past the end */

        duff_copy(to, from, n);

        for (size_t i = 0; i < n; i++) {
            if (to[i] != from[i]) {
                fprintf(stderr, "count %zu: to[%zu] = %hd, expected %hd\n",
                        n, i, to[i], from[i]);
                failures++;
            }
        }

        for (size_t i = n; i < MAX + PAD; i++) {
            if (to[i] != -1) {
                fprintf(stderr, "count %zu: wrote past end at index %zu\n", n, i);
                failures++;
            }
        }
    }

    if (failures == 0)
        printf("all copy sizes 0..%d passed\n", MAX);

    return failures == 0 ? 0 : 1;
}
