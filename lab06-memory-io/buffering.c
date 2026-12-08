#include <stdio.h>
#include <unistd.h>

int main(int argc, char *argv[])
{
    (void)argv;

    printf("A");
    printf("B");
    printf("C");

    /* З будь-яким аргументом — скидаємо stdio-буфер перед write() */
    if (argc > 1) {
        fflush(stdout);
    }

    write(STDOUT_FILENO, "D", 1);

    return 0;
}
