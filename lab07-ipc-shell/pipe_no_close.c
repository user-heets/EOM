#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

/* Child читає pipe до EOF.
 *   ./pipe_no_close        - child правильно закриває свій write end: EOF приходить
 *   ./pipe_no_close leak   - child НЕ закриває свій write end: EOF не буде
 *                            (щоб не зависати назавжди, child має alarm(3)). */
int main(int argc, char *argv[])
{
    int leak = argc > 1 && strcmp(argv[1], "leak") == 0;
    int pipefd[2];

    if (pipe(pipefd) == -1) {
        perror("pipe");
        return EXIT_FAILURE;
    }

    pid_t pid = fork();

    if (pid == -1) {
        perror("fork");
        return EXIT_FAILURE;
    }

    if (pid == 0) {
        if (!leak) {
            close(pipefd[1]);
        }
        alarm(3);

        char buffer[128];
        ssize_t n;

        while ((n = read(pipefd[0], buffer, sizeof(buffer))) > 0) {
            printf("Child got %zd bytes: %.*s", n, (int)n, buffer);
            fflush(stdout);
        }

        printf("Child: read returned %zd (EOF)\n", n);
        close(pipefd[0]);
        exit(EXIT_SUCCESS);
    }

    close(pipefd[0]);

    const char message[] = "data from parent\n";

    write(pipefd[1], message, strlen(message));
    close(pipefd[1]); /* parent закрив свій write end */

    int status;

    waitpid(pid, &status, 0);

    if (WIFSIGNALED(status)) {
        printf("Parent: child killed by signal %d (SIGALRM=%d) - EOF так і не прийшов\n",
               WTERMSIG(status), SIGALRM);
    } else {
        printf("Parent: child exited normally (%d)\n", WEXITSTATUS(status));
    }

    return EXIT_SUCCESS;
}
