/*
 * Duff's device (Tom Duff, 1983): a loop unrolled eight times, with a switch
 * that jumps into the middle of it to handle the remainder.
 *
 * Duff's original wrote every value to a single memory-mapped output register,
 * so `to` was never incremented. This version is a memory-to-memory copy.
 * In real code, use memcpy(). This is here to show the technique.
 */
#include <stddef.h>
#include <stdio.h>

/* Copy count shorts from `from` to `to`. The arrays must not overlap. */
static void duff_copy(short *restrict to, const short *restrict from,
                      size_t count)
{
    if (count == 0)
        return; /* otherwise case 0 would copy eight elements */

    /* Number of passes, rounded up, without risk of overflow. */
    size_t passes = count / 8 + (count % 8 != 0);

    switch (count % 8) {
    case 0: do { *to++ = *from++; /* fall through */
    case 7:      *to++ = *from++; /* fall through */
    case 6:      *to++ = *from++; /* fall through */
    case 5:      *to++ = *from++; /* fall through */
    case 4:      *to++ = *from++; /* fall through */
    case 3:      *to++ = *from++; /* fall through */
    case 2:      *to++ = *from++; /* fall through */
    case 1:      *to++ = *from++;
            } while (--passes > 0);
    }
}

int main(void)
{
    short from[20], to[20];
    const size_t len = sizeof from / sizeof from[0];

    for (size_t i = 0; i < len; i++)
        from[i] = (short)i;

    duff_copy(to, from, len);

    for (size_t i = 0; i < len; i++)
        printf("%d%c", to[i], i + 1 < len ? ' ' : '\n');

    return 0;
}
