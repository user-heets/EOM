#include <stdio.h>
#include <stdint.h>

int main(void)
{
    int8_t signed_value = -1;
    uint8_t unsigned_value = 255;

    printf("int8_t  signed_value   = %d\n", signed_value);
    printf("uint8_t unsigned_value = %u\n", unsigned_value);

    /* Приводимо до uint8_t, щоб побачити саме 1 байт, а не розширене до int значення */
    printf("signed_value   hex = 0x%02X\n", (uint8_t)signed_value);
    printf("unsigned_value hex = 0x%02X\n", unsigned_value);

    printf("signed_value   as unsigned = %u\n", (uint8_t)signed_value);
    printf("unsigned_value as signed   = %d\n", (int8_t)unsigned_value);

    printf("Однакові біти? %s\n",
           (uint8_t)signed_value == unsigned_value ? "так" : "ні");

    return 0;
}
