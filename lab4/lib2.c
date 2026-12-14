#include <math.h>
#include "contracts.h"

float sin_integral(float a, float b, float e) {
    float sum = 0;
    for (float x = a; x < b; x += e) {
        sum += (sinf(x) + sinf(x + e)) / 2.0f * e;
    }
    return sum;
}

float cos_derivative(float a, float dx) {
    return (cosf(a + dx) - cosf(a - dx)) / (2.0f * dx);
}
