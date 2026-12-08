#include <stdio.h>
#include <stdint.h>
#include <ctype.h>

static void print_binary(unsigned char value)
{
    for (int i = 7; i >= 0; i--)
        printf("%u", (value >> i) & 1u);
}

static void inspect_byte(void)
{
    unsigned int input;

    printf("Enter value (0-255): ");
    if (scanf("%u", &input) != 1 || input > 255) {
        printf("Invalid value\n");
        return;
    }

    unsigned char value = (unsigned char)input;

    printf("\nDecimal:      %u\n", value);
    printf("Hexadecimal:  0x%02X\n", value);
    printf("Binary:       ");
    print_binary(value);
    printf("\n");

    if (isprint(value))
        printf("Character:    %c\n", value);
    else
        printf("Character:    (not printable)\n");

    printf("As int8_t:    %d\n", (int8_t)value);
}

static void inspect_word(void)
{
    uint32_t value;

    printf("Value (hex, e.g. 12345678): 0x");
    if (scanf("%x", &value) != 1) {
        printf("Invalid value\n");
        return;
    }

    unsigned char *p = (unsigned char *)&value;

    printf("\nValue: 0x%08X\n\n", value);
    printf("Size: %zu bytes\n\n", sizeof(value));

    printf("Memory:\n");
    for (size_t i = 0; i < sizeof(value); i++)
        printf("byte %zu: 0x%02X\n", i, p[i]);

    /* Порядок байтів визначаємо експериментально, а не друкуємо готовий текст */
    uint32_t probe = 1;
    const char *order = (*(unsigned char *)&probe == 1) ? "Little-endian"
                                                         : "Big-endian";
    printf("\nByte order: %s\n", order);
}

int main(void)
{
    int mode;

    printf("1 - one byte (0-255)\n2 - 32-bit value\nMode: ");
    if (scanf("%d", &mode) != 1)
        return 1;

    if (mode == 1)
        inspect_byte();
    else if (mode == 2)
        inspect_word();
    else
        printf("Unknown mode\n");

    return 0;
}
