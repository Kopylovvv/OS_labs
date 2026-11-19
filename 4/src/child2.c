#define _POSIX_C_SOURCE 200809L
#include "common.h"

static void remove_spaces(Message *message) {
    size_t output = 0;
    for (size_t i = 0; i < message->length; ++i) {
        char symbol = message->data[i];
        if (symbol == ' ' && output > 0 && message->data[output - 1] == ' ') {
            continue;
        }
        message->data[output++] = symbol;
    }
    message->length = output;
    message->data[output] = '\0';
}

int main(int argc, char **argv) {
    return worker_main(argc, argv, remove_spaces);
}
