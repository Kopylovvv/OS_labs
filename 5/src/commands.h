#ifndef COMMANDS_H
#define COMMANDS_H

#include <stdbool.h>

typedef float (*PiFunction)(int);
typedef char *(*TranslationFunction)(long);

typedef struct {
    PiFunction pi;
    TranslationFunction translation;
} Functions;

typedef struct {
    int number;
    long argument;
} Command;

bool read_command(Command *command);
void run_command(Command command, const Functions *functions);

#endif
