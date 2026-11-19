#define _POSIX_C_SOURCE 200809L
#include "common.h"

#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

static volatile sig_atomic_t interrupted = 0;

static void on_interrupt(int signal_number) {
    interrupted = signal_number;
}

static pid_t start_child(const char *path, int fd, pid_t next_pid) {
    char fd_text[32], pid_text[32];
    snprintf(fd_text, sizeof(fd_text), "%d", fd);
    snprintf(pid_text, sizeof(pid_text), "%ld", (long) next_pid);
    sigset_t stop_signals, previous;
    if (sigemptyset(&stop_signals) == -1 ||
        sigaddset(&stop_signals, SIGTERM) == -1 ||
        sigaddset(&stop_signals, SIGINT) == -1 ||
        sigprocmask(SIG_BLOCK, &stop_signals, &previous) == -1) {
        perror("block stop signals");
        return -1;
    }
    // ребёнок наследует блокировку даже при немедленном завершении родителя
    pid_t pid = fork();
    if (pid == -1) {
        perror("fork");
    } else if (pid == 0) {
        execl(path, path, fd_text, pid_text, (char *) NULL);
        perror(path);
        _exit(127);
    }
    if (sigprocmask(SIG_SETMASK, &previous, NULL) == -1) {
        perror("restore signal mask");
        interrupted = SIGTERM;
    }
    return pid;
}

static int wait_result(const sigset_t *events, pid_t child2) {
    while (!interrupted) {
        siginfo_t info;
        int event = sigwaitinfo(events, &info);
        if (event == -1) {
            if (errno == EINTR) {
                continue;
            }
            perror("sigwaitinfo");
            return -1;
        }
        if (event == SIGCHLD) {
            fprintf(stderr, "a worker exited before shutdown\n");
            return -1;
        }
        if (event == SIGUSR1 && info.si_pid == child2) {
            return 0;
        }
    }
    return -1;
}

static int exchange_line(int fd, const char *line, size_t length,
                         pid_t child1, pid_t child2, const sigset_t *events) {
    if (length > SIZE_MAX - sizeof(Message) - 1) {
        fprintf(stderr, "line is too long\n");
        return -1;
    }
    size_t size = sizeof(Message) + length + 1;
    off_t file_size = (off_t) size;
    if (file_size < 0 || (uintmax_t) file_size != size) {
        fprintf(stderr, "file size overflow\n");
        return -1;
    }
    if (ftruncate(fd, file_size) == -1) {
        perror("ftruncate");
        return -1;
    }
    Message *message = map_message(fd, size);
    if (message == NULL) {
        return -1;
    }
    message->length = length;
    memcpy(message->data, line, length);
    message->data[length] = '\0';

    int status = -1;
    if (kill(child1, SIGUSR1) == -1) {
        perror("notify child1");
    } else if (wait_result(events, child2) == 0) {
        if (message->length > length) {
            fprintf(stderr, "invalid result length\n");
        } else if (fwrite(message->data, 1, message->length, stdout) != message->length ||
                   fflush(stdout) == EOF) {
            perror("write result");
        } else {
            status = 0;
        }
    }
    if (unmap_message(message, size) == -1) {
        status = -1;
    }
    return status;
}

static int stop_child(pid_t pid) {
    if (pid <= 0) {
        return 0;
    }
    int result = 0;
    if (kill(pid, SIGTERM) == -1 && errno != ESRCH) {
        perror("stop child");
        result = -1;
    }
    int status;
    pid_t waited;
    do {
        waited = waitpid(pid, &status, 0);
    } while (waited == -1 && errno == EINTR);
    if (waited == -1) {
        perror("waitpid");
        return -1;
    }
    if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
        fprintf(stderr, "[parent] worker %ld failed\n", (long) pid);
        result = -1;
    }
    return result;
}

int main(int argc, char **argv) {
    if (argc != 1 && argc != 3) {
        fprintf(stderr, "usage: %s [child1_path child2_path]\n", argv[0]);
        return EXIT_FAILURE;
    }
    char *default_paths[2] = {NULL, NULL};
    const char *paths[2];
    if (argc == 3) {
        paths[0] = argv[1];
        paths[1] = argv[2];
    } else {
        const char *slash = strrchr(argv[0], '/');
        size_t prefix = slash == NULL ? 0 : (size_t) (slash - argv[0] + 1);
        for (int i = 0; i < 2; ++i) {
            default_paths[i] = malloc(prefix + sizeof("./child1"));
            if (default_paths[i] == NULL) {
                perror("malloc");
                free(default_paths[0]);
                return EXIT_FAILURE;
            }
            memcpy(default_paths[i], argv[0], prefix);
            strcpy(default_paths[i] + prefix, i == 0 ? "child1" : "child2");
            paths[i] = default_paths[i];
        }
    }

    int status = EXIT_FAILURE;
    int fd = -1;
    pid_t child1 = -1, child2 = -1;
    char filename[] = "/tmp/osi-lab4-XXXXXX";
    char *line = NULL;
    size_t capacity = 0;
    sigset_t events;
    struct sigaction action = {0};
    action.sa_handler = on_interrupt;
    struct sigaction ignore = {0};
    ignore.sa_handler = SIG_IGN;
    if (sigemptyset(&action.sa_mask) == -1 || sigemptyset(&ignore.sa_mask) == -1 ||
        sigaction(SIGINT, &action, NULL) == -1 ||
        sigaction(SIGTERM, &action, NULL) == -1 ||
        sigaction(SIGPIPE, &ignore, NULL) == -1 || block_events(&events) == -1) {
        perror("parent signals");
        goto cleanup;
    }
    fd = mkstemp(filename);
    if (fd == -1) {
        perror("mkstemp");
        goto cleanup;
    }
    child2 = start_child(paths[1], fd, getpid());
    if (child2 == -1) {
        goto cleanup;
    }
    child1 = start_child(paths[0], fd, child2);
    if (child1 == -1) {
        goto cleanup;
    }
    fprintf(stderr, "[parent pid=%ld] child1=%ld child2=%ld file=%s\n",
            (long) getpid(), (long) child1, (long) child2, filename);

    while (!interrupted) {
        errno = 0;
        ssize_t length = getline(&line, &capacity, stdin);
        if (length == -1) {
            if (feof(stdin) && !interrupted) {
                status = EXIT_SUCCESS;
            } else if (!interrupted) {
                perror("getline");
            }
            break;
        }
        if (exchange_line(fd, line, (size_t) length, child1, child2, &events) == -1) {
            break;
        }
    }

cleanup:
    if (stop_child(child1) == -1) {
        status = EXIT_FAILURE;
    }
    if (stop_child(child2) == -1) {
        status = EXIT_FAILURE;
    }
    if (fd != -1) {
        if (close_file(fd) == -1) {
            status = EXIT_FAILURE;
        }
        if (unlink(filename) == -1) {
            perror("unlink");
            status = EXIT_FAILURE;
        }
    }
    if (fclose(stdin) == EOF) {
        perror("fclose stdin");
        status = EXIT_FAILURE;
    }
    if (fclose(stdout) == EOF) {
        perror("fclose stdout");
        status = EXIT_FAILURE;
    }
    free(line);
    free(default_paths[0]);
    free(default_paths[1]);
    return interrupted ? EXIT_FAILURE : status;
}
