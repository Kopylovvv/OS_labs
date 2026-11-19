#define _POSIX_C_SOURCE 200809L
#include "common.h"

#include <ctype.h>

static void uppercase(Message *message) {
    for (size_t i = 0; i < message->length; ++i) {
        message->data[i] = (char) toupper((unsigned char) message->data[i]);
    }
}

int main(int argc, char **argv) {
    return worker_main(argc, argv, uppercase);
}
