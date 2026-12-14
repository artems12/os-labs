#include <stdio.h>
#include <dlfcn.h>

typedef float (*func1)(float, float, float);
typedef float (*func2)(float, float);

int main() {
    const char *libs[2] = {"./lib1.so", "./lib2.so"};
    int cur = 0;

    void *lib = dlopen(libs[cur], RTLD_LAZY);
    func1 sin_integral = dlsym(lib, "sin_integral");
    func2 cos_derivative = dlsym(lib, "cos_derivative");

    int cmd;
    while (scanf("%d", &cmd) == 1) {
        if (cmd == 0) {
            dlclose(lib);
            cur = 1 - cur;
            lib = dlopen(libs[cur], RTLD_LAZY);
            sin_integral = dlsym(lib, "sin_integral");
            cos_derivative = dlsym(lib, "cos_derivative");
            printf("Switched to %s\n", libs[cur]);
        } else if (cmd == 1) {
            float a, b, e;
            scanf("%f %f %f", &a, &b, &e);
            printf("%f\n", sin_integral(a, b, e));
        } else if (cmd == 2) {
            float a, dx;
            scanf("%f %f", &a, &dx);
            printf("%f\n", cos_derivative(a, dx));
        }
    }

    dlclose(lib);
    return 0;
}
