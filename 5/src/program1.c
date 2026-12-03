#include "commands.h"
#include "contracts.h"

#include <stdio.h>

int main(void) {
    const Functions functions = {Pi, translation};
    Command command;

    while (read_command(&command)) {
        if (command.number == 0) {
            fputs("switching is only available in program2\n", stderr);
        } else {
            run_command(command, &functions);
        }
    }
    return ferror(stdin) ? 1 : 0;
}
