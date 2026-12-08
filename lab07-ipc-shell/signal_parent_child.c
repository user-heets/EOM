#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

/* ./signal_parent_child default   - child без handler: SIGTERM його завершує
 * ./signal_parent_child handler   - child має handler для SIGTERM
 * ./signal_parent_child sigkill   - спроба встановити handler для SIGKILL */

static void handle_sigterm(int signal_number)
{
    (void)signal_number;

    const char message[] = "CHILD: SIGTERM caught by handler, exiting with 7\n";

    write(STDOUT_FILENO, message, sizeof(message) - 1);
    _exit(7);
}

int main(int argc, char *argv[])
{
    const char *mode = argc > 1 ? argv[1] : "default";

    if (strcmp(mode, "sigkill") == 0) {
        struct sigaction action = {0};

        action.sa_handler = handle_sigterm;
        sigemptyset(&action.sa_mask);

        if (sigaction(SIGKILL, &action, NULL) == -1) {
            printf("sigaction(SIGKILL) failed: %s\n", strerror(errno));
        } else {
            printf("sigaction(SIGKILL) unexpectedly succeeded\n");
        }

        return EXIT_SUCCESS;
    }

    pid_t pid = fork();

    if (pid == -1) {
        perror("fork");
        return EXIT_FAILURE;
    }

    if (pid == 0) {
        if (strcmp(mode, "handler") == 0) {
            struct sigaction action = {0};

            action.sa_handler = handle_sigterm;
            sigemptyset(&action.sa_mask);
            sigaction(SIGTERM, &action, NULL);
        }

        while (1) {
            pause();
        }
    }

    sleep(2);

    printf("PARENT: sending SIGTERM to child %d (mode: %s)\n", pid, mode);
    fflush(stdout);

    kill(pid, SIGTERM);

    int status;

    waitpid(pid, &status, 0);

    if (WIFSIGNALED(status)) {
        printf("PARENT: child killed by signal %d\n", WTERMSIG(status));
    } else if (WIFEXITED(status)) {
        printf("PARENT: child exited with status %d\n", WEXITSTATUS(status));
    }

    return EXIT_SUCCESS;
}
