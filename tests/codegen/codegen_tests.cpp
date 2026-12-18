// End-to-end: compile, build with clang, run, compare output and exit code.
// ./codegen_tests [name filters...]; SCC_KEEP=1 keeps the build files.

#include <sys/wait.h>
#include <unistd.h>

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

#include "Checker.h"
#include "Emitter.h"
#include "ErrorReporter.h"
#include "Parser.h"
#include "Scanner.h"
#include "Source.h"
#include "SyntaxError.h"

#include "ASTs/Program.h"

namespace fs = std::filesystem;

namespace {

struct Failure : std::runtime_error {
    using std::runtime_error::runtime_error;
};

fs::path workDir;

std::string readFile(const fs::path& path) {
    std::ifstream in(path);
    std::stringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

class CaptureStdout {
    public:
        CaptureStdout() : old{std::cout.rdbuf(buffer.rdbuf())} {}
        ~CaptureStdout() { std::cout.rdbuf(old); }
        std::string text() const { return buffer.str(); }

    private:
        std::ostringstream buffer;
        std::streambuf* old;
};

std::string compileToIR(const std::string& code) {
    fs::path path = workDir / "prog.c";
    std::ofstream(path) << code;

    ErrorReporter reporter;
    CaptureStdout capture;
    std::unique_ptr<Program> program;
    try {
        Source source(path);
        Scanner scanner(source, reporter);
        Parser parser(scanner, reporter);
        program = parser.parseTopLevel();
    } catch (const SyntaxError&) {
    }
    if (!program || reporter.getNumErrors() != 0) {
        throw Failure("test source didn't parse (bug in the test):\n" + capture.text());
    }
    Checker(reporter).check(program.get());
    if (reporter.getNumErrors() != 0) {
        throw Failure("test source didn't type check (bug in the test):\n" + capture.text());
    }
    return Emitter().emit(program.get());
}

int run(const std::string& command) {
    int status = std::system(command.c_str());
    return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

struct Result {
    std::string output;
    int exitCode;
};

Result compileAndRun(const std::string& code, const std::string& input) {
    std::string ir = compileToIR(code);
    std::ofstream(workDir / "prog.ll") << ir;
    std::ofstream(workDir / "input.txt") << input;

    std::string dir = workDir.string();
    if (run("clang -Wno-override-module " + dir + "/prog.ll " + dir + "/runtime.o -o " + dir + "/prog 2> " + dir +
            "/clang.txt") != 0) {
        throw Failure("clang rejected the IR:\n" + readFile(workDir / "clang.txt") + "\n--- IR ---\n" + ir);
    }
    int exitCode = run("timeout 5 " + dir + "/prog < " + dir + "/input.txt > " + dir + "/out.txt");
    return {readFile(workDir / "out.txt"), exitCode};
}

std::string show(const std::string& s) {
    std::string out;
    for (char c : s) {
        out += c == '\n' ? std::string("\\n") : std::string(1, c);
    }
    return "\"" + out + "\"";
}

void expectRun(const std::string& code, const std::string& output, int exitCode = 0, const std::string& input = "") {
    Result r = compileAndRun(code, input);
    if (r.output != output || r.exitCode != exitCode) {
        throw Failure("source:   " + code + "\n      expected: " + show(output) + ", exit " + std::to_string(exitCode) +
                      "\n      actual:   " + show(r.output) + ", exit " + std::to_string(r.exitCode));
    }
}

// body runs inside main
void expectOutput(const std::string& body, const std::string& output, const std::string& globals = "",
                  const std::string& input = "") {
    expectRun(globals + " int main() { " + body + " return 0; }", output, 0, input);
}

struct TestCase {
    std::string name;
    std::function<void()> run;
};

std::vector<TestCase> cases() {
    return {
        {"basics: main's return value is the exit code", [] {
            expectRun("int main() { return 7; }", "", 7);
        }},
        {"basics: print an int", [] {
            expectOutput("putIntLn(42); putInt(-3); putLn();", "42\n-3\n");
        }},
        {"basics: code after a break never runs", [] {
            // #30 forbids code after return, not after break
            expectRun("int main() { while (1 < 2) { break; putIntLn(2); } return 1; }", "", 1);
        }},

        {"ints: precedence and parentheses", [] {
            expectOutput("putIntLn(1 + 2 * 3); putIntLn((1 + 2) * 3); putIntLn(10 - 4 - 3);", "7\n9\n3\n");
        }},
        {"ints: division truncates toward zero", [] {
            expectOutput("putIntLn(7 / 2); putIntLn(-7 / 2);", "3\n-3\n");
        }},
        {"ints: unary minus and plus", [] {
            expectOutput("int a = 5; putIntLn(-a); putIntLn(+a); putIntLn(- -a);", "-5\n5\n5\n");
        }},

        {"floats: printing", [] {
            expectOutput("putFloatLn(1.5); putFloatLn(2.0); putFloatLn(0.1); putFloatLn(.25);", "1.5\n2.0\n0.1\n0.25\n");
        }},
        {"floats: whole numbers print in full, not as exponents", [] {
            expectOutput("putFloatLn(10.0); putFloatLn(100.0); putFloatLn(1500.0); putFloatLn(-120.0); "
                         "putFloatLn(0.001); putFloatLn(100000000.0); putFloatLn(100000000000000000000.0);",
                         "10.0\n100.0\n1500.0\n-120.0\n0.001\n100000000.0\n1e+20\n");
        }},
        {"floats: arithmetic", [] {
            expectOutput("putFloatLn(1.5 * 4.0); putFloatLn(1.0 / 4.0); putFloatLn(-2.5);", "6.0\n0.25\n-2.5\n");
        }},
        {"floats: an int mixed with a float is converted", [] {
            expectOutput("int i = 3; float f = i; putFloatLn(f); putFloatLn(1 + 2.5); putFloatLn(i / 2.0);",
                         "3.0\n3.5\n1.5\n");
        }},
        {"floats: an int passed for a float parameter", [] {
            expectOutput("putFloatLn(7);", "7.0\n");
        }},

        {"booleans: int comparisons", [] {
            expectOutput("putBoolLn(1 < 2); putBoolLn(2 <= 1); putBoolLn(3 == 3); putBoolLn(3 != 3); "
                         "putBoolLn(5 > 4); putBoolLn(4 >= 5);",
                         "true\nfalse\ntrue\nfalse\ntrue\nfalse\n");
        }},
        {"booleans: float and mixed comparisons", [] {
            expectOutput("putBoolLn(1.5 < 2); putBoolLn(2.0 == 2); putBoolLn(0.1 > 0.2);", "true\ntrue\nfalse\n");
        }},
        {"booleans: not and equality of booleans", [] {
            expectOutput("putBoolLn(!(1 < 2)); putBoolLn((1 < 2) == (3 < 4)); putBoolLn((1 < 2) != (3 < 4));",
                         "false\ntrue\nfalse\n");
        }},
        {"booleans: && and ||", [] {
            expectOutput("putBool(1 < 2 && 2 < 3); putBool(1 < 2 && 3 < 2); putBool(2 < 1 || 2 < 3); "
                         "putBool(2 < 1 || 3 < 2); putLn();",
                         "truefalsetruefalse\n");
        }},
        {"booleans: && and || short-circuit", [] {
            expectOutput("if (1 > 2 && side() > 0) putLn(); if (1 < 2 || side() > 0) putIntLn(0);", "0\n",
                         "int side() { putStringLn(\"called\"); return 1; }");
        }},
        {"booleans: nested && and ||", [] {
            expectOutput("int i; for (i = 0; i < 4; i = i + 1) putBool((i < 2 && i > 0) || (i > 2 && side(i) > 0)); "
                         "putLn();",
                         "falsetruefalse[3]false\n",
                         "int side(int i) { putString(\"[\"); putInt(i); putString(\"]\"); return 0; }");
        }},
        {"booleans: right side runs when needed", [] {
            expectOutput("if (1 < 2 && side() > 0) putIntLn(0);", "called\n0\n",
                         "int side() { putStringLn(\"called\"); return 1; }");
        }},

        {"variables: locals start at zero", [] {
            expectOutput("int a; float b; putIntLn(a); putFloatLn(b);", "0\n0.0\n");
        }},
        {"variables: chained assignment", [] {
            expectOutput("int a; int b; a = b = 5; putIntLn(a + b);", "10\n");
        }},
        {"variables: an inner block's variable shadows an outer one", [] {
            expectOutput("int a = 1; { int a = 2; putIntLn(a); } putIntLn(a);", "2\n1\n");
        }},
        {"variables: an assignment's value is the stored value", [] {
            expectOutput("float f; putFloatLn(f = 3);", "3.0\n");
        }},

        {"globals: start at zero", [] {
            expectOutput("putIntLn(g); putFloatLn(h);", "0\n0.0\n", "int g; float h;");
        }},
        {"globals: initialisers run in order before main", [] {
            expectOutput("putIntLn(a); putIntLn(b);", "3\n4\n", "int a = 3; int b = a + 1;");
        }},
        {"globals: an initialiser may call a function", [] {
            expectOutput("putIntLn(n * 2);", "42\n", "int n = getInt();", "21");
        }},
        {"globals: shared between functions", [] {
            expectOutput("bump(); bump(); putIntLn(count);", "2\n", "int count; void bump() { count = count + 1; }");
        }},

        {"arrays: local array with an initialiser", [] {
            expectOutput("int a[3] = {10, 20, 30}; putIntLn(a[0] + a[1] + a[2]);", "60\n");
        }},
        {"arrays: missing elements are zero", [] {
            expectOutput("int a[4] = {1, 2}; float b[2]; putIntLn(a[2]); putIntLn(a[3]); putFloatLn(b[1]);",
                         "0\n0\n0.0\n");
        }},
        {"arrays: size taken from the initialiser", [] {
            expectOutput("int a[] = {7, 8, 9}; putIntLn(a[2]);", "9\n");
        }},
        {"arrays: int elements of a float array", [] {
            expectOutput("float a[2] = {1, 2.5}; putFloatLn(a[0] + a[1]);", "3.5\n");
        }},
        {"arrays: assign and read in a loop", [] {
            expectOutput("int a[5]; int i; int s = 0; for (i = 0; i < 5; i = i + 1) a[i] = i * i; "
                         "for (i = 0; i < 5; i = i + 1) s = s + a[i]; putIntLn(s);",
                         "30\n");
        }},
        {"arrays: an element as an index", [] {
            expectOutput("int idx[2] = {1, 0}; int v[2] = {5, 6}; putIntLn(v[idx[0]]);", "6\n");
        }},
        {"arrays: global array with an initialiser", [] {
            expectOutput("putIntLn(g[1]); g[1] = 9; putIntLn(g[1]);", "2\n9\n", "int g[3] = {1, 2, 3};");
        }},
        {"arrays: passed by reference", [] {
            expectOutput("int a[3]; fill(a, 3); putIntLn(a[0] + a[1] + a[2]); putFloatLn(sum(fs, 2));", "3\n1.5\n",
                         "float fs[2] = {1, 0.5}; "
                         "void fill(int x[], int n) { int i; for (i = 0; i < n; i = i + 1) x[i] = 1; } "
                         "float sum(float x[], int n) { return x[0] + x[n - 1]; }");
        }},
        {"arrays: a local array is reset each time its declaration runs", [] {
            expectOutput("int i; for (i = 0; i < 3; i = i + 1) { int a[2]; putInt(a[0]); a[0] = 5; } putLn();",
                         "000\n");
        }},

        {"control: if and else", [] {
            expectOutput("if (1 < 2) putIntLn(1); else putIntLn(2); if (2 < 1) putIntLn(3); else putIntLn(4); "
                         "if (2 < 1) putIntLn(5);",
                         "1\n4\n");
        }},
        {"control: else binds to the nearest if", [] {
            expectOutput("if (1 < 2) if (2 < 1) putIntLn(1); else putIntLn(2);", "2\n");
        }},
        {"control: while", [] {
            expectOutput("int i = 0; while (i < 3) { putInt(i); i = i + 1; } putLn();", "012\n");
        }},
        {"control: for with continue runs the update", [] {
            expectOutput("int i; for (i = 0; i < 5; i = i + 1) { if (i == 2) continue; putInt(i); } putLn();",
                         "0134\n");
        }},
        {"control: break leaves only the inner loop", [] {
            expectOutput("int i; int j; for (i = 0; i < 2; i = i + 1) { j = 0; while (1 < 2) { if (j == 2) break; "
                         "putInt(j); j = j + 1; } } putLn();",
                         "0101\n");
        }},
        {"control: for (;;) with break", [] {
            expectOutput("int n = 0; for (;;) { n = n + 1; if (n == 4) break; } putIntLn(n);", "4\n");
        }},
        {"control: continue in a while", [] {
            expectOutput("int i = 0; while (i < 4) { i = i + 1; if (i == 2) continue; putInt(i); } putLn();", "134\n");
        }},
        {"control: return inside a loop", [] {
            expectOutput("putIntLn(first());", "3\n",
                         "int first() { int i; for (i = 0; i < 10; i = i + 1) if (i * i > 5) return i; return -1; }");
        }},

        {"functions: recursion", [] {
            expectOutput("putIntLn(fact(5)); putIntLn(fib(10));", "120\n55\n",
                         "int fact(int n) { if (n < 2) return 1; return n * fact(n - 1); } "
                         "int fib(int n) { if (n < 2) return n; return fib(n - 1) + fib(n - 2); }");
        }},
        {"functions: scalars are passed by value", [] {
            expectOutput("int a = 1; change(a); putIntLn(a);", "1\n", "void change(int x) { x = 99; }");
        }},
        {"functions: an int returned from a float function", [] {
            expectOutput("putFloatLn(half(3) + three());", "4.5\n",
                         "float half(int n) { return n / 2.0; } float three() { return 3; }");
        }},
        {"functions: void function with and without return", [] {
            expectOutput("a(); b(); putLn();", "ab\n",
                         "void a() { putString(\"a\"); return; } void b() { putString(\"b\"); }");
        }},
        {"functions: falling off the end returns 0", [] {
            expectOutput("putIntLn(f()); putFloatLn(g());", "0\n0.0\n",
                         "int f() { if (1 > 2) return 5; } float g() { }");
        }},
        {"functions: names that are also C library names", [] {
            expectOutput("putIntLn(printf(2)); putIntLn(puts + init);", "4\n3\n",
                         "int puts = 1; int init = 2; int printf(int n) { return n * 2; }");
        }},
        {"functions: main may have parameters, which get 0", [] {
            expectRun("int main(int n, float a[]) { return n + 5; }", "", 5);
        }},
        {"functions: main can call itself", [] {
            expectRun("int depth; int main() { depth = depth + 1; if (depth < 3) return main(); return depth; }", "", 3);
        }},

        {"strings: print", [] {
            expectOutput("putStringLn(\"hello, world\"); putString(\"no newline\"); putLn();", "hello, world\nno newline\n");
        }},
        {"strings: escapes", [] {
            expectOutput("putStringLn(\"a\\tb\"); putString(\"say \\\"hi\\\"\\n\"); putStringLn(\"back\\\\slash\");",
                         "a\tb\nsay \"hi\"\nback\\slash\n");
        }},
        {"strings: empty", [] {
            expectOutput("putStringLn(\"\");", "\n");
        }},

        {"input: getInt", [] {
            expectOutput("int a = getInt(); int b = getInt(); putIntLn(a + b);", "5\n", "", "2 3");
        }},
        {"input: getFloat", [] {
            expectOutput("float f = getFloat(); putFloatLn(f * 2);", "3.0\n", "", "1.5");
        }},
        {"input: no number gives 0", [] {
            expectOutput("putIntLn(getInt());", "0\n", "", "abc");
        }},
    };
}

}

int main(int argc, char* argv[]) {
    workDir = fs::temp_directory_path() / ("scc_codegen_test_" + std::to_string(getpid()));
    fs::create_directories(workDir);
    if (run("clang -c " + std::string(SCC_RUNTIME) + " -o " + workDir.string() + "/runtime.o") != 0) {
        std::cerr << "could not compile " << SCC_RUNTIME << " with clang\n";
        return 1;
    }

    int passed = 0, failed = 0;
    for (const TestCase& test : cases()) {
        bool selected = argc < 2;
        for (int i = 1; i < argc; i++) {
            selected = selected || test.name.find(argv[i]) != std::string::npos;
        }
        if (!selected) {
            continue;
        }
        try {
            test.run();
            std::cout << "PASS  " << test.name << '\n';
            passed++;
        } catch (const std::exception& e) {
            std::cout << "FAIL  " << test.name << "\n      " << e.what() << '\n';
            failed++;
        }
    }

    std::cout << '\n' << passed << " passed, " << failed << " failed\n";
    if (!std::getenv("SCC_KEEP")) {
        fs::remove_all(workDir);
    } else {
        std::cout << "files kept in " << workDir << '\n';
    }
    return failed == 0 ? 0 : 1;
}
