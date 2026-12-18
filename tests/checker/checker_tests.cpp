// Tests for the type checker, written from TYPE_RULES.md.
//
// Each test parses a small Small C program, runs the checker on it, and then
// checks one or both of:
//   - exactly which error codes were reported (e.g. only #7, not #7 and #11)
//   - the decorated AST: expression types, i2f nodes and renamed operators
//
// Run every test:              ./checker_tests
// Run only some sections:      ./checker_tests binary calls
//   (any test whose name contains one of the arguments)

#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <initializer_list>
#include <iostream>
#include <map>
#include <memory>
#include <regex>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

#include "Checker.h"
#include "ErrorReporter.h"
#include "Parser.h"
#include "Scanner.h"
#include "Source.h"
#include "SyntaxError.h"
#include "../common/TreePrinter.h"

#include "ASTs/ASTList.h"
#include "ASTs/CompoundStmt.h"
#include "ASTs/Decl.h"
#include "ASTs/ExprStmt.h"
#include "ASTs/FuncDecl.h"
#include "ASTs/Program.h"
#include "ASTs/Stmt.h"
#include "ASTs/Type.h"

namespace fs = std::filesystem;

namespace {

struct Failure : std::runtime_error {
    using std::runtime_error::runtime_error;
};

// ---------------------------------------------------------------------------
// Running the checker
// ---------------------------------------------------------------------------

// ErrorReporter prints to std::cout; this sends that output to a string instead
// and puts std::cout back however the scope is left (including by an exception).
class CaptureStdout {
    public:
        CaptureStdout() : old{std::cout.rdbuf(buffer.rdbuf())} {}
        ~CaptureStdout() { std::cout.rdbuf(old); }
        std::string text() const { return buffer.str(); }

    private:
        std::ostringstream buffer;
        std::streambuf* old;
};

struct Checked {
    std::unique_ptr<Program> program;
    std::vector<int> codes;  // every "*N:" error code reported, in order
    std::string output;      // everything the reporter printed
};

std::string formatCodes(std::vector<int> codes) {
    std::sort(codes.begin(), codes.end());
    std::string s = "[";
    for (std::size_t i = 0; i < codes.size(); i++) {
        s += (i ? ", #" : "#") + std::to_string(codes[i]);
    }
    return s + "]";
}

std::vector<int> errorCodes(const std::string& output) {
    static const std::regex code{R"(\*(\d+):)"};
    std::vector<int> codes;
    for (auto it = std::sregex_iterator(output.begin(), output.end(), code); it != std::sregex_iterator(); ++it) {
        codes.push_back(std::stoi((*it)[1]));
    }
    return codes;
}

// Parses code, then type checks it. A test whose source doesn't parse is a
// broken test, not a checker failure, so that is reported separately.
Checked check(const std::string& code) {
    fs::path path = fs::temp_directory_path() / ("scc_checker_test_" + std::to_string(getpid()) + ".c");
    std::ofstream(path) << code;

    Checked result;
    ErrorReporter reporter;
    {
        CaptureStdout capture;
        try {
            Source source(path);
            Scanner scanner(source, reporter);
            Parser parser(scanner, reporter);
            result.program = parser.parseTopLevel();
        } catch (const SyntaxError&) {
        }
        fs::remove(path);

        if (!result.program || reporter.getNumErrors() != 0) {
            throw Failure("test source didn't parse (bug in the test):\n        " + code + "\n" + capture.text());
        }

        try {
            Checker checker(reporter);
            checker.check(result.program.get());
        } catch (const std::exception& e) {
            throw Failure("checker threw " + std::string(e.what()) + "\n      source:   " + code +
                          (capture.text().empty() ? "" : "\n      reported: " + capture.text()));
        }
        result.output = capture.text();
    }
    result.codes = errorCodes(result.output);
    return result;
}

// ---------------------------------------------------------------------------
// Building test programs
// ---------------------------------------------------------------------------

// Wraps statements in a valid main, after any global declarations. The final
// "return 0;" keeps #8 (and the optional #30/#31) out of the results.
std::string inMain(const std::string& body, const std::string& globals = "") {
    return globals + (globals.empty() ? "" : " ") + "int main() { " + body + " return 0; }";
}

FuncDecl* findMain(Program* program) {
    for (Decl* d : program->FL->toList()) {
        if (d->isFuncDecl() && d->I->spelling == "main") {
            return static_cast<FuncDecl*>(d);
        }
    }
    throw Failure("no main in the test program");
}

// The expression of the first statement in main, which inMain(expr + ";") puts there.
Expr* firstExprInMain(Program* program) {
    auto* body = dynamic_cast<CompoundStmt*>(findMain(program)->S.get());
    if (!body || body->SL->isEmpty()) {
        throw Failure("main has no statements");
    }
    auto* stmt = dynamic_cast<ExprStmt*>(body->SL->getHead());
    if (!stmt) {
        throw Failure("main's first statement is not an expression statement");
    }
    return stmt->E.get();
}

std::string typeName(const Type* t) {
    return t ? t->toString() : "null (no type set)";
}

// ---------------------------------------------------------------------------
// Assertions
// ---------------------------------------------------------------------------

// The reported codes must match exactly, as a multiset: an extra error is a
// failure too, since the checker must not pile errors on top of each other.
void expectErrors(const std::string& code, std::vector<int> expected) {
    Checked result = check(code);
    std::vector<int> actual = result.codes;
    std::sort(actual.begin(), actual.end());
    std::sort(expected.begin(), expected.end());
    if (actual != expected) {
        throw Failure("source:   " + code + "\n      expected: " + formatCodes(expected) + "\n      actual:   " +
                      formatCodes(actual) + (result.output.empty() ? "" : "\n      reported:\n" + result.output));
    }
}

void expectOk(const std::string& code) {
    expectErrors(code, {});
}

// Shorthand for checking a single expression statement inside main.
void expectExprErrors(const std::string& globals, const std::string& expr, std::vector<int> expected) {
    expectErrors(inMain(expr + ";", globals), std::move(expected));
}

// The expression must check with no errors and get the given type. If a tree
// is given, the decorated expression must print as it (i2f nodes, renamed operators).
void expectExpr(const std::string& globals, const std::string& expr, const std::string& type, const std::string& tree = "") {
    std::string code = inMain(expr + ";", globals);
    Checked result = check(code);
    if (!result.codes.empty()) {
        throw Failure("source:   " + code + "\n      expected no errors, got " + formatCodes(result.codes) + "\n" + result.output);
    }
    Expr* e = firstExprInMain(result.program.get());
    if (typeName(e->type) != type) {
        throw Failure("source:   " + code + "\n      expected type: " + type + "\n      actual type:   " + typeName(e->type));
    }
    if (!tree.empty()) {
        std::string actual = TreePrinter().print(e);
        if (actual != tree) {
            throw Failure("source:   " + code + "\n      expected tree: " + tree + "\n      actual tree:   " + actual);
        }
    }
}

// The program must check with no errors, and its index-th top-level
// declaration must then print as tree.
void expectDecl(const std::string& code, int index, const std::string& tree) {
    Checked result = check(code);
    if (!result.codes.empty()) {
        throw Failure("source:   " + code + "\n      expected no errors, got " + formatCodes(result.codes) + "\n" + result.output);
    }
    std::vector<Decl*> decls = result.program->FL->toList();
    std::string actual = TreePrinter().print(decls.at(index));
    if (actual != tree) {
        throw Failure("source:   " + code + "\n      expected tree: " + tree + "\n      actual tree:   " + actual);
    }
}

std::string var(const std::string& name) {
    return "VarExpr(SimpleVar(" + name + "))";
}

std::string num(const std::string& spelling) {
    return "IntExpr(" + spelling + ")";
}

std::string i2f(const std::string& e) {
    return "UnaryExpr(i2f, " + e + ")";
}

std::string bin(const std::string& e1, const std::string& op, const std::string& e2) {
    return "BinaryExpr(" + e1 + ", " + op + ", " + e2 + ")";
}

// ---------------------------------------------------------------------------
// Test cases, one group per section of TYPE_RULES.md
// ---------------------------------------------------------------------------

struct TestCase {
    std::string name;
    std::function<void()> run;
};

// globals shared by the expression tests
const std::string VARS = "int a; int b; float x; float y; int arr[3]; float farr[3];";
const std::string FUNS =
    "int f(int n) { return n; } "
    "float g(float v) { return v; } "
    "void h(int p[]) { }";

std::vector<TestCase> programCases() {
    return {
        {"program: a valid main", [] {
            expectOk("int main() { return 0; }");
        }},
        {"program: empty program has no main (#0)", [] {
            expectErrors("", {0});
        }},
        {"program: only other functions (#0)", [] {
            expectErrors("void f() {}", {0});
        }},
        {"program: a variable called main is not a main function (#0)", [] {
            expectErrors("int main;", {0});
        }},
        {"program: void main (#1)", [] {
            expectErrors("void main() {}", {1});
        }},
        {"program: float main (#1)", [] {
            expectErrors("float main() { return 1.0; }", {1});
        }},
    };
}

std::vector<TestCase> identificationCases() {
    return {
        {"identification: undeclared variable (#5)", [] {
            expectErrors(inMain("z;"), {5});
        }},
        {"identification: undeclared function (#5)", [] {
            expectErrors(inMain("nope(1);"), {5});
        }},
        {"identification: global redeclared (#2)", [] {
            expectErrors(inMain("", "int a; float a;"), {2});
        }},
        {"identification: local redeclared in the same block (#2)", [] {
            expectErrors(inMain("int a; int a;"), {2});
        }},
        {"identification: a nested block may shadow an outer name", [] {
            expectOk(inMain("float a; { int a; a = 1; }", "int a;"));
        }},
        {"identification: a block's names go out of scope at its end (#5)", [] {
            expectErrors(inMain("{ int t; } t = 1;"), {5});
        }},
        {"identification: parameters are visible in the body", [] {
            expectOk("int f(int n) { return n; } " + inMain(""));
        }},
        {"identification: a function can call itself", [] {
            expectOk("int fact(int n) { if (n < 2) return 1; return n * fact(n - 1); } " + inMain(""));
        }},
        {"identification: built-in functions are always declared", [] {
            expectOk(inMain("putIntLn(getInt()); putFloatLn(getFloat()); putLn();"));
        }},
    };
}

std::vector<TestCase> declarationCases() {
    return {
        {"declarations: scalar and array variables", [] {
            expectOk(inMain("int c; float d[2];", "int a; float b; int arr[3];"));
        }},
        {"declarations: void global (#3)", [] {
            expectErrors(inMain("", "void v;"), {3});
        }},
        {"declarations: void local (#3)", [] {
            expectErrors(inMain("void v;"), {3});
        }},
        {"declarations: void array (#4)", [] {
            expectErrors(inMain("", "void v[3];"), {4});
        }},
        {"declarations: void parameter (#3)", [] {
            expectErrors("void f(void p) {} " + inMain(""), {3});
        }},
        {"declarations: void array parameter (#4)", [] {
            expectErrors("void f(void p[]) {} " + inMain(""), {4});
        }},
        {"declarations: global array without a size (#18)", [] {
            expectErrors(inMain("", "int a[];"), {18});
        }},
        {"declarations: local array without a size (#18)", [] {
            expectErrors(inMain("float a[];"), {18});
        }},
        {"declarations: array parameter without a size is fine", [] {
            expectOk("void f(int p[]) {} " + inMain(""));
        }},
    };
}

std::vector<TestCase> initialiserCases() {
    return {
        {"initialisers: scalar initialisers", [] {
            expectOk(inMain("int c = 1 + 2; float d = 2.5;", "int a = 1; float b = 1.5;"));
        }},
        {"initialisers: int initialiser for a float gets an i2f", [] {
            expectDecl(inMain("", "float v = 1;"), 0, "GlobalVarDecl(float, v, " + i2f(num("1")) + ")");
        }},
        {"initialisers: float initialiser for an int (#6)", [] {
            expectErrors(inMain("", "int v = 1.5;"), {6});
        }},
        {"initialisers: local float initialiser for an int (#6)", [] {
            expectErrors(inMain("int v = 1.5;"), {6});
        }},
        {"initialisers: boolean initialiser (#6)", [] {
            expectErrors(inMain("int v = 1 < 2;"), {6});
        }},
        {"initialisers: array initialiser for a scalar (#14)", [] {
            expectErrors(inMain("", "int v = {1};"), {14});
        }},
        {"initialisers: scalar initialiser for an array (#15)", [] {
            expectErrors(inMain("", "int v[2] = 1;"), {15});
        }},
        {"initialisers: array elements", [] {
            expectOk(inMain("int c[2] = {1, 2};", "int a[3] = {1, 2, 3}; float b[2] = {1.5, 2.5};"));
        }},
        {"initialisers: int elements of a float array get an i2f", [] {
            expectDecl(inMain("", "float v[2] = {1, 2.0};"), 0,
                "GlobalVarDecl(ArrayType(float, " + num("2") + "), v, ArrayInitExpr(ArrayExprList(" + i2f(num("1")) +
                ", ArrayExprList(FloatExpr(2.0), EmptyArrayExprList))))");
        }},
        {"initialisers: float element in an int array (#13)", [] {
            expectErrors(inMain("", "int v[2] = {1, 2.0};"), {13});
        }},
        {"initialisers: #13 once per bad element", [] {
            expectErrors(inMain("", "int v[3] = {1.0, 2, 3.0};"), {13, 13});
        }},
        {"initialisers: too many elements (#16)", [] {
            expectErrors(inMain("", "int v[2] = {1, 2, 3};"), {16});
        }},
        {"initialisers: fewer elements than the size is fine", [] {
            expectOk(inMain("", "int v[5] = {1, 2};"));
        }},
        {"initialisers: an array without a size takes it from the initialiser", [] {
            expectDecl(inMain("", "int v[] = {7, 8};"), 0,
                "GlobalVarDecl(ArrayType(int, " + num("2") + "), v, ArrayInitExpr(ArrayExprList(" + num("7") +
                ", ArrayExprList(" + num("8") + ", EmptyArrayExprList))))");
        }},
        {"initialisers: undeclared name in an initialiser gives only #5", [] {
            expectErrors(inMain("int v = z;"), {5});
        }},
    };
}

std::vector<TestCase> literalCases() {
    return {
        {"literals: int", [] {
            expectExpr("", "42", "int", num("42"));
        }},
        {"literals: float", [] {
            expectExpr("", "3.5", "float", "FloatExpr(3.5)");
        }},
        {"literals: string", [] {
            expectExpr("", "\"hi\"", "string", "StringExpr(hi)");
        }},
    };
}

std::vector<TestCase> variableCases() {
    return {
        {"variables: a scalar has its declared type", [] {
            expectExpr(VARS, "a", "int", var("a"));
            expectExpr(VARS, "x", "float", var("x"));
        }},
        {"variables: locals and parameters", [] {
            expectOk("float k(float p) { float q; q = p; return q; } " + inMain(""));
        }},
        {"variables: array used as a scalar (#11)", [] {
            expectExprErrors(VARS, "arr", {11});
        }},
        {"variables: array in arithmetic (#11)", [] {
            expectExprErrors(VARS, "arr + 1", {11});
        }},
        {"variables: function used as a scalar (#11)", [] {
            expectExprErrors(FUNS, "f", {11});
        }},
        {"variables: function in arithmetic (#11)", [] {
            expectExprErrors(FUNS, "f + 1", {11});
        }},
        {"variables: array as a whole argument is fine", [] {
            expectExpr(VARS + " " + FUNS, "h(arr)", "void");
        }},
        {"variables: array inside an argument expression (#11)", [] {
            expectExprErrors(VARS + " " + FUNS, "h(arr + 1)", {11});
        }},
    };
}

std::vector<TestCase> indexCases() {
    return {
        {"index: int array element", [] {
            expectExpr(VARS, "arr[1]", "int", "ArrayExpr(SimpleVar(arr), " + num("1") + ")");
        }},
        {"index: float array element", [] {
            expectExpr(VARS, "farr[a]", "float", "ArrayExpr(SimpleVar(farr), " + var("a") + ")");
        }},
        {"index: element used as an index", [] {
            expectExpr(VARS, "farr[arr[0]]", "float");
        }},
        {"index: scalar used as an array (#12)", [] {
            expectExprErrors(VARS, "a[0]", {12});
        }},
        {"index: function used as an array (#12)", [] {
            expectExprErrors(FUNS, "f[0]", {12});
        }},
        {"index: float subscript (#17)", [] {
            expectExprErrors(VARS, "arr[1.5]", {17});
        }},
        {"index: boolean subscript (#17)", [] {
            expectExprErrors(VARS, "arr[1 < 2]", {17});
        }},
        {"index: undeclared subscript gives only #5", [] {
            expectExprErrors(VARS, "arr[z]", {5});
        }},
        {"index: undeclared array gives only #5", [] {
            expectExprErrors(VARS, "z[0]", {5});
        }},
    };
}

std::vector<TestCase> unaryCases() {
    return {
        {"unary: minus on an int", [] {
            expectExpr("", "-1", "int", "UnaryExpr(i-, " + num("1") + ")");
        }},
        {"unary: minus on a float", [] {
            expectExpr("", "-1.5", "float", "UnaryExpr(f-, FloatExpr(1.5))");
        }},
        {"unary: plus on a variable", [] {
            expectExpr(VARS, "+a", "int", "UnaryExpr(i+, " + var("a") + ")");
        }},
        {"unary: nested", [] {
            expectExpr("", "- -1", "int", "UnaryExpr(i-, UnaryExpr(i-, " + num("1") + "))");
        }},
        {"unary: not on a boolean", [] {
            expectExpr("", "!(1 < 2)", "boolean", "UnaryExpr(i!, " + bin(num("1"), "i<", num("2")) + ")");
        }},
        {"unary: not on an int (#10)", [] {
            expectExprErrors("", "!1", {10});
        }},
        {"unary: not on a float (#10)", [] {
            expectExprErrors("", "!1.5", {10});
        }},
        {"unary: minus on a boolean (#10)", [] {
            expectExprErrors("", "-(1 < 2)", {10});
        }},
        {"unary: minus on a string (#10)", [] {
            expectExprErrors("", "-\"hi\"", {10});
        }},
        {"unary: undeclared operand gives only #5", [] {
            expectExprErrors("", "-z", {5});
        }},
    };
}

std::vector<TestCase> binaryCases() {
    return {
        {"binary: int arithmetic", [] {
            expectExpr("", "1 + 2", "int", bin(num("1"), "i+", num("2")));
            expectExpr(VARS, "a / b", "int", bin(var("a"), "i/", var("b")));
        }},
        {"binary: float arithmetic", [] {
            expectExpr(VARS, "x - y", "float", bin(var("x"), "f-", var("y")));
        }},
        {"binary: mixed arithmetic converts the int side", [] {
            expectExpr("", "1 + 2.0", "float", bin(i2f(num("1")), "f+", "FloatExpr(2.0)"));
            expectExpr("", "1.0 * 2", "float", bin("FloatExpr(1.0)", "f*", i2f(num("2"))));
        }},
        {"binary: int comparison", [] {
            expectExpr("", "1 < 2", "boolean", bin(num("1"), "i<", num("2")));
            expectExpr("", "1 >= 2", "boolean", bin(num("1"), "i>=", num("2")));
        }},
        {"binary: mixed comparison", [] {
            expectExpr("", "1 <= 2.5", "boolean", bin(i2f(num("1")), "f<=", "FloatExpr(2.5)"));
        }},
        {"binary: equality of numbers", [] {
            expectExpr("", "1 == 2", "boolean", bin(num("1"), "i==", num("2")));
            expectExpr("", "1.5 != 2", "boolean", bin("FloatExpr(1.5)", "f!=", i2f(num("2"))));
        }},
        {"binary: equality of booleans", [] {
            expectExpr("", "(1 < 2) == (3 < 4)", "boolean",
                bin(bin(num("1"), "i<", num("2")), "i==", bin(num("3"), "i<", num("4"))));
        }},
        {"binary: logical operators", [] {
            expectExpr("", "(1 < 2) && (3 < 4)", "boolean",
                bin(bin(num("1"), "i<", num("2")), "i&&", bin(num("3"), "i<", num("4"))));
            expectExpr("", "(1 < 2) || (3 < 4)", "boolean",
                bin(bin(num("1"), "i<", num("2")), "i||", bin(num("3"), "i<", num("4"))));
        }},
        {"binary: && on ints (#9)", [] {
            expectExprErrors("", "1 && 2", {9});
        }},
        {"binary: || with one int (#9)", [] {
            expectExprErrors("", "1 || (1 < 2)", {9});
        }},
        {"binary: arithmetic on a boolean (#9)", [] {
            expectExprErrors("", "(1 < 2) + 1", {9});
        }},
        {"binary: arithmetic on a string (#9)", [] {
            expectExprErrors("", "\"a\" + 1", {9});
        }},
        {"binary: comparing booleans with < (#9)", [] {
            expectExprErrors("", "(1 < 2) < (3 < 4)", {9});
        }},
        {"binary: comparing a boolean with a number (#9)", [] {
            expectExprErrors("", "(1 < 2) == 1", {9});
        }},
        {"binary: arithmetic on void (#9)", [] {
            expectExprErrors("", "putLn() + 1", {9});
        }},
        {"binary: undeclared operand gives only #5", [] {
            expectExprErrors("", "z + 1", {5});
        }},
        {"binary: an error in one operand is not reported again", [] {
            expectExprErrors("", "(1 && 2) + 1", {9});
        }},
    };
}

std::vector<TestCase> assignCases() {
    return {
        {"assign: int to int", [] {
            expectExpr(VARS, "a = 1", "int", "AssignExpr(" + var("a") + ", " + num("1") + ")");
        }},
        {"assign: int to float gets an i2f", [] {
            expectExpr(VARS, "x = 1", "float", "AssignExpr(" + var("x") + ", " + i2f(num("1")) + ")");
        }},
        {"assign: chained", [] {
            expectExpr(VARS, "a = b = 0", "int", "AssignExpr(" + var("a") + ", AssignExpr(" + var("b") + ", " + num("0") + "))");
        }},
        {"assign: to an array element", [] {
            expectExpr(VARS, "farr[0] = 1", "float", "AssignExpr(ArrayExpr(SimpleVar(farr), " + num("0") + "), " + i2f(num("1")) + ")");
        }},
        {"assign: float to int (#6)", [] {
            expectExprErrors(VARS, "a = 1.5", {6});
        }},
        {"assign: boolean to int (#6)", [] {
            expectExprErrors(VARS, "a = 1 < 2", {6});
        }},
        {"assign: string to int (#6)", [] {
            expectExprErrors(VARS, "a = \"hi\"", {6});
        }},
        {"assign: float to an int array element (#6)", [] {
            expectExprErrors(VARS, "arr[0] = 1.5", {6});
        }},
        {"assign: to a literal (#7)", [] {
            expectExprErrors("", "1 = 2", {7});
        }},
        {"assign: to an expression (#7)", [] {
            expectExprErrors(VARS, "a + b = 1", {7});
        }},
        {"assign: to a whole array gives only #7", [] {
            expectExprErrors(VARS, "arr = 1", {7});
        }},
        {"assign: to a function gives only #7", [] {
            expectExprErrors(FUNS, "f = 1", {7});
        }},
        {"assign: the right side is still checked after #7", [] {
            expectExprErrors("", "1 = z", {7, 5});
        }},
        {"assign: undeclared left side gives only #5", [] {
            expectExprErrors("", "z = 1", {5});
        }},
        {"assign: undeclared right side gives only #5", [] {
            expectExprErrors(VARS, "a = z", {5});
        }},
    };
}

std::vector<TestCase> callCases() {
    return {
        {"calls: matching arguments", [] {
            expectExpr(FUNS, "f(1)", "int", "CallExpr(f, ArgList(Arg(" + num("1") + "), EmptyArgList))");
        }},
        {"calls: int argument for a float parameter gets an i2f", [] {
            expectExpr(FUNS, "g(1)", "float", "CallExpr(g, ArgList(Arg(" + i2f(num("1")) + "), EmptyArgList))");
        }},
        {"calls: no arguments", [] {
            expectExpr("", "getInt()", "int", "CallExpr(getInt, EmptyArgList)");
        }},
        {"calls: array argument for an array parameter", [] {
            expectExpr(VARS + " " + FUNS, "h(arr)", "void");
        }},
        {"calls: scalar called as a function (#19)", [] {
            expectExprErrors(VARS, "a(1)", {19});
        }},
        {"calls: array called as a function (#19)", [] {
            expectExprErrors(VARS, "arr(1)", {19});
        }},
        {"calls: too many arguments (#25)", [] {
            expectExprErrors(FUNS, "f(1, 2)", {25});
        }},
        {"calls: too few arguments (#26)", [] {
            expectExprErrors(FUNS, "f()", {26});
        }},
        {"calls: float for an int parameter (#27)", [] {
            expectExprErrors(FUNS, "f(1.5)", {27});
        }},
        {"calls: boolean for an int parameter (#27)", [] {
            expectExprErrors(FUNS, "f(1 < 2)", {27});
        }},
        {"calls: array for a scalar parameter (#27)", [] {
            expectExprErrors(VARS + " " + FUNS, "f(arr)", {27});
        }},
        {"calls: scalar for an array parameter (#27)", [] {
            expectExprErrors(VARS + " " + FUNS, "h(a)", {27});
        }},
        {"calls: int[] never fits float[] (#27)", [] {
            expectExprErrors(VARS + " void k(float p[]) { }", "k(arr)", {27});
        }},
        {"calls: float[] never fits int[] (#27)", [] {
            expectExprErrors(VARS + " " + FUNS, "h(farr)", {27});
        }},
        {"calls: undeclared argument gives only #5", [] {
            expectExprErrors(FUNS, "f(z)", {5});
        }},
        {"calls: arguments of an undeclared function are still checked", [] {
            expectExprErrors("", "nope(z)", {5, 5});
        }},
        {"calls: leftover arguments are still checked", [] {
            expectExprErrors(FUNS, "f(1, z)", {25, 5});
        }},
    };
}

std::vector<TestCase> builtinCases() {
    return {
        {"built-ins: every built-in with a correct argument", [] {
            expectOk(inMain("putInt(1); putIntLn(1); putFloat(1.5); putFloatLn(1.5); "
                            "putBool(1 < 2); putBoolLn(1 < 2); putString(\"s\"); putStringLn(\"s\"); putLn();"));
        }},
        {"built-ins: getInt and getFloat return their types", [] {
            expectExpr("", "getInt()", "int");
            expectExpr("", "getFloat()", "float");
        }},
        {"built-ins: an int for putFloat gets an i2f", [] {
            expectExpr("", "putFloat(1)", "void", "CallExpr(putFloat, ArgList(Arg(" + i2f(num("1")) + "), EmptyArgList))");
        }},
        {"built-ins: a float for putInt (#27)", [] {
            expectExprErrors("", "putInt(1.5)", {27});
        }},
        {"built-ins: a string for putInt (#27)", [] {
            expectExprErrors("", "putInt(\"hi\")", {27});
        }},
        {"built-ins: an int for putBool (#27)", [] {
            expectExprErrors("", "putBool(1)", {27});
        }},
        {"built-ins: getFloat's result for putInt (#27)", [] {
            expectExprErrors("", "putInt(getFloat())", {27});
        }},
        {"built-ins: getInt takes no arguments (#25)", [] {
            expectExprErrors("", "getInt(1)", {25});
        }},
    };
}

std::vector<TestCase> statementCases() {
    return {
        {"statements: if and else with a boolean condition", [] {
            expectOk(inMain("if (1 < 2) putLn(); else putLn();"));
        }},
        {"statements: if with an int condition (#20)", [] {
            expectErrors(inMain("if (1) putLn();"), {20});
        }},
        {"statements: if with a float condition (#20)", [] {
            expectErrors(inMain("if (1.5) putLn();"), {20});
        }},
        {"statements: errors inside an if body are found", [] {
            expectErrors(inMain("if (1 < 2) z; else 1 && 2;"), {5, 9});
        }},
        {"statements: while with a boolean condition", [] {
            expectOk(inMain("while (1 < 2) putLn();"));
        }},
        {"statements: while with an int condition (#22)", [] {
            expectErrors(inMain("while (1) putLn();"), {22});
        }},
        {"statements: for with every part", [] {
            expectOk(inMain("int i; for (i = 0; i < 10; i = i + 1) putInt(i);"));
        }},
        {"statements: for with no parts", [] {
            expectOk(inMain("for (;;) break;"));
        }},
        {"statements: for's first and third parts can be any type", [] {
            expectOk(inMain("for (1.5; 1 < 2; \"s\") break;"));
        }},
        {"statements: for with an int condition (#21)", [] {
            expectErrors(inMain("for (; 1; ) break;"), {21});
        }},
        {"statements: undeclared conditions give only #5", [] {
            expectErrors(inMain("if (z) putLn(); while (z) putLn(); for (; z; ) break;"), {5, 5, 5});
        }},
        {"statements: break and continue inside loops", [] {
            expectOk(inMain("while (1 < 2) { if (1 < 2) break; continue; } for (;;) { while (1 < 2) break; continue; }"));
        }},
        {"statements: break outside a loop (#23)", [] {
            expectErrors(inMain("break;"), {23});
        }},
        {"statements: continue outside a loop (#24)", [] {
            expectErrors(inMain("continue;"), {24});
        }},
        {"statements: break in an if outside a loop (#23)", [] {
            expectErrors(inMain("if (1 < 2) break;"), {23});
        }},
        {"statements: break after a loop has ended (#23)", [] {
            expectErrors(inMain("while (1 < 2) {} break;"), {23});
        }},
        {"statements: nested block", [] {
            expectOk(inMain("{ int t; t = 1; { t = 2; } }"));
        }},
    };
}

std::vector<TestCase> returnCases() {
    return {
        {"return: void function with return;", [] {
            expectOk("void k() { return; } " + inMain(""));
        }},
        {"return: void function returning a value (#8)", [] {
            expectErrors("void k() { return 1; } " + inMain(""), {8});
        }},
        {"return: int function with return; (#8)", [] {
            expectErrors("int k() { return; } " + inMain(""), {8});
        }},
        {"return: float returned from an int function (#8)", [] {
            expectErrors("int k() { return 1.5; } " + inMain(""), {8});
        }},
        {"return: boolean returned from an int function (#8)", [] {
            expectErrors("int k() { return 1 < 2; } " + inMain(""), {8});
        }},
        {"return: int returned from a float function gets an i2f", [] {
            expectDecl("float k() { return 1; } " + inMain(""), 0,
                "FuncDecl(float, k, EmptyParaList, CompoundStmt(EmptyDeclList, StmtList(ReturnStmt(" + i2f(num("1")) +
                "), EmptyStmtList)))");
        }},
        {"return: inside a nested block (#8)", [] {
            expectErrors("int k() { if (1 < 2) { return 1.5; } return 1; } " + inMain(""), {8});
        }},
        {"return: a statement after a return is not reached (#30)", [] {
            expectErrors("int k() { return 1; putLn(); } " + inMain(""), {30});
        }},
        {"return: a return at the end of a block is fine", [] {
            expectOk("int k(int n) { if (n < 0) { putLn(); return 0; } return n; } " + inMain(""));
        }},
        {"return: undeclared value gives only #5", [] {
            expectErrors("int k() { return z; } " + inMain(""), {5});
        }},
    };
}

std::vector<TestCase> allCases() {
    std::vector<TestCase> cases;
    for (auto group : {programCases, identificationCases, declarationCases, initialiserCases, literalCases,
                       variableCases, indexCases, unaryCases, binaryCases, assignCases, callCases,
                       builtinCases, statementCases, returnCases}) {
        std::vector<TestCase> more = group();
        cases.insert(cases.end(), more.begin(), more.end());
    }
    return cases;
}

// ---------------------------------------------------------------------------
// Runner
// ---------------------------------------------------------------------------

// Each test runs in its own process, so one that crashes or throws (for example
// a visitor that still returns nullptr) only fails itself.
bool runIsolated(const TestCase& test) {
    std::cout << std::flush;
    pid_t pid = fork();
    if (pid == 0) {
        std::freopen("/dev/null", "w", stdout);
        try {
            test.run();
            std::_Exit(0);
        } catch (const std::exception& e) {
            std::cerr << "FAIL  " << test.name << "\n      " << e.what() << '\n';
        }
        std::_Exit(1);
    }
    int status = 0;
    waitpid(pid, &status, 0);
    if (WIFSIGNALED(status)) {
        std::cerr << "FAIL  " << test.name << "\n      crashed (signal " << WTERMSIG(status) << ")\n";
    }
    return WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

bool selected(const std::string& name, const std::vector<std::string>& filters) {
    if (filters.empty()) {
        return true;
    }
    return std::any_of(filters.begin(), filters.end(), [&](const std::string& f) { return name.find(f) != std::string::npos; });
}

}  // namespace

int main(int argc, char* argv[]) {
    std::vector<std::string> filters(argv + 1, argv + argc);

    struct Tally {
        int passed = 0;
        int total = 0;
    };
    std::vector<std::string> sectionOrder;
    std::map<std::string, Tally> sections;

    int passed = 0;
    int total = 0;
    for (const TestCase& test : allCases()) {
        if (!selected(test.name, filters)) {
            continue;
        }
        std::string section = test.name.substr(0, test.name.find(':'));
        if (!sections.count(section)) {
            sectionOrder.push_back(section);
        }
        total++;
        sections[section].total++;
        if (runIsolated(test)) {
            std::cout << "PASS  " << test.name << std::endl;
            passed++;
            sections[section].passed++;
        }
    }

    std::cout << "\nBy section:\n";
    for (const std::string& section : sectionOrder) {
        const Tally& t = sections[section];
        std::cout << "  " << section << ": " << t.passed << "/" << t.total << '\n';
    }
    std::cout << '\n' << passed << " passed, " << total - passed << " failed\n";
    return passed == total ? 0 : 1;
}
