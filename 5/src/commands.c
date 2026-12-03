#include "commands.h"

#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static bool parse_command(const char *line, Command *command) {
    while (isspace((unsigned char)*line)) {
        ++line;
    }

    char *end;
    errno = 0;
    long number = strtol(line, &end, 10);
    if (end == line || errno == ERANGE || number < 0 || number > 2) {
        return false;
    }

    long argument = 0;
    if (number != 0) {
        if (!isspace((unsigned char)*end)) {
            return false;
        }
        const char *start = end;
        errno = 0;
        argument = strtol(start, &end, 10);
        if (end == start || errno == ERANGE) {
            return false;
        }
        if (number == 1 && (argument <= 0 || argument > INT_MAX)) {
            return false;
        }
    }

    while (isspace((unsigned char)*end)) {
        ++end;
    }
    if (*end != '\0') {
        return false;
    }

    *command = (Command){(int)number, argument};
    return true;
}

bool read_command(Command *command) {
    char line[128];
    while (fgets(line, sizeof(line), stdin) != NULL) {
        if (strchr(line, '\n') == NULL && !feof(stdin)) {
            int ch;
            while ((ch = getchar()) != '\n' && ch != EOF) {
            }
            fputs("invalid command\n", stderr);
        } else if (line[strspn(line, " \t\r\n\v\f")] != '\0') {
            if (parse_command(line, command)) {
                return true;
            }
            fputs("invalid command\n", stderr);
        }
    }
    return false;
}

void run_command(Command command, const Functions *functions) {
    if (command.number == 1) {
        printf("%.8f\n", functions->pi((int)command.argument));
        return;
    }

    char *result = functions->translation(command.argument);
    if (result == NULL) {
        fputs("cannot allocate memory\n", stderr);
        return;
    }
    puts(result);
    free(result);
}
