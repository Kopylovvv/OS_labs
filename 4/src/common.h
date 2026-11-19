#ifndef COMMON_H
#define COMMON_H

#include <signal.h>
#include <stddef.h>

typedef struct {
    size_t length;
    char data[];
} Message;

int block_events(sigset_t *events);
Message *map_message(int fd, size_t size);
int unmap_message(Message *message, size_t size);
int close_file(int fd);
int worker_main(int argc, char **argv, void (*transform)(Message *));

#endif
