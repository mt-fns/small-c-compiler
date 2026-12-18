// Small C built-ins, linked into every program. getInt/getFloat return 0 on bad input.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int getInt(void) {
    int n;
    if (scanf("%d", &n) != 1) {
        return 0;
    }
    return n;
}

float getFloat(void) {
    float f;
    if (scanf("%f", &f) != 1) {
        return 0.0f;
    }
    return f;
}

void putInt(int n) {
    printf("%d", n);
}

void putIntLn(int n) {
    printf("%d\n", n);
}

void putFloat(float f) {
    char buf[64];
    // shortest form that reads back exactly
    int precision;
    for (precision = 1; precision < 9; precision++) {
        snprintf(buf, sizeof buf, "%.*g", precision, f);
        if (strtof(buf, NULL) == f) {
            break;
        }
    }
    snprintf(buf, sizeof buf, "%.*g", precision, f);
    // avoid %g's exponent form (1.5e+03) below 1e9
    char* e = strchr(buf, 'e');
    if (e) {
        int exponent = atoi(e + 1);
        if (exponent >= precision && exponent < 9) {
            snprintf(buf, sizeof buf, "%.*g", exponent + 1, f);
        }
    }
    // 2 -> 2.0
    if (!strpbrk(buf, ".eni")) {
        strcat(buf, ".0");
    }
    fputs(buf, stdout);
}

void putFloatLn(float f) {
    putFloat(f);
    putchar('\n');
}

// b is 0 or 1
void putBool(int b) {
    fputs(b ? "true" : "false", stdout);
}

void putBoolLn(int b) {
    putBool(b);
    putchar('\n');
}

void putString(const char* s) {
    fputs(s, stdout);
}

void putStringLn(const char* s) {
    puts(s);
}

void putLn(void) {
    putchar('\n');
}
