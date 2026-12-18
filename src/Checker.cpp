#include "Checker.h"

#include <cstddef>
#include <string>
#include <utility>

#include "ASTs/Type.h"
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
#include "ASTs/BreakStmt.h"
#include "ASTs/CallExpr.h"
#include "ASTs/CompoundStmt.h"
#include "ASTs/ContinueStmt.h"
#include "ASTs/DeclList.h"
#include "ASTs/EmptyArgList.h"
#include "ASTs/EmptyCompStmt.h"
#include "ASTs/EmptyExpr.h"
#include "ASTs/ExprStmt.h"
#include "ASTs/FloatExpr.h"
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
#include "ASTs/UnaryExpr.h"
#include "ASTs/VarExpr.h"
#include "ASTs/WhileStmt.h"

namespace {

const char* const MISSING_MAIN = "*0: main function is missing";
const char* const MAIN_RETURN_TYPE_NOT_INT = "*1: return type of main is not int";
const char* const IDENTIFIER_REDECLARED = "*2: identifier redeclared";
const char* const IDENTIFIER_DECLARED_VOID = "*3: identifier declared void";
const char* const IDENTIFIER_DECLARED_VOID_ARRAY = "*4: identifier declared void[]";
const char* const IDENTIFIER_UNDECLARED = "*5: identifier undeclared";
const char* const INCOMPATIBLE_TYPE_FOR_ASSIGNMENT = "*6: incompatible type for =";
const char* const INVALID_LVALUE_IN_ASSIGNMENT = "*7: invalid lvalue in assignment";
const char* const INCOMPATIBLE_TYPE_FOR_RETURN = "*8: incompatible type for return";
const char* const INCOMPATIBLE_TYPE_FOR_BINARY_OPERATOR = "*9: incompatible type for this binary operator";
const char* const INCOMPATIBLE_TYPE_FOR_UNARY_OPERATOR = "*10: incompatible type for this unary operator";
const char* const ARRAY_FUNCTION_AS_SCALAR = "*11: attempt to use an array/function as a scalar";
const char* const SCALAR_FUNCTION_AS_ARRAY = "*12: attempt to use a scalar/function as an array";
const char* const WRONG_TYPE_FOR_ARRAY_INITIALISER = "*13: wrong type for element in array initialiser";
const char* const INVALID_INITIALISER_ARRAY_FOR_SCALAR = "*14: invalid initialiser: array initialiser for scalar";
const char* const INVALID_INITIALISER_SCALAR_FOR_ARRAY = "*15: invalid initialiser: scalar initialiser for array";
const char* const EXCESS_ELEMENTS_IN_ARRAY_INITIALISER = "*16: excess elements in array initialiser";
const char* const ARRAY_SUBSCRIPT_NOT_INTEGER = "*17: array subscript is not an integer";
const char* const ARRAY_SIZE_MISSING = "*18: array size missing";
const char* const SCALAR_ARRAY_AS_FUNCTION = "*19: attempt to reference a scalar/array as a function";
const char* const IF_CONDITIONAL_NOT_BOOLEAN = "*20: if conditional is not boolean";
const char* const FOR_CONDITIONAL_NOT_BOOLEAN = "*21: for conditional is not boolean";
const char* const WHILE_CONDITIONAL_NOT_BOOLEAN = "*22: while conditional is not boolean";
const char* const BREAK_NOT_IN_LOOP = "*23: break must be in a while/for";
const char* const CONTINUE_NOT_IN_LOOP = "*24: continue must be in a while/for";
const char* const TOO_MANY_ACTUAL_PARAMETERS = "*25: too many actual parameters";
const char* const TOO_FEW_ACTUAL_PARAMETERS = "*26: too few actual parameters";
const char* const WRONG_TYPE_FOR_ACTUAL_PARAMETER = "*27: wrong type for actual parameter";
const char* const STATEMENTS_NOT_REACHED = "*30: statement(s) not reached";

Type* typeOf(const std::any& result) {
    return std::any_cast<Type*>(result);
}

template <typename Node>
std::any setType(Node* ast, Type* type) {
    ast->type = type;
    return type;
}

Decl* declOf(Var* var) {
    return static_cast<Decl*>(static_cast<SimpleVar*>(var)->I->decl);
}

bool isNumber(const Type* t) {
    return t->isIntType() || t->isFloatType();
}

// a name used on its own as an argument, as in f(a)
bool isWholeArgument(const SimpleVar* var) {
    return dynamic_cast<VarExpr*>(var->parent) && dynamic_cast<Arg*>(var->parent->parent);
}

bool isAssignmentTarget(const SimpleVar* var) {
    auto* assign = dynamic_cast<VarExpr*>(var->parent) ? dynamic_cast<AssignExpr*>(var->parent->parent) : nullptr;
    return assign && assign->E1.get() == var->parent;
}

}

Checker::Checker(ErrorReporter& reporter) : reporter{reporter} {
    for (const auto& f : StdEnvironment::functions()) {
        idTable.insert(f->I->spelling, f.get());
    }
}

void Checker::check(Program* ast) {
    ast->visit(*this, {});
}

void Checker::declare(Ident* ident, Decl* decl) {
    if (idTable.retrieveOneLevel(ident->spelling)) {
        reporter.reportError(IDENTIFIER_REDECLARED, ident->spelling, ident->position);
    }
    idTable.insert(ident->spelling, decl);
    ident->visit(*this, {});
}

bool Checker::checkDeclType(Decl* decl) {
    if (decl->T->isVoidType()) {
        reporter.reportError(IDENTIFIER_DECLARED_VOID, decl->I->spelling, decl->I->position);
        return false;
    }
    if (decl->T->isArrayType() && decl->T->getElementType()->isVoidType()) {
        reporter.reportError(IDENTIFIER_DECLARED_VOID_ARRAY, decl->I->spelling, decl->I->position);
        return false;
    }
    return true;
}

void Checker::checkVarDecl(Decl* ast, std::unique_ptr<Expr>& init, std::any o) {
    declare(ast->I.get(), ast);
    if (!checkDeclType(ast)) {
        // still identify names in the initialiser
        if (!init->isEmptyExpr()) {
            init->visit(*this, o);
        }
        return;
    }

    auto* arrayType = dynamic_cast<ArrayType*>(ast->T.get());
    auto* arrayInit = dynamic_cast<ArrayInitExpr*>(init.get());

    if (!arrayType) {
        if (arrayInit) {
            reporter.reportError(INVALID_INITIALISER_ARRAY_FOR_SCALAR, ast->I->spelling, ast->I->position);
            init->visit(*this, o);
        } else if (!init->isEmptyExpr()) {
            init->visit(*this, o);
            if (!coerce(ast->T.get(), init)) {
                reporter.reportError(INCOMPATIBLE_TYPE_FOR_ASSIGNMENT, ast->I->spelling, ast->I->position);
            }
        }
        return;
    }

    if (init->isEmptyExpr()) {
        if (arrayType->E->isEmptyExpr()) {
            reporter.reportError(ARRAY_SIZE_MISSING, ast->I->spelling, ast->I->position);
        }
        return;
    }

    if (!arrayInit) {
        reporter.reportError(INVALID_INITIALISER_SCALAR_FOR_ARRAY, ast->I->spelling, ast->I->position);
        init->visit(*this, o);
        return;
    }

    Type* elemType = arrayType->T.get();
    int count = 0;
    for (ASTList<Expr>* list = arrayInit->IL.get(); !list->isEmpty(); list = list->getNext()) {
        Type* t = typeOf(list->getHead()->visit(*this, o));
        if (!elemType->assignable(t)) {
            reporter.reportError(WRONG_TYPE_FOR_ARRAY_INITIALISER, ast->I->spelling, list->getHead()->position);
        } else if (elemType->isFloatType() && t->isIntType()) {
            list->setHead(i2f(list->releaseHead()));
        }
        count++;
    }
    arrayInit->type = arrayType;

    if (arrayType->E->isEmptyExpr()) {
        arrayType->E = std::make_unique<IntExpr>(std::make_unique<IntLiteral>(std::to_string(count), dummyPos), dummyPos);
        arrayType->E->parent = arrayType;
        arrayType->E->type = StdEnvironment::intType();
    } else if (count > std::stoi(static_cast<IntExpr*>(arrayType->E.get())->IL->spelling)) {
        reporter.reportError(EXCESS_ELEMENTS_IN_ARRAY_INITIALISER, ast->I->spelling, ast->I->position);
    }
}

void Checker::checkCondition(Expr* cond, const char* message, std::any o) {
    Type* t = typeOf(cond->visit(*this, o));
    if (!t->isBooleanType() && !t->isErrorType()) {
        reporter.reportError(message, "", cond->position);
    }
}

bool Checker::coerce(Type* slot, std::unique_ptr<Expr>& expr) {
    if (!slot->assignable(expr->type)) {
        return false;
    }
    if (slot->isFloatType() && expr->type->isIntType()) {
        expr = i2f(std::move(expr));
    }
    return true;
}

std::unique_ptr<Expr> Checker::i2f(std::unique_ptr<Expr> expr) {
    AST* parent = expr->parent;
    auto coercion = std::make_unique<UnaryExpr>(std::make_unique<Operator>("i2f", dummyPos), std::move(expr), dummyPos);
    coercion->type = StdEnvironment::floatType();
    coercion->parent = parent;
    return coercion;
}

// program
// -> declaration 1 -> varDecl
// -> declaration 2 -> funcDecl

std::any Checker::visitProgram(Program* ast, std::any o) {
    Decl* mainDecl = nullptr;

    for (ASTList<Decl>* cur = ast->FL.get(); !cur->isEmpty(); cur = cur->getNext()) {
        Decl* d = cur->getHead();
        d->visit(*this, o);

        if (!mainDecl && d->isFuncDecl() && d->I->spelling == "main") {
            mainDecl = d;
        }
    }

    if (!mainDecl) {
        reporter.reportError(MISSING_MAIN, "", ast->position);
    } else if (!mainDecl->T->isIntType()) {
        reporter.reportError(MAIN_RETURN_TYPE_NOT_INT, "", mainDecl->position);
    }

    return nullptr;
}

// o carries the enclosing FuncDecl* through every statement
std::any Checker::visitCompoundStmt(CompoundStmt* ast, std::any o) {
    idTable.openScope();
    ast->DL->visit(*this, o);
    ast->SL->visit(*this, o);
    idTable.closeScope();
    return nullptr;
}

// for cases where nothing needs to be built because there's nothing in the first place
std::any Checker::visitEmptyCompStmt(EmptyCompStmt*, std::any) {
    return nullptr;
}

std::any Checker::visitStmtList(StmtList* ast, std::any o) {
    Stmt* stmt = ast->getHead();
    stmt->visit(*this, o);

    // case #30: there is still something after a return statement which is not reached
    if (dynamic_cast<ReturnStmt*>(stmt) && !ast->getNext()->isEmpty()) {
        reporter.reportError(STATEMENTS_NOT_REACHED, "", ast->getNext()->getHead()->position);
    }

    ast->getNext()->visit(*this, o);
    return nullptr;
}

// supports only one if and one else (else can be an empty statement)
std::any Checker::visitIfStmt(IfStmt* ast, std::any o) {
    checkCondition(ast->E.get(), IF_CONDITIONAL_NOT_BOOLEAN, o);   // #20
    ast->S1->visit(*this, o);
    ast->S2->visit(*this, o);
    return nullptr;
}

std::any Checker::visitWhileStmt(WhileStmt* ast, std::any o) {
    checkCondition(ast->E.get(), WHILE_CONDITIONAL_NOT_BOOLEAN, o);   // #22
    loopDepth++;
    ast->S->visit(*this, o);
    loopDepth--;
    return nullptr;
}

// for(;;) is allowed
std::any Checker::visitForStmt(ForStmt* ast, std::any o) {
    ast->E1->visit(*this, o);
    if (!ast->E2->isEmptyExpr()) {
        checkCondition(ast->E2.get(), FOR_CONDITIONAL_NOT_BOOLEAN, o);   // #21
    }
    ast->E3->visit(*this, o);
    loopDepth++;
    ast->S->visit(*this, o);
    loopDepth--;
    return nullptr;
}

std::any Checker::visitBreakStmt(BreakStmt* ast, std::any) {
    if (loopDepth == 0) {
        reporter.reportError(BREAK_NOT_IN_LOOP, "", ast->position);
    }
    return nullptr;
}

std::any Checker::visitContinueStmt(ContinueStmt* ast, std::any) {
    if (loopDepth == 0) {
        reporter.reportError(CONTINUE_NOT_IN_LOOP, "", ast->position);
    }
    return nullptr;
}

std::any Checker::visitReturnStmt(ReturnStmt* ast, std::any o) {
    Type* returnType = std::any_cast<FuncDecl*>(o)->T.get();

    if (ast->E->isEmptyExpr()) {
        if (!returnType->isVoidType()) {
            reporter.reportError(INCOMPATIBLE_TYPE_FOR_RETURN, "", ast->position);
        }
        return nullptr;
    }

    Type* t = typeOf(ast->E->visit(*this, o));
    if (t->isErrorType()) {
        return nullptr;
    }
    if (returnType->isVoidType() || !coerce(returnType, ast->E)) {
        reporter.reportError(INCOMPATIBLE_TYPE_FOR_RETURN, "", ast->position);
    }
    return nullptr;
}

std::any Checker::visitExprStmt(ExprStmt* ast, std::any o) {
    ast->E->visit(*this, o);
    return nullptr;
}

// potentially might add the behaviour where it errors out on a stmt not reachable
std::any Checker::visitEmptyStmt(EmptyStmt*, std::any) {
    return nullptr;
}

// indicates nothingness so exists and does nothing lol
std::any Checker::visitEmptyStmtList(EmptyStmtList*, std::any) {
    return nullptr;
}

// error type keeps uses of it quiet
std::any Checker::visitEmptyExpr(EmptyExpr* ast, std::any) {
    return setType(ast, StdEnvironment::errorType());
}

std::any Checker::visitIntExpr(IntExpr* ast, std::any o) {
    // A literal visitor returns its type; the expression node owns the type
    // annotation used by the remaining checker and the code generator.
    return setType(ast, typeOf(ast->IL->visit(*this, o)));
}

std::any Checker::visitFloatExpr(FloatExpr* ast, std::any o) {
    return setType(ast, typeOf(ast->FL->visit(*this, o)));
}

std::any Checker::visitBooleanExpr(BooleanExpr* ast, std::any) {
    return setType(ast, StdEnvironment::booleanType());
}

std::any Checker::visitStringExpr(StringExpr* ast, std::any o) {
    return setType(ast, typeOf(ast->SL->visit(*this, o)));
}

std::any Checker::visitUnaryExpr(UnaryExpr* ast, std::any o) {
    Type* t = typeOf(ast->E->visit(*this, o));
    if (t->isErrorType()) {
        return setType(ast, StdEnvironment::errorType());
    }

    const std::string op = ast->O->spelling;

    if (op == "+" || op == "-") {
        if (!isNumber(t)) {
            reporter.reportError(INCOMPATIBLE_TYPE_FOR_UNARY_OPERATOR, op, ast->position);
            return setType(ast, StdEnvironment::errorType());
        }
        ast->O->spelling = (t->isFloatType() ? "f" : "i") + op;
        return setType(ast, t);
    }

    if (op == "!") {
        if (!t->isBooleanType()) {
            reporter.reportError(INCOMPATIBLE_TYPE_FOR_UNARY_OPERATOR, op, ast->position);
            return setType(ast, StdEnvironment::errorType());
        }
        ast->O->spelling = "i!";
        return setType(ast, StdEnvironment::booleanType());
    }

    // The grammar currently admits only +, - and !. Keep malformed ASTs from
    // silently treating an unknown operator as logical negation.
    reporter.reportError(INCOMPATIBLE_TYPE_FOR_UNARY_OPERATOR, op, ast->position);
    return setType(ast, StdEnvironment::errorType());
}

std::any Checker::visitBinaryExpr(BinaryExpr* ast, std::any o) {
    Type* t1 = typeOf(ast->E1->visit(*this, o));
    Type* t2 = typeOf(ast->E2->visit(*this, o));
    if (t1->isErrorType() || t2->isErrorType()) {
        return setType(ast, StdEnvironment::errorType());
    }   

    const std::string& op = ast->O->spelling;

    if (op == "&&" || op == "||") {
        if (t1->isBooleanType() && t2->isBooleanType()) {
            ast->O->spelling = "i" + op;                             
            return setType(ast, StdEnvironment::booleanType());
        }
        reporter.reportError(INCOMPATIBLE_TYPE_FOR_BINARY_OPERATOR, op, ast->position);
        return setType(ast, StdEnvironment::errorType());
    }

    if ((op == "==" || op == "!=") && t1->isBooleanType() && t2->isBooleanType()) {
        ast->O->spelling = "i" + op;
        return setType(ast, StdEnvironment::booleanType());
    }

    if (!isNumber(t1) || !isNumber(t2)) {
        reporter.reportError(INCOMPATIBLE_TYPE_FOR_BINARY_OPERATOR, op, ast->position);
        return setType(ast, StdEnvironment::errorType());
    }

    bool isArithmetic = op == "+" || op == "-" || op == "*" || op == "/";

    Type* resultIfArithmetic;
    if (t1->isFloatType() || t2->isFloatType()) {
        if (t1->isIntType()) {
            ast->E1 = i2f(std::move(ast->E1));
        }
        if (t2->isIntType()) {
            ast->E2 = i2f(std::move(ast->E2));
        }
        ast->O->spelling = "f" + op;
        resultIfArithmetic = StdEnvironment::floatType();
    } else {
        ast->O->spelling = "i" + op;
        resultIfArithmetic = StdEnvironment::intType();
    }

    if (isArithmetic) {
        return setType(ast, resultIfArithmetic);
    }
    return setType(ast, StdEnvironment::booleanType());   // < <= > >= == !=
}

std::any Checker::visitArrayInitExpr(ArrayInitExpr* ast, std::any o) {
    ast->IL->visit(*this, o);
    return setType(ast, StdEnvironment::errorType());
}

std::any Checker::visitArrayExprList(ArrayExprList* ast, std::any o) {
    ast->getHead()->visit(*this, o);
    ast->getNext()->visit(*this, o);
    return nullptr;
}

std::any Checker::visitEmptyArrayExprList(EmptyArrayExprList*, std::any) {
    return nullptr;
}

std::any Checker::visitArrayExpr(ArrayExpr* ast, std::any o) {
    Type* indexType = typeOf(ast->E->visit(*this, o));

    // visit the Ident, not the SimpleVar, to avoid #11
    auto* var = static_cast<SimpleVar*>(ast->V.get());
    var->I->visit(*this, o);
    Decl* d = declOf(var);
    if (!d) {
        return setType(ast, StdEnvironment::errorType());
    }
    if (d->isFuncDecl() || !d->T->isArrayType()) {
        reporter.reportError(SCALAR_FUNCTION_AS_ARRAY, var->I->spelling, var->position);
        return setType(ast, StdEnvironment::errorType());
    }
    var->type = d->T.get();

    if (!indexType->isErrorType() && !indexType->isIntType()) {
        reporter.reportError(ARRAY_SUBSCRIPT_NOT_INTEGER, var->I->spelling, ast->E->position);
        return setType(ast, StdEnvironment::errorType());
    }
    return setType(ast, d->T->getElementType());
}

std::any Checker::visitVarExpr(VarExpr* ast, std::any o) {
    return setType(ast, typeOf(ast->V->visit(*this, o)));
}

std::any Checker::visitAssignExpr(AssignExpr* ast, std::any o) {
    auto* varExpr = dynamic_cast<VarExpr*>(ast->E1.get());
    auto* arrayExpr = dynamic_cast<ArrayExpr*>(ast->E1.get());

    if (!varExpr && !arrayExpr) {
        reporter.reportError(INVALID_LVALUE_IN_ASSIGNMENT, "", ast->E1->position);
        ast->E2->visit(*this, o);
        return setType(ast, StdEnvironment::errorType());
    }

    if (varExpr) {
        // link early to spot arrays and functions; visiting E1 reports #5
        Ident* id = static_cast<SimpleVar*>(varExpr->V.get())->I.get();
        id->decl = idTable.retrieve(id->spelling);
        Decl* d = declOf(varExpr->V.get());
        if (d && (d->isFuncDecl() || d->T->isArrayType())) {
            reporter.reportError(INVALID_LVALUE_IN_ASSIGNMENT, d->I->spelling, ast->E1->position);
            ast->E2->visit(*this, o);
            return setType(ast, StdEnvironment::errorType());
        }
    }

    Type* lt = typeOf(ast->E1->visit(*this, o));

    ast->E2->visit(*this, o);
    if (!coerce(lt, ast->E2)) {
        reporter.reportError(INCOMPATIBLE_TYPE_FOR_ASSIGNMENT, "", ast->position);   // #6
        return setType(ast, StdEnvironment::errorType());
    }
    return setType(ast, lt);
}

std::any Checker::visitCallExpr(CallExpr* ast, std::any o) {
    ast->I->visit(*this, o);
    Decl* d = static_cast<Decl*>(ast->I->decl);

    if (!d) {
        for (Arg* arg : ast->AL->toList()) {   // check every argument
            arg->visit(*this, o);
        }
        return setType(ast, StdEnvironment::errorType());
    }

    if (!d->isFuncDecl()) {
        reporter.reportError(SCALAR_ARRAY_AS_FUNCTION, ast->I->spelling, ast->I->position);   // #19
        for (Arg* arg : ast->AL->toList()) {   // check every argument
            arg->visit(*this, o);
        }
        return setType(ast, StdEnvironment::errorType());
    }

    auto* fn = static_cast<FuncDecl*>(d);
    std::vector<Arg*> args = ast->AL->toList();
    std::vector<Decl*> params = fn->PL->toList();

    if (args.size() > params.size()) {
        reporter.reportError(TOO_MANY_ACTUAL_PARAMETERS, ast->I->spelling, ast->position);
    }
    if (args.size() < params.size()) {
        reporter.reportError(TOO_FEW_ACTUAL_PARAMETERS, ast->I->spelling, ast->position);
    }

    std::size_t i;
    for (i = 0; i < args.size() && i < params.size(); i++) {
        checkArgument(args[i], params[i], o);
    }
    // check any leftover arguments on their own
    for (; i < args.size(); i++) {
        args[i]->visit(*this, o);
    }

    return setType(ast, fn->T.get());
}

void Checker::checkArgument(Arg* arg, Decl* param, std::any o) {
    Type* t = typeOf(arg->visit(*this, o)); 
    if (t->isErrorType()) {
        return;
    }

    Type* paramType = param->T.get();
    if (paramType->isArrayType()) {
        // int[] never fits float[]
        if (!t->isArrayType() || !t->getElementType()->equals(paramType->getElementType())) {
            reporter.reportError(WRONG_TYPE_FOR_ACTUAL_PARAMETER, "", arg->position);
        }
    } else {
        if (t->isArrayType() || !coerce(paramType, arg->E)) {
            reporter.reportError(WRONG_TYPE_FOR_ACTUAL_PARAMETER, "", arg->position);
        }
    }
}

std::any Checker::visitFuncDecl(FuncDecl* ast, std::any) {
    declare(ast->I.get(), ast);   // before the body, for recursion

    // params share the body's outer scope, as in C
    std::any fn = ast;   // for return statements
    idTable.openScope();
    ast->PL->visit(*this, fn);
    if (auto* body = dynamic_cast<CompoundStmt*>(ast->S.get())) {
        body->DL->visit(*this, fn);
        body->SL->visit(*this, fn);
    } else {
        ast->S->visit(*this, fn);
    }
    idTable.closeScope();
    return nullptr;
}

std::any Checker::visitDeclList(DeclList* ast, std::any o) {
    ast->getHead()->visit(*this, o);
    ast->getNext()->visit(*this, o);
    return nullptr;
}


std::any Checker::visitEmptyDeclList(EmptyDeclList*, std::any) {
    return nullptr;
}

std::any Checker::visitGlobalVarDecl(GlobalVarDecl* ast, std::any o) {
    checkVarDecl(ast, ast->E, o);
    return nullptr;
}

std::any Checker::visitLocalVarDecl(LocalVarDecl* ast, std::any o) {
    checkVarDecl(ast, ast->E, o);
    return nullptr;
}

std::any Checker::visitParaList(ParaList* ast, std::any o) {
    ast->getHead()->visit(*this, o);
    ast->getNext()->visit(*this, o);
    return nullptr;
}

std::any Checker::visitParaDecl(ParaDecl* ast, std::any) {
    declare(ast->I.get(), ast);
    checkDeclType(ast);
    return nullptr;
}

std::any Checker::visitEmptyParaList(EmptyParaList*, std::any) {
    return nullptr;
}

std::any Checker::visitArgList(ArgList* ast, std::any o) {
    ast->getHead()->visit(*this, o);
    ast->getNext()->visit(*this, o);
    return nullptr;
}

std::any Checker::visitEmptyArgList(EmptyArgList*, std::any) {
    return nullptr;
}

// an argument has the type of its expression
std::any Checker::visitArg(Arg* ast, std::any o) {
    Type* t = typeOf(ast->E->visit(*this, o));
    return setType(ast, t);
}

std::any Checker::visitErrorType(ErrorType*, std::any) {
    return nullptr;
}

std::any Checker::visitBooleanType(BooleanType*, std::any) {
    return nullptr;
}

std::any Checker::visitIntType(IntType*, std::any) {
    return nullptr;
}

std::any Checker::visitFloatType(FloatType*, std::any) {
    return nullptr;
}

std::any Checker::visitStringType(StringType*, std::any) {
    return nullptr;
}

std::any Checker::visitVoidType(VoidType*, std::any) {
    return nullptr;
}

std::any Checker::visitArrayType(ArrayType*, std::any) {
    return nullptr;
}

// identification
std::any Checker::visitIdent(Ident* ast, std::any) {
    ast->decl = idTable.retrieve(ast->spelling);
    if (!ast->decl) {
        reporter.reportError(IDENTIFIER_UNDECLARED, ast->spelling, ast->position);
    }
    return nullptr;
}

std::any Checker::visitBooleanLiteral(BooleanLiteral*, std::any) {
    return nullptr;
}

std::any Checker::visitIntLiteral(IntLiteral*, std::any) {
    return StdEnvironment::intType();
}

std::any Checker::visitFloatLiteral(FloatLiteral*, std::any) {
    return StdEnvironment::floatType();
}

std::any Checker::visitStringLiteral(StringLiteral*, std::any) {
    return StdEnvironment::stringType();
}

std::any Checker::visitOperator(Operator*, std::any) {
    return nullptr;
}

// A scalar variable has its declared type. Arrays are only valid here when the
// whole array is being passed as an argument; functions are never variables.
std::any Checker::visitSimpleVar(SimpleVar* ast, std::any o) {
    ast->I->visit(*this, o);
    Decl* d = declOf(ast);
    if (!d) {
        return setType(ast, StdEnvironment::errorType());
    }

    if (d->isFuncDecl()) {
        reporter.reportError(ARRAY_FUNCTION_AS_SCALAR, ast->I->spelling, ast->position);
        return setType(ast, StdEnvironment::errorType());
    }

    if (d->T->isArrayType() && !isWholeArgument(ast)) {
        reporter.reportError(ARRAY_FUNCTION_AS_SCALAR, ast->I->spelling, ast->position);
        return setType(ast, StdEnvironment::errorType());
    }

    return setType(ast, d->T.get());
}
