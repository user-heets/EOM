#include <stdio.h>
#include <stdlib.h>
#include <sys/wait.h>
#include <unistd.h>

/* Без аргументів — parent не викликає wait() (child стає zombie).
 * З аргументом "wait" — parent збирає статус через wait(NULL). */
int main(int argc, char **argv)
{
    pid_t pid = fork();

    if (pid < 0) {
        perror("fork");
        return EXIT_FAILURE;
    }

    if (pid == 0) {
        printf("CHILD: PID=%d, exiting now\n", getpid());
        return 0;
    }

    printf("PARENT: PID=%d, child=%d\n",
           getpid(),
           pid);
    fflush(stdout);

    if (argc > 1 && argv[1][0] == 'w') {
        sleep(2);
        wait(NULL);
        printf("PARENT: wait() called, child reaped\n");
    } else {
        printf("PARENT: sleeping without wait()\n");
    }
    fflush(stdout);

    sleep(15);

    return 0;
}
