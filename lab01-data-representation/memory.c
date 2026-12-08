#include <stdio.h>
#include <stdint.h>

int main(void)
{
    uint32_t value = 0x12345678;

    unsigned char *p = (unsigned char *)&value;

    printf("value = 0x%08X\n\n", value);

    printf("%-20s %s\n", "Address", "Value");
    for (int i = 0; i < 4; i++) {
        printf("%-20p 0x%02X   (byte %d)\n", (void *)&p[i], p[i], i);
    }

    printf("\nByte order: %s\n",
           p[0] == 0x78 ? "Little-endian" :
           p[0] == 0x12 ? "Big-endian" : "Unknown");

    return 0;
}
