/* Duff's device (Tom Duff, 1983). */
#include <stdio.h>

void send(short *to, short *from, int count)
{
    register int n = (count + 7) / 8;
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
    short from[20], to[20];
    int i;
    for (i = 0; i < 20; i++) from[i] = i;
    send(to, from, 20);
    for (i = 0; i < 20; i++) printf("%d ", to[i]);
    printf("\n");
    return 0;
}
