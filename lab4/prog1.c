#include <stdio.h>
#include "contracts.h"

int main() {
    int cmd;
    while (scanf("%d", &cmd) == 1) {
        if (cmd == 1) {
            float a, b, e;
            scanf("%f %f %f", &a, &b, &e);
            printf("%f\n", sin_integral(a, b, e));
        } else if (cmd == 2) {
            float a, dx;
            scanf("%f %f", &a, &dx);
            printf("%f\n", cos_derivative(a, dx));
        }
    }
    return 0;
}
