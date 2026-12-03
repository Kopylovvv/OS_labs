#include "contracts.h"

#include <math.h>

float Pi(int K) {
    if (K <= 0) {
        return NAN;
    }

    double product = 1.0;
    for (int i = 0; i < K; ++i) {
        double n = 2.0 * (i + 1.0);
        product *= (n / (n - 1.0)) * (n / (n + 1.0));
    }
    return (float)(2.0 * product);
}
