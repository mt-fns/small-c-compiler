// ./build/compiler examples/hello_gcd.c -o hello_gcd && ./hello_gcd

// Small C has no %, so a mod b is a - (a / b) * b
int gcd(int a, int b) {
    if (b == 0)
        return a;
    return gcd(b, a - (a / b) * b);
}

void showGcd(int a, int b) {
    putString("gcd(");
    putInt(a);
    putString(", ");
    putInt(b);
    putString(") = ");
    putIntLn(gcd(a, b));
}

int main() {
    putStringLn("hello world");
    showGcd(48, 18);
    showGcd(1071, 462);
    showGcd(17, 5);
    showGcd(0, 9);
    return 0;
}
