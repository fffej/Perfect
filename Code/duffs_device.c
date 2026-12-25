/* Duff's device (Tom Duff, 1983).
 *
 * Copies `count` shorts from `from` to `to`. The loop is unrolled 8x, and a
 * switch jumps into the middle of the do-while to handle the remainder first.
 */
#include <stdio.h>
#include <stddef.h>

void send(short *to, const short *from, size_t count)
{
    if (count == 0)
        return;

    size_t n = (count + 7) / 8;   /* number of passes through the unrolled loop */

    switch (count % 8) {
    case 0: do { *to++ = *from++;
    case 7:      *to++ = *from++;
    case 6:      *to++ = *from++;
    case 5:      *to++ = *from++;
    case 4:      *to++ = *from++;
    case 3:      *to++ = *from++;
    case 2:      *to++ = *from++;
    case 1:      *to++ = *from++;
            } while (--n > 0);
    }
}

int main(void)
{
    enum { N = 20 };
    short from[N], to[N];

    for (size_t i = 0; i < N; i++)
        from[i] = (short)i;

    send(to, from, N);

    for (size_t i = 0; i < N; i++)
        printf("%d ", to[i]);
    printf("\n");

    return 0;
}
