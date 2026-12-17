#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <any>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <initializer_list>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#include "ErrorReporter.h"
#include "Parser.h"
#include "Scanner.h"
#include "Source.h"
#include "SyntaxError.h"
#include "../common/TreePrinter.h"

#include "ASTs/Arg.h"
#include "ASTs/ArgList.h"
#include "ASTs/ArrayExpr.h"
#include "ASTs/ArrayExprList.h"
#include "ASTs/ArrayInitExpr.h"
#include "ASTs/ArrayType.h"
#include "ASTs/AssignExpr.h"
#include "ASTs/BinaryExpr.h"
#include "ASTs/BooleanExpr.h"
#include "ASTs/BooleanLiteral.h"
#include "ASTs/CallExpr.h"
#include "ASTs/CompoundStmt.h"
#include "ASTs/DeclList.h"
#include "ASTs/ExprStmt.h"
#include "ASTs/FloatExpr.h"
#include "ASTs/FloatLiteral.h"
#include "ASTs/ForStmt.h"
#include "ASTs/FuncDecl.h"
#include "ASTs/GlobalVarDecl.h"
#include "ASTs/Ident.h"
#include "ASTs/IfStmt.h"
#include "ASTs/IntExpr.h"
#include "ASTs/IntLiteral.h"
#include "ASTs/LocalVarDecl.h"
#include "ASTs/Operator.h"
#include "ASTs/ParaDecl.h"
#include "ASTs/ParaList.h"
#include "ASTs/Program.h"
#include "ASTs/ReturnStmt.h"
#include "ASTs/SimpleVar.h"
#include "ASTs/StmtList.h"
#include "ASTs/StringExpr.h"
#include "ASTs/StringLiteral.h"
#include "ASTs/UnaryExpr.h"
#include "ASTs/VarExpr.h"
#include "ASTs/Visitor.h"
#include "ASTs/WhileStmt.h"

namespace fs = std::filesystem;
using namespace std::string_literals;

namespace {

struct Failure : std::runtime_error {
    using std::runtime_error::runtime_error;
};

std::unique_ptr<Program> parseFile(const fs::path& path, ErrorReporter& reporter) {
    Source source(path);
    Scanner scanner(source, reporter);
    Parser parser(scanner, reporter);
    return parser.parseTopLevel();
}

std::unique_ptr<Program> parseSource(const std::string& code, ErrorReporter& reporter) {
    fs::path path = fs::temp_directory_path() / ("scc_parser_test_" + std::to_string(getpid()) + ".c");
    std::ofstream(path) << code;
    std::unique_ptr<Program> program;
    try {
        program = parseFile(path, reporter);
    } catch (...) {
        fs::remove(path);
        throw;
    }
    fs::remove(path);
    return program;
}

void expectProgram(const std::string& code, const std::string& expected) {
    ErrorReporter reporter;
    std::unique_ptr<Program> program = parseSource(code, reporter);
    if (reporter.getNumErrors() != 0) {
        throw Failure("errors were reported for:\n        " + code);
    }
    std::string actual = TreePrinter().print(program.get());
    if (actual != expected) {
        throw Failure("source:   " + code + "\n      expected: " + expected + "\n      actual:   " + actual);
    }
}

std::string inFunction(const std::string& stmt) {
    return "Program(DeclList(FuncDecl(void, f, EmptyParaList, CompoundStmt(EmptyDeclList, StmtList(" + stmt + ", EmptyStmtList))), EmptyDeclList))";
}

void expectStmt(const std::string& code, const std::string& expected) {
    expectProgram("void f() { " + code + " }", inFunction(expected));
}

void expectExpr(const std::string& code, const std::string& expected) {
    expectStmt(code + ";", "ExprStmt(" + expected + ")");
}

void expectSyntaxError(const std::string& code) {
    ErrorReporter reporter;
    try {
        parseSource(code, reporter);
    } catch (const SyntaxError&) {
        if (reporter.getNumErrors() != 1) {
            throw Failure(std::to_string(reporter.getNumErrors()) + " errors reported, expected 1, for:\n        " + code);
        }
        return;
    }
    throw Failure("no syntax error for:\n        " + code);
}

std::string var(const std::string& name) {
    return "VarExpr(SimpleVar(" + name + "))";
}

std::string num(const std::string& spelling) {
    return "IntExpr(" + spelling + ")";
}

std::string bin(const std::string& e1, const std::string& op, const std::string& e2) {
    return "BinaryExpr(" + e1 + ", " + op + ", " + e2 + ")";
}

struct TestCase {
    std::string name;
    std::function<void()> run;
};

std::vector<TestCase> grammarCases() {
    return {
        {"empty program", [] {
            expectProgram("", "Program(EmptyDeclList)");
        }},
        {"function without parameters", [] {
            expectProgram("int main() { return 0; }",
                "Program(DeclList(FuncDecl(int, main, EmptyParaList, CompoundStmt(EmptyDeclList, StmtList(ReturnStmt(" + num("0") + "), EmptyStmtList))), EmptyDeclList))");
        }},
        {"function parameters", [] {
            expectProgram("void f(int a, float b[], int c[5]) {}",
                "Program(DeclList(FuncDecl(void, f, ParaList(ParaDecl(int, a), ParaList(ParaDecl(ArrayType(float, EmptyExpr), b), "
                "ParaList(ParaDecl(ArrayType(int, " + num("5") + "), c), EmptyParaList))), EmptyCompStmt), EmptyDeclList))");
        }},
        {"top-level declarations keep source order", [] {
            expectProgram("int a; void f() {} float b;",
                "Program(DeclList(GlobalVarDecl(int, a, EmptyExpr), DeclList(FuncDecl(void, f, EmptyParaList, EmptyCompStmt), "
                "DeclList(GlobalVarDecl(float, b, EmptyExpr), EmptyDeclList))))");
        }},
        {"init-list gives one declaration per declarator", [] {
            expectProgram("int a, b[3], c = 1;",
                "Program(DeclList(GlobalVarDecl(int, a, EmptyExpr), DeclList(GlobalVarDecl(ArrayType(int, " + num("3") + "), b, EmptyExpr), "
                "DeclList(GlobalVarDecl(int, c, " + num("1") + "), EmptyDeclList))))");
        }},
        {"scalar initialiser", [] {
            expectProgram("float f = -1.5;", "Program(DeclList(GlobalVarDecl(float, f, UnaryExpr(-, FloatExpr(1.5))), EmptyDeclList))");
        }},
        {"array initialiser", [] {
            expectProgram("int a[] = {1, 2 + 3};",
                "Program(DeclList(GlobalVarDecl(ArrayType(int, EmptyExpr), a, ArrayInitExpr(ArrayExprList(" + num("1") + ", "
                "ArrayExprList(" + bin(num("2"), "+", num("3")) + ", EmptyArrayExprList)))), EmptyDeclList))");
        }},
        {"local declarations then statements", [] {
            expectProgram("void f() { int a; float b[2], c; a = 1; }",
                "Program(DeclList(FuncDecl(void, f, EmptyParaList, CompoundStmt("
                "DeclList(LocalVarDecl(int, a, EmptyExpr), DeclList(LocalVarDecl(ArrayType(float, " + num("2") + "), b, EmptyExpr), "
                "DeclList(LocalVarDecl(float, c, EmptyExpr), EmptyDeclList))), "
                "StmtList(ExprStmt(AssignExpr(" + var("a") + ", " + num("1") + ")), EmptyStmtList))), EmptyDeclList))");
        }},
        {"block with only declarations", [] {
            expectProgram("void f() { int a = 1; }",
                "Program(DeclList(FuncDecl(void, f, EmptyParaList, CompoundStmt(DeclList(LocalVarDecl(int, a, " + num("1") + "), EmptyDeclList), "
                "EmptyStmtList)), EmptyDeclList))");
        }},
        {"empty block", [] {
            expectStmt("{}", "EmptyCompStmt");
        }},
        {"nested block", [] {
            expectStmt("{ int a; a; }", "CompoundStmt(DeclList(LocalVarDecl(int, a, EmptyExpr), EmptyDeclList), StmtList(ExprStmt(" + var("a") + "), EmptyStmtList))");
        }},
        {"if without else", [] {
            expectStmt("if (a) b;", "IfStmt(" + var("a") + ", ExprStmt(" + var("b") + "), EmptyStmt)");
        }},
        {"if with else", [] {
            expectStmt("if (a) b; else c;", "IfStmt(" + var("a") + ", ExprStmt(" + var("b") + "), ExprStmt(" + var("c") + "))");
        }},
        {"else belongs to the nearest if", [] {
            expectStmt("if (a) if (b) c; else d;",
                "IfStmt(" + var("a") + ", IfStmt(" + var("b") + ", ExprStmt(" + var("c") + "), ExprStmt(" + var("d") + ")), EmptyStmt)");
        }},
        {"while", [] {
            expectStmt("while (a < 10) a = a + 1;",
                "WhileStmt(" + bin(var("a"), "<", num("10")) + ", ExprStmt(AssignExpr(" + var("a") + ", " + bin(var("a"), "+", num("1")) + ")))");
        }},
        {"for with every clause", [] {
            expectStmt("for (i = 0; i < n; i = i + 1) {}",
                "ForStmt(AssignExpr(" + var("i") + ", " + num("0") + "), " + bin(var("i"), "<", var("n")) + ", "
                "AssignExpr(" + var("i") + ", " + bin(var("i"), "+", num("1")) + "), EmptyCompStmt)");
        }},
        {"for without clauses", [] {
            expectStmt("for (;;) break;", "ForStmt(EmptyExpr, EmptyExpr, EmptyExpr, BreakStmt)");
        }},
        {"continue", [] {
            expectStmt("while (a) continue;", "WhileStmt(" + var("a") + ", ContinueStmt)");
        }},
        {"return without value", [] {
            expectStmt("return;", "ReturnStmt(EmptyExpr)");
        }},
        {"return with value", [] {
            expectStmt("return a + 1;", "ReturnStmt(" + bin(var("a"), "+", num("1")) + ")");
        }},
        {"empty expression statement", [] {
            expectStmt(";", "ExprStmt(EmptyExpr)");
        }},
        {"literals keep their spelling", [] {
            expectExpr("42", num("42"));
            expectExpr("3.14", "FloatExpr(3.14)");
            expectExpr(".5", "FloatExpr(.5)");
            expectExpr("\"hello world\"", "StringExpr(hello world)");
        }},
        {"binary operators are left associative", [] {
            expectExpr("a - b - c", bin(bin(var("a"), "-", var("b")), "-", var("c")));
            expectExpr("a / b * c", bin(bin(var("a"), "/", var("b")), "*", var("c")));
            expectExpr("a == b != c", bin(bin(var("a"), "==", var("b")), "!=", var("c")));
        }},
        {"precedence from || down to *", [] {
            expectExpr("a || b && c == d < e + f * g",
                bin(var("a"), "||", bin(var("b"), "&&", bin(var("c"), "==", bin(var("d"), "<", bin(var("e"), "+", bin(var("f"), "*", var("g"))))))));
        }},
        {"precedence from * up to ||", [] {
            expectExpr("a * b + c < d == e && f || g",
                bin(bin(bin(bin(bin(bin(var("a"), "*", var("b")), "+", var("c")), "<", var("d")), "==", var("e")), "&&", var("f")), "||", var("g")));
        }},
        {"relational operators", [] {
            expectExpr("a <= b", bin(var("a"), "<=", var("b")));
            expectExpr("a > b", bin(var("a"), ">", var("b")));
            expectExpr("a >= b", bin(var("a"), ">=", var("b")));
        }},
        {"parentheses add no node", [] {
            expectExpr("(a + b) * c", bin(bin(var("a"), "+", var("b")), "*", var("c")));
            expectExpr("((a))", var("a"));
        }},
        {"unary operators nest", [] {
            expectExpr("- - a", "UnaryExpr(-, UnaryExpr(-, " + var("a") + "))");
            expectExpr("+-!a", "UnaryExpr(+, UnaryExpr(-, UnaryExpr(!, " + var("a") + ")))");
        }},
        {"unary binds tighter than binary", [] {
            expectExpr("-a * b", bin("UnaryExpr(-, " + var("a") + ")", "*", var("b")));
        }},
        {"assignment is right associative", [] {
            expectExpr("a = b = c", "AssignExpr(" + var("a") + ", AssignExpr(" + var("b") + ", " + var("c") + "))");
            expectExpr("a = (b = 1) + 2", "AssignExpr(" + var("a") + ", " + bin("AssignExpr(" + var("b") + ", " + num("1") + ")", "+", num("2")) + ")");
        }},
        {"any logor-expr can be assigned to (the checker rejects it)", [] {
            expectExpr("1 = 2", "AssignExpr(" + num("1") + ", " + num("2") + ")");
            expectExpr("a + b = c", "AssignExpr(" + bin(var("a"), "+", var("b")) + ", " + var("c") + ")");
        }},
        {"call without arguments", [] {
            expectExpr("f()", "CallExpr(f, EmptyArgList)");
        }},
        {"call with arguments", [] {
            expectExpr("f(a, 1, g(b))",
                "CallExpr(f, ArgList(Arg(" + var("a") + "), ArgList(Arg(" + num("1") + "), "
                "ArgList(Arg(CallExpr(g, ArgList(Arg(" + var("b") + "), EmptyArgList))), EmptyArgList))))");
        }},
        {"array element", [] {
            expectExpr("a[i + 1]", "ArrayExpr(SimpleVar(a), " + bin(var("i"), "+", num("1")) + ")");
            expectExpr("a[0] = 1", "AssignExpr(ArrayExpr(SimpleVar(a), " + num("0") + "), " + num("1") + ")");
        }},
        {"syntax errors", [] {
            expectSyntaxError("int main(void) {}");
            expectSyntaxError("boolean b;");
            expectSyntaxError("void f() { a[1][2]; }");
            expectSyntaxError("void f() { f()[1]; }");
            expectSyntaxError("void f() { a = {1, 2}; }");
            expectSyntaxError("void f() { int a[n]; }");
            expectSyntaxError("void f() { if a b; }");
            expectSyntaxError("void f() { return 1 }");
        }},
    };
}

std::vector<fs::path> sourceFiles(const fs::path& dir) {
    std::vector<fs::path> files;
    for (const fs::directory_entry& entry : fs::directory_iterator(dir)) {
        if (entry.path().extension() == ".c") {
            files.push_back(entry.path());
        }
    }
    std::sort(files.begin(), files.end());
    return files;
}

// the parser must accept and reject exactly what the recogniser does
std::vector<TestCase> recogniserCases() {
    std::vector<TestCase> cases;
    fs::path dir = fs::path(TESTS_DIR) / "recogniser";

    for (const fs::path& file : sourceFiles(dir / "pass")) {
        cases.push_back({"recogniser/pass/" + file.filename().string(), [file] {
            ErrorReporter reporter;
            parseFile(file, reporter);
            if (reporter.getNumErrors() != 0) {
                throw Failure("errors were reported");
            }
        }});
    }

    for (const fs::path& file : sourceFiles(dir / "fail")) {
        cases.push_back({"recogniser/fail/" + file.filename().string(), [file] {
            ErrorReporter reporter;
            try {
                parseFile(file, reporter);
            } catch (const SyntaxError&) {
                return;
            }
            throw Failure("no syntax error");
        }});
    }

    return cases;
}

bool runIsolated(const TestCase& test) {
    std::cout << std::flush;
    pid_t pid = fork();
    if (pid == 0) {
        std::freopen("/dev/null", "w", stdout);
        try {
            test.run();
            std::_Exit(0);
        } catch (const SyntaxError& e) {
            std::cerr << "FAIL  " << test.name << "\n      unexpected syntax error: " << e.what() << '\n';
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

}

int main() {
    std::vector<TestCase> cases = grammarCases();
    std::vector<TestCase> fileCases = recogniserCases();
    cases.insert(cases.end(), fileCases.begin(), fileCases.end());

    int passed = 0;
    for (const TestCase& test : cases) {
        if (runIsolated(test)) {
            std::cout << "PASS  " << test.name << std::endl;
            passed++;
        }
    }

    int failed = static_cast<int>(cases.size()) - passed;
    std::cout << '\n' << passed << " passed, " << failed << " failed\n";
    return failed == 0 ? 0 : 1;
}
