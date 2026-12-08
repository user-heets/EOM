#include <stdio.h>

/* Додає до більшого числа менше, повторюючи це "times" разів. */
int analyze(int a, int b, int times)
{
    int result = 0;

    if (a > b) {
        result = a - b;
    } else {
        result = a + b;
    }

    for (int i = 0; i < times; i++) {
        result = result + a;
    }

    return result;
}

int main(void)
{
    printf("%d\n", analyze(10, 3, 4));
    printf("%d\n", analyze(2, 8, 4));

    return 0;
}
