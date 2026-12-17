#pragma once

#include <any>
#include <memory>

#include "ErrorReporter.h"
#include "Position.h"
#include "SymbolTable.h"

#include "ASTs/Visitor.h"

class Decl;
class Expr;
class Type;

// Performs identification and type checking in one depth-first pass over the AST.
// Every Ident is linked to its declaration, every expression is given a type,
// int-to-float coercions are inserted and overloaded operators are renamed.
class Checker : public Visitor {
    public:
        Checker(ErrorReporter& reporter);

        void check(Program* ast);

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
        void declare(Ident* ident, Decl* decl);

        // reports #3 or #4 and returns false if decl is declared void or void[]
        bool checkDeclType(Decl* decl);

        void checkVarDecl(Decl* ast, std::unique_ptr<Expr>& init, std::any o);

        void checkCondition(Expr* cond, const char* message, std::any o);

        // reports #27 if arg does not fit param; inserts i2f when needed
        void checkArgument(Arg* arg, Decl* param, std::any o);

        // returns false if expr cannot be assigned to slot; inserts i2f when needed
        bool coerce(Type* slot, std::unique_ptr<Expr>& expr);

        std::unique_ptr<Expr> i2f(std::unique_ptr<Expr> expr);

        ErrorReporter& reporter;
        SymbolTable idTable;
        int loopDepth = 0;
        Position dummyPos;
};
