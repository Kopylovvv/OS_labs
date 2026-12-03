#include "contracts.h"

#include <math.h>

float Pi(int K) {
    if (K <= 0) {
        return NAN;
    }

    double sum = 0.0;
    double sign = 1.0;
    for (int i = 0; i < K; ++i) {
        sum += sign / (2.0 * i + 1.0);
        sign = -sign;
    }
    return (float)(4.0 * sum);
}
