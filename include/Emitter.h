#pragma once

#include <any>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "ASTs/Visitor.h"

class Decl;
class Expr;
class FuncDecl;
class Type;

// Emits LLVM 14 IR (typed pointers) for an AST the Checker accepted.
// Expression visitors return LLVM operands. Names: @sc.<name> user symbols,
// @main wrapper, @.init globals, @.str.<n>, %<name>.<n> slots, %t<n>, %L.<what>.<n>.
class Emitter : public Visitor {
    public:
        std::string emit(Program* ast);

        std::any visitProgram(Program* ast, std::any o) override;

        std::any visitEmptyDeclList(EmptyDeclList* ast, std::any o) override;
        std::any visitEmptyStmtList(EmptyStmtList* ast, std::any o) override;
        std::any visitEmptyArrayExprList(EmptyArrayExprList* ast, std::any o) override;
        std::any visitEmptyParaList(EmptyParaList* ast, std::any o) override;
        std::any visitEmptyArgList(EmptyArgList* ast, std::any o) override;

        std::any visitDeclList(DeclList* ast, std::any o) override;
        std::any visitFuncDecl(FuncDecl* ast, std::any o) override;
        std::any visitGlobalVarDecl(GlobalVarDecl* ast, std::any o) override;
        std::any visitLocalVarDecl(LocalVarDecl* ast, std::any o) override;

        std::any visitStmtList(StmtList* ast, std::any o) override;
        std::any visitIfStmt(IfStmt* ast, std::any o) override;
        std::any visitWhileStmt(WhileStmt* ast, std::any o) override;
        std::any visitForStmt(ForStmt* ast, std::any o) override;
        std::any visitBreakStmt(BreakStmt* ast, std::any o) override;
        std::any visitContinueStmt(ContinueStmt* ast, std::any o) override;
        std::any visitReturnStmt(ReturnStmt* ast, std::any o) override;
        std::any visitCompoundStmt(CompoundStmt* ast, std::any o) override;
        std::any visitExprStmt(ExprStmt* ast, std::any o) override;
        std::any visitEmptyCompStmt(EmptyCompStmt* ast, std::any o) override;
        std::any visitEmptyStmt(EmptyStmt* ast, std::any o) override;

        std::any visitIntExpr(IntExpr* ast, std::any o) override;
        std::any visitFloatExpr(FloatExpr* ast, std::any o) override;
        std::any visitBooleanExpr(BooleanExpr* ast, std::any o) override;
        std::any visitStringExpr(StringExpr* ast, std::any o) override;
        std::any visitUnaryExpr(UnaryExpr* ast, std::any o) override;
        std::any visitBinaryExpr(BinaryExpr* ast, std::any o) override;
        std::any visitArrayInitExpr(ArrayInitExpr* ast, std::any o) override;
        std::any visitArrayExprList(ArrayExprList* ast, std::any o) override;
        std::any visitArrayExpr(ArrayExpr* ast, std::any o) override;
        std::any visitVarExpr(VarExpr* ast, std::any o) override;
        std::any visitCallExpr(CallExpr* ast, std::any o) override;
        std::any visitAssignExpr(AssignExpr* ast, std::any o) override;
        std::any visitEmptyExpr(EmptyExpr* ast, std::any o) override;

        std::any visitIntLiteral(IntLiteral* ast, std::any o) override;
        std::any visitFloatLiteral(FloatLiteral* ast, std::any o) override;
        std::any visitBooleanLiteral(BooleanLiteral* ast, std::any o) override;
        std::any visitStringLiteral(StringLiteral* ast, std::any o) override;
        std::any visitIdent(Ident* ast, std::any o) override;
        std::any visitOperator(Operator* ast, std::any o) override;

        std::any visitParaList(ParaList* ast, std::any o) override;
        std::any visitParaDecl(ParaDecl* ast, std::any o) override;

        std::any visitArgList(ArgList* ast, std::any o) override;
        std::any visitArg(Arg* ast, std::any o) override;

        std::any visitVoidType(VoidType* ast, std::any o) override;
        std::any visitBooleanType(BooleanType* ast, std::any o) override;
        std::any visitIntType(IntType* ast, std::any o) override;
        std::any visitFloatType(FloatType* ast, std::any o) override;
        std::any visitStringType(StringType* ast, std::any o) override;
        std::any visitArrayType(ArrayType* ast, std::any o) override;
        std::any visitErrorType(ErrorType* ast, std::any o) override;

        std::any visitSimpleVar(SimpleVar* ast, std::any o) override;

    private:
        struct Function {
            std::ostringstream allocas;   // hoisted to the entry block
            std::ostringstream body;
            int temps = 0;
            int labels = 0;
            std::string block = "entry";  // current block
            bool terminated = false;      // it ended in br/ret
        };

        struct Variable {
            std::string address;
            bool isArrayParam = false;    // address is the pointer itself
        };

        struct Loop {
            std::string continueLabel;
            std::string breakLabel;
        };

        // arrays become element pointers
        std::string llvmType(const Type* t) const;
        // [N x T]
        std::string storageType(const Type* t) const;
        int arraySize(const Type* t) const;

        std::string newTemp();
        std::string label(const std::string& what, int n) const;

        void emitInstr(const std::string& instr);
        void terminate(const std::string& instr);
        void branchTo(const std::string& label);
        // falls through from an unterminated block
        void startBlock(const std::string& label);

        std::string valueOf(Expr* e);
        std::string arrayBase(const Decl* d);
        std::string elementAddress(ArrayExpr* ast);
        std::string symbolName(const Decl* d) const;
        std::string zeroValue(const Type* t) const;
        void storeInitialiser(const Decl* d, Expr* init);

        std::ostringstream header;        // globals, strings, declarations
        std::ostringstream functions;
        Function init;
        Function* fn = nullptr;
        FuncDecl* currentFunction = nullptr;
        FuncDecl* mainDecl = nullptr;

        std::map<const Decl*, Variable> variables;
        std::vector<Loop> loops;
        std::set<const Decl*> builtins;
        int strings = 0;
        int slots = 0;
};
