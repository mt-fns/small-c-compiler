#include "Visualiser.h"

#include <any>
#include <cctype>
#include <cstdio>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "Colour.h"
#include "StdEnvironment.h"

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
#include "ASTs/EmptyStmt.h"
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
#include "ASTs/Type.h"
#include "ASTs/UnaryExpr.h"
#include "ASTs/VarExpr.h"
#include "ASTs/Visitor.h"
#include "ASTs/WhileStmt.h"

namespace {

std::string paint(const char* colour, const std::string& s) {
    return colour + s + colour::reset();
}

std::string kind(const std::string& s) { return paint(colour::keyword(), s); }
std::string typeText(const std::string& s) { return paint(colour::type(), s); }
std::string name(const std::string& s) { return paint(colour::value(), s); }
std::string number(const std::string& s) { return paint(colour::number(), s); }
std::string str(const std::string& s) { return paint(colour::string(), s); }
std::string op(const std::string& s) { return paint(colour::special(), s); }
std::string muted(const std::string& s) { return paint(colour::muted(), s); }
std::string note(const std::string& s) { return paint(colour::comment(), s); }

std::string quote(const std::string& s) {
    std::string out = "\"";
    for (unsigned char c : s) {
        switch (c) {
            case '\n': out += "\\n"; break;
            case '\t': out += "\\t"; break;
            case '"':  out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            default:
                if (c < 0x20 || c >= 0x7F) {
                    char buf[8];
                    std::snprintf(buf, sizeof buf, "\\x%02X", c);
                    out += buf;
                } else {
                    out += static_cast<char>(c);
                }
        }
    }
    return out + "\"";
}

// Type::toString gives arrays JVM-style names
std::string typeName(const Type* t) {
    if (!t) {
        return "?";
    }
    if (t->isArrayType()) {
        auto* size = dynamic_cast<IntExpr*>(static_cast<const ArrayType*>(t)->E.get());
        return typeName(t->getElementType()) + "[" + (size ? size->IL->spelling : "") + "]";
    }
    return t->toString();
}

std::string typed(const Type* t) {
    return muted(" : ") + (t ? typeText(typeName(t)) : note("no type"));
}

struct Node {
    std::string role;   // cond, body, init...
    std::string text;
    std::vector<Node> children;
};

class AstPrinter : public Visitor {
    public:
        AstPrinter() {
            for (const auto& f : StdEnvironment::functions()) {
                builtins.insert(f.get());
            }
        }

        Node build(AST* ast, const std::string& role = "") {
            Node n = std::any_cast<Node>(ast->visit(*this, {}));
            n.role = role;
            return n;
        }

        std::any visitProgram(Program* ast, std::any) override {
            Node n{"", kind("Program"), {}};
            addList(n, ast->FL.get(), "");
            return n;
        }

        std::any visitFuncDecl(FuncDecl* ast, std::any) override {
            Node n{"", kind("FuncDecl ") + name(ast->I->spelling) + muted("()") + typed(ast->T.get()), {}};
            addList(n, ast->PL.get(), "param");
            n.children.push_back(build(ast->S.get(), "body"));
            return n;
        }

        std::any visitGlobalVarDecl(GlobalVarDecl* ast, std::any) override {
            return varDecl("GlobalVarDecl", ast, ast->E.get());
        }

        std::any visitLocalVarDecl(LocalVarDecl* ast, std::any) override {
            return varDecl("LocalVarDecl", ast, ast->E.get());
        }

        std::any visitParaDecl(ParaDecl* ast, std::any) override {
            return Node{"", kind("ParaDecl ") + name(ast->I->spelling) + typed(ast->T.get()), {}};
        }

        std::any visitCompoundStmt(CompoundStmt* ast, std::any) override {
            Node n{"", kind("CompoundStmt"), {}};
            addList(n, ast->DL.get(), "");
            addList(n, ast->SL.get(), "");
            return n;
        }

        std::any visitEmptyCompStmt(EmptyCompStmt*, std::any) override {
            return Node{"", kind("CompoundStmt") + note("  (empty)"), {}};
        }

        std::any visitIfStmt(IfStmt* ast, std::any) override {
            Node n{"", kind("IfStmt"), {build(ast->E.get(), "cond"), build(ast->S1.get(), "then")}};
            if (!dynamic_cast<EmptyStmt*>(ast->S2.get())) {
                n.children.push_back(build(ast->S2.get(), "else"));
            }
            return n;
        }

        std::any visitWhileStmt(WhileStmt* ast, std::any) override {
            return Node{"", kind("WhileStmt"), {build(ast->E.get(), "cond"), build(ast->S.get(), "body")}};
        }

        std::any visitForStmt(ForStmt* ast, std::any) override {
            Node n{"", kind("ForStmt"), {}};
            addExpr(n, ast->E1.get(), "init");
            addExpr(n, ast->E2.get(), "cond");
            addExpr(n, ast->E3.get(), "step");
            n.children.push_back(build(ast->S.get(), "body"));
            return n;
        }

        std::any visitReturnStmt(ReturnStmt* ast, std::any) override {
            Node n{"", kind("ReturnStmt"), {}};
            addExpr(n, ast->E.get(), "");
            return n;
        }

        std::any visitExprStmt(ExprStmt* ast, std::any) override {
            Node n{"", kind("ExprStmt"), {}};
            addExpr(n, ast->E.get(), "");
            return n;
        }

        std::any visitBreakStmt(BreakStmt*, std::any) override { return Node{"", kind("BreakStmt"), {}}; }
        std::any visitContinueStmt(ContinueStmt*, std::any) override { return Node{"", kind("ContinueStmt"), {}}; }
        std::any visitEmptyStmt(EmptyStmt*, std::any) override { return Node{"", kind("EmptyStmt"), {}}; }

        std::any visitIntExpr(IntExpr* ast, std::any) override {
            return Node{"", kind("IntExpr ") + number(ast->IL->spelling) + typed(ast->type), {}};
        }

        std::any visitFloatExpr(FloatExpr* ast, std::any) override {
            return Node{"", kind("FloatExpr ") + number(ast->FL->spelling) + typed(ast->type), {}};
        }

        std::any visitBooleanExpr(BooleanExpr* ast, std::any) override {
            return Node{"", kind("BooleanExpr ") + number(ast->BL->spelling) + typed(ast->type), {}};
        }

        std::any visitStringExpr(StringExpr* ast, std::any) override {
            return Node{"", kind("StringExpr ") + str(quote(ast->SL->spelling)) + typed(ast->type), {}};
        }

        std::any visitUnaryExpr(UnaryExpr* ast, std::any) override {
            bool inserted = ast->O->spelling == "i2f";
            return Node{"",
                        kind("UnaryExpr ") + op(ast->O->spelling) + typed(ast->type) +
                            (inserted ? note("  (int to float, added by the checker)") : ""),
                        {build(ast->E.get())}};
        }

        std::any visitBinaryExpr(BinaryExpr* ast, std::any) override {
            return Node{"", kind("BinaryExpr ") + op(ast->O->spelling) + typed(ast->type),
                        {build(ast->E1.get()), build(ast->E2.get())}};
        }

        std::any visitAssignExpr(AssignExpr* ast, std::any) override {
            return Node{"", kind("AssignExpr ") + op("=") + typed(ast->type),
                        {build(ast->E1.get(), "target"), build(ast->E2.get(), "value")}};
        }

        std::any visitVarExpr(VarExpr* ast, std::any) override {
            auto* var = static_cast<SimpleVar*>(ast->V.get());
            return Node{"", kind("VarExpr ") + name(var->I->spelling) + typed(ast->type) + link(var->I.get()), {}};
        }

        std::any visitArrayExpr(ArrayExpr* ast, std::any) override {
            auto* var = static_cast<SimpleVar*>(ast->V.get());
            return Node{"", kind("ArrayExpr ") + name(var->I->spelling) + muted("[]") + typed(ast->type) + link(var->I.get()),
                        {build(ast->E.get(), "index")}};
        }

        std::any visitCallExpr(CallExpr* ast, std::any) override {
            Node n{"", kind("CallExpr ") + name(ast->I->spelling) + muted("()") + typed(ast->type) + link(ast->I.get()), {}};
            addList(n, ast->AL.get(), "arg");
            return n;
        }

        std::any visitArg(Arg* ast, std::any) override {
            return build(ast->E.get());
        }

        std::any visitArrayInitExpr(ArrayInitExpr* ast, std::any) override {
            Node n{"", kind("ArrayInitExpr ") + muted("{...}"), {}};
            addList(n, ast->IL.get(), "");
            return n;
        }

        std::any visitEmptyExpr(EmptyExpr*, std::any) override { return Node{"", kind("EmptyExpr"), {}}; }

        // lists are flattened by addList

        std::any visitDeclList(DeclList*, std::any) override { return Node{}; }
        std::any visitStmtList(StmtList*, std::any) override { return Node{}; }
        std::any visitParaList(ParaList*, std::any) override { return Node{}; }
        std::any visitArgList(ArgList*, std::any) override { return Node{}; }
        std::any visitArrayExprList(ArrayExprList*, std::any) override { return Node{}; }
        std::any visitEmptyDeclList(EmptyDeclList*, std::any) override { return Node{}; }
        std::any visitEmptyStmtList(EmptyStmtList*, std::any) override { return Node{}; }
        std::any visitEmptyParaList(EmptyParaList*, std::any) override { return Node{}; }
        std::any visitEmptyArgList(EmptyArgList*, std::any) override { return Node{}; }
        std::any visitEmptyArrayExprList(EmptyArrayExprList*, std::any) override { return Node{}; }

        std::any visitIntLiteral(IntLiteral*, std::any) override { return Node{}; }
        std::any visitFloatLiteral(FloatLiteral*, std::any) override { return Node{}; }
        std::any visitBooleanLiteral(BooleanLiteral*, std::any) override { return Node{}; }
        std::any visitStringLiteral(StringLiteral*, std::any) override { return Node{}; }
        std::any visitIdent(Ident*, std::any) override { return Node{}; }
        std::any visitOperator(Operator*, std::any) override { return Node{}; }
        std::any visitSimpleVar(SimpleVar*, std::any) override { return Node{}; }
        std::any visitVoidType(VoidType*, std::any) override { return Node{}; }
        std::any visitBooleanType(BooleanType*, std::any) override { return Node{}; }
        std::any visitIntType(IntType*, std::any) override { return Node{}; }
        std::any visitFloatType(FloatType*, std::any) override { return Node{}; }
        std::any visitStringType(StringType*, std::any) override { return Node{}; }
        std::any visitArrayType(ArrayType*, std::any) override { return Node{}; }
        std::any visitErrorType(ErrorType*, std::any) override { return Node{}; }

    private:
        template <typename T>
        void addList(Node& n, ASTList<T>* list, const std::string& role) {
            for (T* item : list->toList()) {
                n.children.push_back(build(item, role));
            }
        }

        void addExpr(Node& n, Expr* e, const std::string& role) {
            if (!e->isEmptyExpr()) {
                n.children.push_back(build(e, role));
            }
        }

        Node varDecl(const std::string& what, Decl* ast, Expr* init) {
            Node n{"", kind(what + " ") + name(ast->I->spelling) + typed(ast->T.get()), {}};
            addExpr(n, init, "init");
            return n;
        }

        std::string link(const Ident* ident) const {
            auto* d = static_cast<const Decl*>(ident->decl);
            if (!d) {
                return note("  -> undeclared");
            }
            if (builtins.count(d)) {
                return note("  -> built-in");
            }
            std::string what = d->isFuncDecl()      ? "function"
                               : d->isParaDecl()    ? "parameter"
                               : d->isGlobalVarDecl() ? "global"
                                                      : "local";
            return note("  -> " + what + ", line " + std::to_string(d->position.lineStart));
        }

        std::set<const Decl*> builtins;
};

void render(const Node& n, const std::string& prefix, bool last, bool root, std::ostream& out) {
    std::string branch = root ? "" : prefix + (last ? "└─ " : "├─ ");
    out << muted(branch) << (n.role.empty() ? "" : muted(n.role + ": ")) << n.text << '\n';
    std::string childPrefix = root ? "" : prefix + (last ? "   " : "│  ");
    for (std::size_t i = 0; i < n.children.size(); i++) {
        render(n.children[i], childPrefix, i + 1 == n.children.size(), false, out);
    }
}

bool isWordChar(char c) {
    return std::isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '.' || c == '$' || c == '-';
}

std::string colourWord(const std::string& w) {
    static const std::set<std::string> types = {"i1", "i8", "i32", "i64", "float", "double", "void", "ptr", "label"};
    static const std::set<std::string> constants = {"true", "false", "null", "zeroinitializer", "undef"};
    if (w[0] == '%') return name(w);
    if (w[0] == '@') return op(w);
    if (types.count(w)) return typeText(w);
    if (constants.count(w) || std::isdigit(static_cast<unsigned char>(w[0])) ||
        (w[0] == '-' && w.size() > 1 && std::isdigit(static_cast<unsigned char>(w[1])))) {
        return number(w);
    }
    return kind(w);
}

std::string colourLine(const std::string& line) {
    std::size_t start = line.find_first_not_of(' ');
    if (start == std::string::npos) {
        return line;
    }
    if (line[start] == ';') {
        return note(line);
    }
    // block label
    if (start == 0 && line.back() == ':' && line.find(' ') == std::string::npos) {
        return colour::bold() + kind(line);
    }

    std::string out;
    std::size_t i = 0;
    while (i < line.size()) {
        char c = line[i];
        if (c == 'c' && i + 1 < line.size() && line[i + 1] == '"') {
            std::size_t end = line.find('"', i + 2);
            end = end == std::string::npos ? line.size() : end + 1;
            out += str(line.substr(i, end - i));
            i = end;
        } else if (c == '%' || c == '@' || isWordChar(c)) {
            std::size_t end = i + 1;
            while (end < line.size() && isWordChar(line[end])) {
                end++;
            }
            out += colourWord(line.substr(i, end - i));
            i = end;
        } else if (c == ' ') {
            out += c;
            i++;
        } else {
            out += muted(std::string(1, c));
            i++;
        }
    }
    return out;
}

}

namespace visualiser {

void printAst(Program* program, std::ostream& out) {
    AstPrinter printer;
    render(printer.build(program), "", true, true, out);
}

void printIr(const std::string& ir, std::ostream& out) {
    std::istringstream in(ir);
    std::string line;
    int number = 1;
    while (std::getline(in, line)) {
        char gutter[8];
        std::snprintf(gutter, sizeof gutter, "%4d  ", number++);
        out << muted(gutter) << colourLine(line) << '\n';
    }
}

}
