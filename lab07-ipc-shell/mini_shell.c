#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#define MAX_ARGS 64

typedef struct {
    char *argv[MAX_ARGS];
    char *outfile; /* ціль для ">" або NULL */
} Command;

/* Розбиває рядок на токени (пробіли/таби), розпізнає ">" та "|".
 * Повертає кількість команд (1 або 2), або -1 при синтаксичній помилці. */
static int parse_line(char *line, Command cmds[2])
{
    int count = 1;
    int argc = 0;
    int expect_file = 0;

    memset(&cmds[0], 0, sizeof(Command));
    memset(&cmds[1], 0, sizeof(Command));

    for (char *tok = strtok(line, " \t"); tok != NULL; tok = strtok(NULL, " \t")) {
        if (expect_file) {
            cmds[count - 1].outfile = tok;
            expect_file = 0;
        } else if (strcmp(tok, ">") == 0) {
            expect_file = 1;
        } else if (strcmp(tok, "|") == 0) {
            if (count == 2 || argc == 0) {
                fprintf(stderr, "myshell: syntax error near '|'\n");
                return -1;
            }
            cmds[0].argv[argc] = NULL;
            count = 2;
            argc = 0;
        } else {
            if (argc >= MAX_ARGS - 1) {
                fprintf(stderr, "myshell: too many arguments\n");
                return -1;
            }
            cmds[count - 1].argv[argc++] = tok;
        }
    }

    if (expect_file) {
        fprintf(stderr, "myshell: syntax error: expected file after '>'\n");
        return -1;
    }

    cmds[count - 1].argv[argc] = NULL;

    if (cmds[count - 1].argv[0] == NULL) {
        if (count == 2) {
            fprintf(stderr, "myshell: syntax error: missing command after '|'\n");
            return -1;
        }
        if (cmds[0].outfile != NULL) {
            fprintf(stderr, "myshell: syntax error: missing command before '>'\n");
            return -1;
        }
        return 0;
    }

    return count;
}

/* Виконується в child перед exec: відновлює SIGINT, робить redirection, запускає програму. */
static void run_child(Command *cmd, int in_fd, int out_fd, int close_a, int close_b)
{
    signal(SIGINT, SIG_DFL);

    if (in_fd != -1 && dup2(in_fd, STDIN_FILENO) == -1) {
        perror("dup2");
        _exit(EXIT_FAILURE);
    }

    if (out_fd != -1 && dup2(out_fd, STDOUT_FILENO) == -1) {
        perror("dup2");
        _exit(EXIT_FAILURE);
    }

    if (close_a != -1) {
        close(close_a);
    }
    if (close_b != -1) {
        close(close_b);
    }

    if (cmd->outfile != NULL) {
        int fd = open(cmd->outfile, O_WRONLY | O_CREAT | O_TRUNC, 0644);

        if (fd == -1) {
            perror(cmd->outfile);
            _exit(EXIT_FAILURE);
        }
        if (dup2(fd, STDOUT_FILENO) == -1) {
            perror("dup2");
            _exit(EXIT_FAILURE);
        }
        close(fd);
    }

    execvp(cmd->argv[0], cmd->argv);

    fprintf(stderr, "myshell: %s: %s\n", cmd->argv[0], strerror(errno));
    _exit(127);
}

static void wait_for(pid_t pid)
{
    int status;

    while (waitpid(pid, &status, 0) == -1) {
        if (errno == EINTR) {
            continue;
        }
        perror("waitpid");
        return;
    }

    if (WIFSIGNALED(status)) {
        printf("[terminated by signal %d]\n", WTERMSIG(status));
    }
}

static void run_simple(Command *cmd)
{
    pid_t pid = fork();

    if (pid == -1) {
        perror("fork");
        return;
    }

    if (pid == 0) {
        run_child(cmd, -1, -1, -1, -1);
    }

    wait_for(pid);
}

static void run_pipeline(Command *left, Command *right)
{
    int pipefd[2];

    if (pipe(pipefd) == -1) {
        perror("pipe");
        return;
    }

    pid_t child1 = fork();

    if (child1 == -1) {
        perror("fork");
        close(pipefd[0]);
        close(pipefd[1]);
        return;
    }

    if (child1 == 0) {
        run_child(left, -1, pipefd[1], pipefd[0], pipefd[1]);
    }

    pid_t child2 = fork();

    if (child2 == -1) {
        perror("fork");
        close(pipefd[0]);
        close(pipefd[1]);
        wait_for(child1);
        return;
    }

    if (child2 == 0) {
        run_child(right, pipefd[0], -1, pipefd[0], pipefd[1]);
    }

    /* Parent закриває обидва кінці: інакше reader не побачить EOF */
    close(pipefd[0]);
    close(pipefd[1]);

    wait_for(child1);
    wait_for(child2);
}

int main(void)
{
    char line[1024];

    /* Shell ігнорує SIGINT; child відновить SIG_DFL перед exec */
    signal(SIGINT, SIG_IGN);

    while (1) {
        printf("myshell> ");
        fflush(stdout);

        if (fgets(line, sizeof(line), stdin) == NULL) {
            if (feof(stdin)) {
                printf("\n");
                break;
            }
            if (errno == EINTR) {
                clearerr(stdin);
                printf("\n");
                continue;
            }
            break;
        }

        line[strcspn(line, "\n")] = '\0';

        Command cmds[2];
        int count = parse_line(line, cmds);

        if (count <= 0) {
            continue;
        }

        if (count == 1) {
            char **argv = cmds[0].argv;

            if (strcmp(argv[0], "exit") == 0) {
                break;
            }

            if (strcmp(argv[0], "cd") == 0) {
                const char *target = argv[1] != NULL ? argv[1] : getenv("HOME");

                if (target == NULL || chdir(target) == -1) {
                    fprintf(stderr, "cd: %s: %s\n",
                            target ? target : "(no HOME)", strerror(errno));
                }
                continue;
            }

            run_simple(&cmds[0]);
        } else {
            run_pipeline(&cmds[0], &cmds[1]);
        }
    }

    return EXIT_SUCCESS;
}
