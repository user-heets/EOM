#include <stdio.h>
#include <stdint.h>

int main(void)
{
    uint8_t value = 255;

    printf("Before: %u\n", value);
    value++;
    printf("After value++: %u\n\n", value);

    uint8_t a = 254;
    uint8_t b = 255;
    uint8_t c = (uint8_t)(255 + 1); /* 256 не вміщується у 8 біт */
    uint8_t d = (uint8_t)(255 + 2);

    printf("254     -> %u\n", a);
    printf("255     -> %u\n", b);
    printf("255 + 1 -> %u\n", c);
    printf("255 + 2 -> %u\n", d);

    return 0;
}
