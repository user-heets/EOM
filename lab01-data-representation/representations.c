#include <stdio.h>

static void print_binary32(unsigned int value)
{
    int started = 0;

    for (int i = 31; i >= 0; i--) {
        unsigned int bit = (value >> i) & 1u;

        if (bit)
            started = 1;
        if (started || i == 0)
            printf("%u", bit);
    }
}

int main(void)
{
    unsigned int values[] = {10, 65, 127, 255, 256, 1024};
    size_t count = sizeof(values) / sizeof(values[0]);

    printf("%-8s %-12s %s\n", "Decimal", "Hexadecimal", "Binary");

    for (size_t i = 0; i < count; i++) {
        printf("%-8u 0x%-10X ", values[i], values[i]);
        print_binary32(values[i]);
        printf("\n");
    }

    return 0;
}
