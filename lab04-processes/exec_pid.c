#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

/* Запускає ./show_pid через exec: PID до і після exec має збігатися. */
int main(void)
{
    printf("Before exec: PID=%d\n", getpid());
    fflush(stdout);

    execl("./show_pid", "show_pid", (char *)NULL);

    perror("execl");

    return EXIT_FAILURE;
}
