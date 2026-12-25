/*
 * Duff's device (Tom Duff, 1983).
 *
 * duff_copy() copies `count` shorts from `from` to `to`. The copy loop is
 * unrolled eight ways. A switch jumps into the middle of the do-while so the
 * first (count % 8) copies run before the first full pass. The source and
 * destination ranges must not overlap.
 */
#include <assert.h>
#include <stddef.h>
#include <stdio.h>

static void duff_copy(short *restrict to, const short *restrict from, size_t count)
{
    /* The guard is required: with count == 0, the do-while would run and
     * --passes would wrap around. */
    if (count == 0)
        return;

    size_t passes = (count + 7) / 8;   /* iterations of the unrolled loop */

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
    enum { N = 20 };
    short from[N], to[N];

    for (size_t i = 0; i < N; i++)
        from[i] = (short)i;

    duff_copy(to, from, N);

    for (size_t i = 0; i < N; i++) {
        assert(to[i] == from[i]);
        printf("%hd ", to[i]);
    }
    printf("\n");

    return 0;
}
