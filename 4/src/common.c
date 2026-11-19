#define _POSIX_C_SOURCE 200809L
#include "common.h"

#include <errno.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

int block_events(sigset_t *events) {
    if (sigemptyset(events) == -1 ||
        sigaddset(events, SIGUSR1) == -1 ||
        sigaddset(events, SIGCHLD) == -1 ||
        sigprocmask(SIG_BLOCK, events, NULL) == -1) {
        perror("block events");
        return -1;
    }
    return 0;
}

Message *map_message(int fd, size_t size) {
    void *address = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (address == MAP_FAILED) {
        perror("mmap");
        return NULL;
    }
    return address;
}

int unmap_message(Message *message, size_t size) {
    if (munmap(message, size) == -1) {
        perror("munmap");
        return -1;
    }
    return 0;
}

int close_file(int fd) {
    if (close(fd) == -1) {
        perror("close");
        return -1;
    }
    return 0;
}

static long parse_number(const char *text, long minimum) {
    char *end;
    errno = 0;
    long value = strtol(text, &end, 10);
    if (errno != 0 || *text == '\0' || *end != '\0' ||
        value < minimum || value > INT_MAX) {
        fprintf(stderr, "invalid descriptor or pid: %s\n", text);
        return -1;
    }
    return value;
}

int worker_main(int argc, char **argv, void (*transform)(Message *)) {
    if (argc != 3) {
        fprintf(stderr, "usage: %s fd next_pid\n", argv[0]);
        return EXIT_FAILURE;
    }
    long descriptor = parse_number(argv[1], 0);
    long next_pid = parse_number(argv[2], 2);
    if (descriptor == -1 || next_pid == -1) {
        return EXIT_FAILURE;
    }
    int fd = (int) descriptor;
    int status = EXIT_FAILURE;
    sigset_t events;
    if (block_events(&events) == -1 ||
        sigaddset(&events, SIGTERM) == -1 ||
        sigaddset(&events, SIGINT) == -1 ||
        sigprocmask(SIG_BLOCK, &events, NULL) == -1) {
        perror("worker signals");
        close_file(fd);
        return status;
    }

    fprintf(stderr, "[worker pid=%ld] started, next=%ld\n", (long) getpid(), next_pid);
    for (;;) {
        int event;
        int error = sigwait(&events, &event);
        if (error != 0) {
            errno = error;
            perror("sigwait");
            break;
        }
        if (event == SIGTERM || event == SIGINT) {
            status = EXIT_SUCCESS;
            break;
        }
        if (event != SIGUSR1) {
            continue;
        }

        struct stat info;
        if (fstat(fd, &info) == -1) {
            perror("fstat");
            break;
        }
        if (info.st_size < (off_t) (sizeof(Message) + 1) ||
            (uintmax_t) info.st_size > SIZE_MAX) {
            fprintf(stderr, "invalid mapped file size\n");
            break;
        }
        size_t size = (size_t) info.st_size;
        Message *message = map_message(fd, size);
        if (message == NULL) {
            break;
        }
        if (message->length > size - sizeof(Message) - 1) {
            fprintf(stderr, "invalid message length\n");
            unmap_message(message, size);
            break;
        }

        transform(message);
        if (unmap_message(message, size) == -1) {
            break;
        }
        if (kill((pid_t) next_pid, SIGUSR1) == -1) {
            perror("notify next process");
            break;
        }
    }
    if (close_file(fd) == -1) {
        status = EXIT_FAILURE;
    }
    fprintf(stderr, "[worker pid=%ld] finished, status=%d\n", (long) getpid(), status);
    return status;
}
