#pragma once

// Prints an AST as a one-line string such as
//     BinaryExpr(UnaryExpr(i2f, IntExpr(1)), f+, FloatExpr(2.0))
// so tests can compare whole trees. Shared by the parser and checker tests.

#include <any>
#include <initializer_list>
#include <string>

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

namespace tree_printer {

using namespace std::string_literals;

class TreePrinter : public Visitor {
    public:
        std::string print(AST* ast) {
            return ast ? std::any_cast<std::string>(ast->visit(*this, {})) : "null"s;
        }

        std::any visitProgram(Program* ast, std::any) override { return node("Program", {ast->FL.get()}); }

        std::any visitEmptyDeclList(EmptyDeclList*, std::any) override { return "EmptyDeclList"s; }
        std::any visitEmptyStmtList(EmptyStmtList*, std::any) override { return "EmptyStmtList"s; }
        std::any visitEmptyArrayExprList(EmptyArrayExprList*, std::any) override { return "EmptyArrayExprList"s; }
        std::any visitEmptyParaList(EmptyParaList*, std::any) override { return "EmptyParaList"s; }
        std::any visitEmptyArgList(EmptyArgList*, std::any) override { return "EmptyArgList"s; }

        std::any visitDeclList(DeclList* ast, std::any) override { return node("DeclList", {ast->getHead(), ast->getNext()}); }
        std::any visitStmtList(StmtList* ast, std::any) override { return node("StmtList", {ast->getHead(), ast->getNext()}); }
        std::any visitArrayExprList(ArrayExprList* ast, std::any) override { return node("ArrayExprList", {ast->getHead(), ast->getNext()}); }
        std::any visitParaList(ParaList* ast, std::any) override { return node("ParaList", {ast->getHead(), ast->getNext()}); }
        std::any visitArgList(ArgList* ast, std::any) override { return node("ArgList", {ast->getHead(), ast->getNext()}); }

        std::any visitFuncDecl(FuncDecl* ast, std::any) override { return node("FuncDecl", {ast->T.get(), ast->I.get(), ast->PL.get(), ast->S.get()}); }
        std::any visitGlobalVarDecl(GlobalVarDecl* ast, std::any) override { return node("GlobalVarDecl", {ast->T.get(), ast->I.get(), ast->E.get()}); }
        std::any visitLocalVarDecl(LocalVarDecl* ast, std::any) override { return node("LocalVarDecl", {ast->T.get(), ast->I.get(), ast->E.get()}); }
        std::any visitParaDecl(ParaDecl* ast, std::any) override { return node("ParaDecl", {ast->T.get(), ast->I.get()}); }

        std::any visitIfStmt(IfStmt* ast, std::any) override { return node("IfStmt", {ast->E.get(), ast->S1.get(), ast->S2.get()}); }
        std::any visitWhileStmt(WhileStmt* ast, std::any) override { return node("WhileStmt", {ast->E.get(), ast->S.get()}); }
        std::any visitForStmt(ForStmt* ast, std::any) override { return node("ForStmt", {ast->E1.get(), ast->E2.get(), ast->E3.get(), ast->S.get()}); }
        std::any visitBreakStmt(BreakStmt*, std::any) override { return "BreakStmt"s; }
        std::any visitContinueStmt(ContinueStmt*, std::any) override { return "ContinueStmt"s; }
        std::any visitReturnStmt(ReturnStmt* ast, std::any) override { return node("ReturnStmt", {ast->E.get()}); }
        std::any visitCompoundStmt(CompoundStmt* ast, std::any) override { return node("CompoundStmt", {ast->DL.get(), ast->SL.get()}); }
        std::any visitExprStmt(ExprStmt* ast, std::any) override { return node("ExprStmt", {ast->E.get()}); }
        std::any visitEmptyCompStmt(EmptyCompStmt*, std::any) override { return "EmptyCompStmt"s; }
        std::any visitEmptyStmt(EmptyStmt*, std::any) override { return "EmptyStmt"s; }

        std::any visitIntExpr(IntExpr* ast, std::any) override { return node("IntExpr", {ast->IL.get()}); }
        std::any visitFloatExpr(FloatExpr* ast, std::any) override { return node("FloatExpr", {ast->FL.get()}); }
        std::any visitBooleanExpr(BooleanExpr* ast, std::any) override { return node("BooleanExpr", {ast->BL.get()}); }
        std::any visitStringExpr(StringExpr* ast, std::any) override { return node("StringExpr", {ast->SL.get()}); }
        std::any visitUnaryExpr(UnaryExpr* ast, std::any) override { return node("UnaryExpr", {ast->O.get(), ast->E.get()}); }
        std::any visitBinaryExpr(BinaryExpr* ast, std::any) override { return node("BinaryExpr", {ast->E1.get(), ast->O.get(), ast->E2.get()}); }
        std::any visitArrayInitExpr(ArrayInitExpr* ast, std::any) override { return node("ArrayInitExpr", {ast->IL.get()}); }
        std::any visitArrayExpr(ArrayExpr* ast, std::any) override { return node("ArrayExpr", {ast->V.get(), ast->E.get()}); }
        std::any visitVarExpr(VarExpr* ast, std::any) override { return node("VarExpr", {ast->V.get()}); }
        std::any visitCallExpr(CallExpr* ast, std::any) override { return node("CallExpr", {ast->I.get(), ast->AL.get()}); }
        std::any visitAssignExpr(AssignExpr* ast, std::any) override { return node("AssignExpr", {ast->E1.get(), ast->E2.get()}); }
        std::any visitEmptyExpr(EmptyExpr*, std::any) override { return "EmptyExpr"s; }
        std::any visitArg(Arg* ast, std::any) override { return node("Arg", {ast->E.get()}); }
        std::any visitSimpleVar(SimpleVar* ast, std::any) override { return node("SimpleVar", {ast->I.get()}); }

        std::any visitIntLiteral(IntLiteral* ast, std::any) override { return ast->spelling; }
        std::any visitFloatLiteral(FloatLiteral* ast, std::any) override { return ast->spelling; }
        std::any visitBooleanLiteral(BooleanLiteral* ast, std::any) override { return ast->spelling; }
        std::any visitStringLiteral(StringLiteral* ast, std::any) override { return ast->spelling; }
        std::any visitIdent(Ident* ast, std::any) override { return ast->spelling; }
        std::any visitOperator(Operator* ast, std::any) override { return ast->spelling; }

        std::any visitVoidType(VoidType*, std::any) override { return "void"s; }
        std::any visitBooleanType(BooleanType*, std::any) override { return "boolean"s; }
        std::any visitIntType(IntType*, std::any) override { return "int"s; }
        std::any visitFloatType(FloatType*, std::any) override { return "float"s; }
        std::any visitStringType(StringType*, std::any) override { return "string"s; }
        std::any visitArrayType(ArrayType* ast, std::any) override { return node("ArrayType", {ast->T.get(), ast->E.get()}); }
        std::any visitErrorType(ErrorType*, std::any) override { return "error"s; }

    private:
        std::string node(const std::string& name, std::initializer_list<AST*> children) {
            std::string s = name + "(";
            bool first = true;
            for (AST* child : children) {
                s += (first ? "" : ", ") + print(child);
                first = false;
            }
            return s + ")";
        }
};

}  // namespace tree_printer

using tree_printer::TreePrinter;
