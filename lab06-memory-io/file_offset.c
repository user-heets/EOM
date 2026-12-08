#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

int main(int argc, char *argv[])
{
    /* З аргументом "seek" між двома read() виконується lseek(fd, 0, SEEK_SET). */
    int do_seek = argc > 1 && argv[1][0] == 's';

    char buffer[6];

    int fd = open("input.txt", O_RDONLY);

    if (fd == -1) {
        perror("open");
        return EXIT_FAILURE;
    }

    ssize_t n1 = read(fd, buffer, 5);

    if (n1 > 0) {
        buffer[n1] = '\0';
        printf("First:  [%s]\n", buffer);
    }

    if (do_seek && lseek(fd, 0, SEEK_SET) == -1) {
        perror("lseek");
    }

    ssize_t n2 = read(fd, buffer, 5);

    if (n2 > 0) {
        buffer[n2] = '\0';
        printf("Second: [%s]\n", buffer);
    }

    close(fd);

    return EXIT_SUCCESS;
}
