#include "Emitter.h"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <string>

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
#include "ASTs/WhileStmt.h"

namespace {

// LLVM writes float constants as double hex bits
std::string floatConstant(float f) {
    double d = f;
    std::uint64_t bits;
    std::memcpy(&bits, &d, sizeof bits);
    char buf[24];
    std::snprintf(buf, sizeof buf, "0x%016llX", static_cast<unsigned long long>(bits));
    return buf;
}

std::string escapeBytes(const std::string& s) {
    std::string out;
    for (unsigned char c : s) {
        if (c >= 0x20 && c < 0x7F && c != '"' && c != '\\') {
            out += static_cast<char>(c);
        } else {
            char buf[4];
            std::snprintf(buf, sizeof buf, "\\%02X", c);
            out += buf;
        }
    }
    return out + "\\00";
}

Decl* declOf(const Ident* ident) {
    return static_cast<Decl*>(ident->decl);
}

Decl* declOf(Var* var) {
    return declOf(static_cast<SimpleVar*>(var)->I.get());
}

std::string binaryInstr(const std::string& op) {
    static const std::map<std::string, std::string> instrs = {
        {"i+", "add"},       {"i-", "sub"},       {"i*", "mul"},       {"i/", "sdiv"},
        {"f+", "fadd"},      {"f-", "fsub"},      {"f*", "fmul"},      {"f/", "fdiv"},
        {"i<", "icmp slt"},  {"i<=", "icmp sle"}, {"i>", "icmp sgt"},  {"i>=", "icmp sge"},
        {"i==", "icmp eq"},  {"i!=", "icmp ne"},
        // une: NaN != NaN, as in C
        {"f<", "fcmp olt"},  {"f<=", "fcmp ole"}, {"f>", "fcmp ogt"},  {"f>=", "fcmp oge"},
        {"f==", "fcmp oeq"}, {"f!=", "fcmp une"},
    };
    return instrs.at(op);
}

}

std::string Emitter::llvmType(const Type* t) const {
    if (t->isIntType()) return "i32";
    if (t->isFloatType()) return "float";
    if (t->isBooleanType()) return "i1";
    if (t->isStringType()) return "i8*";
    if (t->isVoidType()) return "void";
    if (t->isArrayType()) return llvmType(t->getElementType()) + "*";
    throw std::logic_error("no LLVM type for " + t->toString() + "; was the program checked?");
}

int Emitter::arraySize(const Type* t) const {
    auto* size = static_cast<IntExpr*>(static_cast<const ArrayType*>(t)->E.get());
    return std::stoi(size->IL->spelling);
}

std::string Emitter::storageType(const Type* t) const {
    return "[" + std::to_string(arraySize(t)) + " x " + llvmType(t->getElementType()) + "]";
}

std::string Emitter::zeroValue(const Type* t) const {
    return t->isFloatType() ? "0.0" : "0";
}

std::string Emitter::newTemp() {
    return "%t" + std::to_string(fn->temps++);
}

std::string Emitter::label(const std::string& what, int n) const {
    return "L." + what + "." + std::to_string(n);
}

void Emitter::emitInstr(const std::string& instr) {
    if (fn->terminated) {
        // unreachable code gets its own block
        startBlock(label("dead", fn->labels++));
    }
    fn->body << "  " << instr << '\n';
}

void Emitter::terminate(const std::string& instr) {
    emitInstr(instr);
    fn->terminated = true;
}

void Emitter::branchTo(const std::string& target) {
    if (!fn->terminated) {
        terminate("br label %" + target);
    }
}

void Emitter::startBlock(const std::string& name) {
    branchTo(name);
    fn->body << name << ":\n";
    fn->block = name;
    fn->terminated = false;
}

std::string Emitter::valueOf(Expr* e) {
    return std::any_cast<std::string>(e->visit(*this, {}));
}

std::string Emitter::symbolName(const Decl* d) const {
    if (builtins.count(d)) {
        return "@" + d->I->spelling;
    }
    return "@sc." + d->I->spelling;
}

std::string Emitter::arrayBase(const Decl* d) {
    const Variable& v = variables.at(d);
    if (v.isArrayParam) {
        return v.address;
    }
    std::string storage = storageType(d->T.get());
    std::string t = newTemp();
    emitInstr(t + " = getelementptr inbounds " + storage + ", " + storage + "* " + v.address + ", i32 0, i32 0");
    return t;
}

std::string Emitter::elementAddress(ArrayExpr* ast) {
    std::string index = valueOf(ast->E.get());
    Decl* d = declOf(ast->V.get());
    std::string base = arrayBase(d);
    std::string elem = llvmType(d->T->getElementType());
    std::string t = newTemp();
    emitInstr(t + " = getelementptr inbounds " + elem + ", " + elem + "* " + base + ", i32 " + index);
    return t;
}

void Emitter::storeInitialiser(const Decl* d, Expr* init) {
    if (auto* list = dynamic_cast<ArrayInitExpr*>(init)) {
        std::string base = arrayBase(d);
        std::string elem = llvmType(d->T->getElementType());
        int i = 0;
        for (Expr* e : list->IL->toList()) {
            std::string v = valueOf(e);
            std::string addr = newTemp();
            emitInstr(addr + " = getelementptr inbounds " + elem + ", " + elem + "* " + base + ", i32 " + std::to_string(i++));
            emitInstr("store " + elem + " " + v + ", " + elem + "* " + addr);
        }
        return;
    }
    std::string type = llvmType(d->T.get());
    emitInstr("store " + type + " " + valueOf(init) + ", " + type + "* " + variables.at(d).address);
}

std::string Emitter::emit(Program* ast) {
    ast->visit(*this, {});

    std::ostringstream out;
    out << "; generated by the Small C compiler\n\n";
    out << header.str() << '\n';
    out << "define internal void @.init() {\nentry:\n" << init.allocas.str() << init.body.str() << "}\n\n";
    out << functions.str();
    // main's parameters, if any, get 0
    std::string mainArgs;
    for (Decl* p : mainDecl->PL->toList()) {
        mainArgs += (mainArgs.empty() ? "" : ", ") + llvmType(p->T.get()) + " " +
                    (p->T->isArrayType() ? "null" : zeroValue(p->T.get()));
    }
    out << "define i32 @main() {\nentry:\n"
           "  call void @.init()\n"
           "  %result = call i32 @sc.main(" << mainArgs << ")\n"
           "  ret i32 %result\n"
           "}\n";
    return out.str();
}

std::any Emitter::visitProgram(Program* ast, std::any o) {
    for (const auto& f : StdEnvironment::functions()) {
        builtins.insert(f.get());
        std::string params;
        for (Decl* p : f->PL->toList()) {
            // booleans go to the runtime as int
            params += p->T->isBooleanType() ? "i32" : llvmType(p->T.get());
        }
        header << "declare " << llvmType(f->T.get()) << " " << symbolName(f.get()) << "(" << params << ")\n";
    }
    header << "declare void @llvm.memset.p0i8.i64(i8*, i8, i64, i1)\n\n";

    ast->FL->visit(*this, o);

    fn = &init;
    terminate("ret void");
    fn = nullptr;
    return nullptr;
}

std::any Emitter::visitDeclList(DeclList* ast, std::any o) {
    ast->getHead()->visit(*this, o);
    ast->getNext()->visit(*this, o);
    return nullptr;
}

std::any Emitter::visitEmptyDeclList(EmptyDeclList*, std::any) {
    return nullptr;
}

std::any Emitter::visitGlobalVarDecl(GlobalVarDecl* ast, std::any) {
    std::string name = symbolName(ast);
    if (ast->T->isArrayType()) {
        header << name << " = global " << storageType(ast->T.get()) << " zeroinitializer\n";
    } else {
        header << name << " = global " << llvmType(ast->T.get()) << " " << zeroValue(ast->T.get()) << '\n';
    }
    variables[ast] = {name};

    // may call functions, so it runs in @.init
    if (!ast->E->isEmptyExpr()) {
        Function* saved = fn;
        fn = &init;
        storeInitialiser(ast, ast->E.get());
        fn = saved;
    }
    return nullptr;
}

std::any Emitter::visitLocalVarDecl(LocalVarDecl* ast, std::any) {
    std::string slot = "%" + ast->I->spelling + "." + std::to_string(slots++);
    variables[ast] = {slot};

    if (ast->T->isArrayType()) {
        // re-zeroed each time the declaration runs
        std::string storage = storageType(ast->T.get());
        fn->allocas << "  " << slot << " = alloca " << storage << '\n';
        std::string bytes = newTemp();
        emitInstr(bytes + " = bitcast " + storage + "* " + slot + " to i8*");
        emitInstr("call void @llvm.memset.p0i8.i64(i8* " + bytes + ", i8 0, i64 " +
                  std::to_string(4L * arraySize(ast->T.get())) + ", i1 false)");
        if (!ast->E->isEmptyExpr()) {
            storeInitialiser(ast, ast->E.get());
        }
        return nullptr;
    }

    std::string type = llvmType(ast->T.get());
    fn->allocas << "  " << slot << " = alloca " << type << '\n';
    if (ast->E->isEmptyExpr()) {
        emitInstr("store " + type + " " + zeroValue(ast->T.get()) + ", " + type + "* " + slot);
    } else {
        storeInitialiser(ast, ast->E.get());
    }
    return nullptr;
}

std::any Emitter::visitFuncDecl(FuncDecl* ast, std::any o) {
    Function f;
    fn = &f;
    currentFunction = ast;
    if (ast->I->spelling == "main") {
        mainDecl = ast;
    }

    std::string params;
    for (Decl* p : ast->PL->toList()) {
        std::string type = llvmType(p->T.get());
        std::string arg = "%arg." + p->I->spelling;
        params += (params.empty() ? "" : ", ") + type + " " + arg;

        if (p->T->isArrayType()) {
            // arrays can't be assigned, so no slot
            variables[p] = {arg, true};
        } else {
            std::string slot = "%" + p->I->spelling + "." + std::to_string(slots++);
            f.allocas << "  " << slot << " = alloca " << type << '\n';
            emitInstr("store " + type + " " + arg + ", " + type + "* " + slot);
            variables[p] = {slot};
        }
    }

    ast->S->visit(*this, o);

    // LLVM needs a terminator; #31 isn't checked
    Type* returnType = ast->T.get();
    if (!f.terminated) {
        terminate(returnType->isVoidType() ? "ret void"
                                           : "ret " + llvmType(returnType) + " " + zeroValue(returnType));
    }

    functions << "define " << llvmType(returnType) << " " << symbolName(ast) << "(" << params << ") {\n"
              << "entry:\n" << f.allocas.str() << f.body.str() << "}\n\n";
    fn = nullptr;
    currentFunction = nullptr;
    return nullptr;
}

std::any Emitter::visitParaList(ParaList*, std::any) {
    return nullptr;
}

std::any Emitter::visitParaDecl(ParaDecl*, std::any) {
    return nullptr;
}

std::any Emitter::visitEmptyParaList(EmptyParaList*, std::any) {
    return nullptr;
}

std::any Emitter::visitCompoundStmt(CompoundStmt* ast, std::any o) {
    ast->DL->visit(*this, o);
    ast->SL->visit(*this, o);
    return nullptr;
}

std::any Emitter::visitEmptyCompStmt(EmptyCompStmt*, std::any) {
    return nullptr;
}

std::any Emitter::visitStmtList(StmtList* ast, std::any o) {
    ast->getHead()->visit(*this, o);
    ast->getNext()->visit(*this, o);
    return nullptr;
}

std::any Emitter::visitEmptyStmtList(EmptyStmtList*, std::any) {
    return nullptr;
}

std::any Emitter::visitIfStmt(IfStmt* ast, std::any o) {
    int n = fn->labels++;
    std::string thenLabel = label("if.then", n), elseLabel = label("if.else", n), endLabel = label("if.end", n);

    std::string cond = valueOf(ast->E.get());
    terminate("br i1 " + cond + ", label %" + thenLabel + ", label %" + elseLabel);

    startBlock(thenLabel);
    ast->S1->visit(*this, o);
    branchTo(endLabel);

    startBlock(elseLabel);
    ast->S2->visit(*this, o);

    startBlock(endLabel);
    return nullptr;
}

std::any Emitter::visitWhileStmt(WhileStmt* ast, std::any o) {
    int n = fn->labels++;
    std::string condLabel = label("while.cond", n), bodyLabel = label("while.body", n), endLabel = label("while.end", n);

    startBlock(condLabel);
    std::string cond = valueOf(ast->E.get());
    terminate("br i1 " + cond + ", label %" + bodyLabel + ", label %" + endLabel);

    startBlock(bodyLabel);
    loops.push_back({condLabel, endLabel});
    ast->S->visit(*this, o);
    loops.pop_back();
    branchTo(condLabel);

    startBlock(endLabel);
    return nullptr;
}

std::any Emitter::visitForStmt(ForStmt* ast, std::any o) {
    int n = fn->labels++;
    std::string condLabel = label("for.cond", n), bodyLabel = label("for.body", n);
    std::string stepLabel = label("for.step", n), endLabel = label("for.end", n);

    ast->E1->visit(*this, o);

    startBlock(condLabel);
    if (ast->E2->isEmptyExpr()) {
        terminate("br label %" + bodyLabel);   // for (;;)
    } else {
        std::string cond = valueOf(ast->E2.get());
        terminate("br i1 " + cond + ", label %" + bodyLabel + ", label %" + endLabel);
    }

    startBlock(bodyLabel);
    loops.push_back({stepLabel, endLabel});   // continue goes to the update
    ast->S->visit(*this, o);
    loops.pop_back();

    startBlock(stepLabel);
    ast->E3->visit(*this, o);
    terminate("br label %" + condLabel);

    startBlock(endLabel);
    return nullptr;
}

std::any Emitter::visitBreakStmt(BreakStmt*, std::any) {
    terminate("br label %" + loops.back().breakLabel);
    return nullptr;
}

std::any Emitter::visitContinueStmt(ContinueStmt*, std::any) {
    terminate("br label %" + loops.back().continueLabel);
    return nullptr;
}

std::any Emitter::visitReturnStmt(ReturnStmt* ast, std::any) {
    if (ast->E->isEmptyExpr()) {
        terminate("ret void");
    } else {
        std::string v = valueOf(ast->E.get());
        terminate("ret " + llvmType(currentFunction->T.get()) + " " + v);
    }
    return nullptr;
}

std::any Emitter::visitExprStmt(ExprStmt* ast, std::any o) {
    ast->E->visit(*this, o);
    return nullptr;
}

std::any Emitter::visitEmptyStmt(EmptyStmt*, std::any) {
    return nullptr;
}

std::any Emitter::visitEmptyExpr(EmptyExpr*, std::any) {
    return std::string();
}

std::any Emitter::visitIntExpr(IntExpr* ast, std::any) {
    // wraps to 32 bits
    auto value = static_cast<std::uint32_t>(std::strtoull(ast->IL->spelling.c_str(), nullptr, 10));
    return std::to_string(static_cast<std::int32_t>(value));
}

std::any Emitter::visitFloatExpr(FloatExpr* ast, std::any) {
    return floatConstant(std::strtof(ast->FL->spelling.c_str(), nullptr));
}

std::any Emitter::visitBooleanExpr(BooleanExpr* ast, std::any) {
    return std::string(ast->BL->spelling == "true" ? "true" : "false");
}

std::any Emitter::visitStringExpr(StringExpr* ast, std::any) {
    const std::string& s = ast->SL->spelling;
    std::string name = "@.str." + std::to_string(strings++);
    std::string array = "[" + std::to_string(s.size() + 1) + " x i8]";
    header << name << " = private unnamed_addr constant " << array << " c\"" << escapeBytes(s) << "\"\n";
    return "getelementptr inbounds (" + array + ", " + array + "* " + name + ", i64 0, i64 0)";
}

std::any Emitter::visitUnaryExpr(UnaryExpr* ast, std::any) {
    const std::string& op = ast->O->spelling;
    std::string x = valueOf(ast->E.get());
    if (op == "i+" || op == "f+") {
        return x;
    }

    std::string t = newTemp();
    if (op == "i2f") {
        emitInstr(t + " = sitofp i32 " + x + " to float");
    } else if (op == "i-") {
        emitInstr(t + " = sub i32 0, " + x);
    } else if (op == "f-") {
        emitInstr(t + " = fneg float " + x);
    } else if (op == "i!") {
        emitInstr(t + " = xor i1 " + x + ", true");
    } else {
        throw std::logic_error("unknown unary operator " + op + "; was the program checked?");
    }
    return t;
}

std::any Emitter::visitBinaryExpr(BinaryExpr* ast, std::any) {
    const std::string& op = ast->O->spelling;

    if (op == "i&&" || op == "i||") {
        // short circuit
        bool isAnd = op == "i&&";
        int n = fn->labels++;
        std::string rhsLabel = label(isAnd ? "and.rhs" : "or.rhs", n);
        std::string endLabel = label(isAnd ? "and.end" : "or.end", n);

        std::string left = valueOf(ast->E1.get());
        std::string leftBlock = fn->block;
        terminate("br i1 " + left + ", label %" + (isAnd ? rhsLabel + ", label %" + endLabel
                                                         : endLabel + ", label %" + rhsLabel));

        startBlock(rhsLabel);
        std::string right = valueOf(ast->E2.get());
        std::string rightBlock = fn->block;
        terminate("br label %" + endLabel);

        startBlock(endLabel);
        std::string t = newTemp();
        emitInstr(t + " = phi i1 [ " + (isAnd ? "false" : "true") + ", %" + leftBlock + " ], [ " + right + ", %" +
                  rightBlock + " ]");
        return t;
    }

    std::string a = valueOf(ast->E1.get());
    std::string b = valueOf(ast->E2.get());
    std::string t = newTemp();
    emitInstr(t + " = " + binaryInstr(op) + " " + llvmType(ast->E1->type) + " " + a + ", " + b);
    return t;
}

std::any Emitter::visitArrayInitExpr(ArrayInitExpr*, std::any) {
    throw std::logic_error("{...} is only allowed as an initialiser; was the program checked?");
}

std::any Emitter::visitArrayExprList(ArrayExprList*, std::any) {
    return nullptr;
}

std::any Emitter::visitEmptyArrayExprList(EmptyArrayExprList*, std::any) {
    return nullptr;
}

std::any Emitter::visitArrayExpr(ArrayExpr* ast, std::any) {
    std::string addr = elementAddress(ast);
    std::string type = llvmType(ast->type);
    std::string t = newTemp();
    emitInstr(t + " = load " + type + ", " + type + "* " + addr);
    return t;
}

std::any Emitter::visitVarExpr(VarExpr* ast, std::any o) {
    return ast->V->visit(*this, o);
}

std::any Emitter::visitSimpleVar(SimpleVar* ast, std::any) {
    Decl* d = declOf(ast->I.get());
    if (d->T->isArrayType()) {
        return arrayBase(d);   // whole-array argument
    }
    std::string type = llvmType(d->T.get());
    std::string t = newTemp();
    emitInstr(t + " = load " + type + ", " + type + "* " + variables.at(d).address);
    return t;
}

std::any Emitter::visitAssignExpr(AssignExpr* ast, std::any) {
    std::string addr;
    if (auto* element = dynamic_cast<ArrayExpr*>(ast->E1.get())) {
        addr = elementAddress(element);
    } else {
        addr = variables.at(declOf(static_cast<VarExpr*>(ast->E1.get())->V.get())).address;
    }
    std::string v = valueOf(ast->E2.get());
    std::string type = llvmType(ast->type);
    emitInstr("store " + type + " " + v + ", " + type + "* " + addr);
    return v;   // so a = b = 0 works
}

std::any Emitter::visitCallExpr(CallExpr* ast, std::any) {
    auto* f = static_cast<FuncDecl*>(declOf(ast->I.get()));
    std::vector<Decl*> params = f->PL->toList();
    std::vector<Arg*> args = ast->AL->toList();

    std::string argList;
    for (std::size_t i = 0; i < args.size(); i++) {
        std::string v = valueOf(args[i]);
        std::string type = llvmType(params[i]->T.get());
        if (params[i]->T->isBooleanType()) {
            std::string wide = newTemp();
            emitInstr(wide + " = zext i1 " + v + " to i32");
            v = wide;
            type = "i32";
        }
        argList += (i ? ", " : "") + type + " " + v;
    }

    std::string call = "call " + llvmType(f->T.get()) + " " + symbolName(f) + "(" + argList + ")";
    if (f->T->isVoidType()) {
        emitInstr(call);
        return std::string();
    }
    std::string t = newTemp();
    emitInstr(t + " = " + call);
    return t;
}

std::any Emitter::visitArgList(ArgList*, std::any) {
    return nullptr;
}

std::any Emitter::visitEmptyArgList(EmptyArgList*, std::any) {
    return nullptr;
}

std::any Emitter::visitArg(Arg* ast, std::any o) {
    return ast->E->visit(*this, o);
}

std::any Emitter::visitIntLiteral(IntLiteral*, std::any) { return nullptr; }
std::any Emitter::visitFloatLiteral(FloatLiteral*, std::any) { return nullptr; }
std::any Emitter::visitBooleanLiteral(BooleanLiteral*, std::any) { return nullptr; }
std::any Emitter::visitStringLiteral(StringLiteral*, std::any) { return nullptr; }
std::any Emitter::visitIdent(Ident*, std::any) { return nullptr; }
std::any Emitter::visitOperator(Operator*, std::any) { return nullptr; }

std::any Emitter::visitVoidType(VoidType*, std::any) { return nullptr; }
std::any Emitter::visitBooleanType(BooleanType*, std::any) { return nullptr; }
std::any Emitter::visitIntType(IntType*, std::any) { return nullptr; }
std::any Emitter::visitFloatType(FloatType*, std::any) { return nullptr; }
std::any Emitter::visitStringType(StringType*, std::any) { return nullptr; }
std::any Emitter::visitArrayType(ArrayType*, std::any) { return nullptr; }
std::any Emitter::visitErrorType(ErrorType*, std::any) { return nullptr; }
