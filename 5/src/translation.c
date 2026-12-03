#include "contracts.h"

#include <limits.h>
#include <stdlib.h>

char *translation(long x) {
    char reversed[sizeof(long) * CHAR_BIT + 1];
    unsigned long value = (unsigned long)x;
    if (x < 0) {
        value = 0UL - value;
    }

    size_t length = 0;
    do {
        reversed[length++] = (char)('0' + value % TRANSLATION_BASE);
        value /= TRANSLATION_BASE;
    } while (value > 0);

    if (x < 0) {
        reversed[length++] = '-';
    }

    char *result = malloc(length + 1);
    if (result == NULL) {
        return NULL;
    }

    for (size_t i = 0; i < length; ++i) {
        result[i] = reversed[length - 1 - i];
    }
    result[length] = '\0';
    return result;
}
