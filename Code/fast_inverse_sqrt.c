/* The fast inverse square root trick made famous by Quake III Arena. */
#include <stdio.h>

float Q_rsqrt(float number)
{
    long i;
    float x2, y;

    x2 = number * 0.5F;
    y = number;
    i = * ( long * ) &y;
    i = 0x5f3759df - ( i >> 1 );
    y = * ( float * ) &i;
    y = y * ( 1.5F - ( x2 * y * y ) );
    return y;
}

int main(void)
{
    printf("%f\n", Q_rsqrt(4.0F));
    return 0;
}
