#include "commands.h"

#include <dlfcn.h>
#include <stdio.h>

static void *load_library(const char *path, Functions *functions) {
    void *handle = dlopen(path, RTLD_NOW | RTLD_LOCAL);
    if (handle == NULL) {
        fprintf(stderr, "%s\n", dlerror());
        return NULL;
    }

    PiFunction pi = (PiFunction)dlsym(handle, "Pi");
    TranslationFunction translation = (TranslationFunction)dlsym(handle, "translation");
    if (pi == NULL || translation == NULL) {
        fprintf(stderr, "%s: missing Pi or translation\n", path);
        dlclose(handle);
        return NULL;
    }

    *functions = (Functions){pi, translation};
    return handle;
}

int main(void) {
    const char *paths[] = {"./" VARIANT1_NAME, "./" VARIANT2_NAME};
    int active = 0;
    Functions functions;
    void *handle = load_library(paths[active], &functions);
    if (handle == NULL) {
        return 1;
    }

    Command command;
    while (read_command(&command)) {
        if (command.number == 0) {
            int next = 1 - active;
            void *next_handle = load_library(paths[next], &functions);
            if (next_handle != NULL) {
                dlclose(handle);
                handle = next_handle;
                active = next;
            }
        } else {
            run_command(command, &functions);
        }
    }

    dlclose(handle);
    return ferror(stdin) ? 1 : 0;
}
