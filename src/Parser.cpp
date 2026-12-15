#include "Parser.h"
#include "ASTs/Arg.h"
#include "ASTs/ArgList.h"
#include "ASTs/EmptyArgList.h"
#include "ASTs/ArrayExprList.h"
#include "ASTs/AssignExpr.h"
#include "ASTs/EmptyArrayExprList.h"
#include "ASTs/EmptyExpr.h"
#include "ASTs/Expr.h"
#include "ASTs/IntLiteral.h"
#include "ASTs/Stmt.h"
#include "Position.h"
#include "ASTs/WhileStmt.h"
#include "SyntaxError.h"
#include "Token.h"

#include "ASTs/BinaryExpr.h"
#include "ASTs/DeclList.h"
#include "ASTs/EmptyDeclList.h"
#include "ASTs/FuncDecl.h"
#include "ASTs/ParaList.h"
#include "ASTs/EmptyParaList.h"
#include "ASTs/UnaryExpr.h"
#include "ASTs/CallExpr.h"
#include "ASTs/SimpleVar.h"
#include "ASTs/ArrayExpr.h"
#include "ASTs/VarExpr.h"


#include <bits/types/FILE.h>
#include <memory>
#include <utility>
#include "ASTs/VoidType.h"
#include "ASTs/IntType.h"
#include "ASTs/FloatType.h"
#include "ASTs/EmptyExpr.h"
#include "ASTs/ArrayType.h"


Parser::Parser(Scanner& scanner, ErrorReporter& reporter) :
    scanner{scanner},
    reporter{reporter},
    currentToken{scanner.getToken()} {}

void Parser::match(int tokenExpected) {
    if (currentToken.kind == tokenExpected) {
        accept();
    } else {
        syntacticError("\"%\" expected here", std::string(Token::spell(tokenExpected)));
    }
}

void Parser::accept() {
    previousTokenPosition = currentToken.position;
    if (lookahead.empty()) {
        currentToken = scanner.getToken();
    } else {
        currentToken = lookahead.front();
        lookahead.pop_front();
    }
}

Token Parser::peek(std::size_t n) {
    while (lookahead.size() < n) {
        lookahead.push_back(scanner.getToken());
    }
    return lookahead[n - 1];
}

void Parser::syntacticError(std::string message, std::string token) {
    Position pos = currentToken.position;
    reporter.reportError(message, token, pos);
    throw SyntaxError(message);
}

void Parser::start(Position& position) {
    position.lineStart = currentToken.position.lineStart;
    position.charStart = currentToken.position.charStart;
}

void Parser::finish(Position& position) {
    position.lineFinish = previousTokenPosition.lineFinish;
    position.charFinish = previousTokenPosition.charFinish;
}

void Parser::copyStart(const Position& from, Position& to) {
    to.lineStart = from.lineStart;
    to.charStart = from.charStart;
}

// builds an Operator node from the current token, then moves past it
std::unique_ptr<Operator> Parser::acceptOperator() {
    auto opAST = std::make_unique<Operator>(currentToken.spelling, currentToken.position);
    accept();
    return opAST;
}

std::unique_ptr<ASTList<Decl>> Parser::concatDeclLists(std::unique_ptr<ASTList<Decl>> left, std::unique_ptr<ASTList<Decl>> right) {
    if (left->isEmpty()) {
        return right;
    }

    ASTList<Decl>* cur = left.get();
    while (!cur->getNext()->isEmpty()) {
        cur = cur->getNext();
    }

    cur->setNext(std::move(right));
    return left;
}

std::unique_ptr<Program> Parser::parseTopLevel() {
    Position programPos;
    start(programPos);

    std::unique_ptr<ASTList<Decl>> dlAST = std::make_unique<EmptyDeclList>(dummyPos);

    while (currentToken.kind == Token::VOID ||
           currentToken.kind == Token::INT ||
           currentToken.kind == Token::FLOAT) {
        dlAST = concatDeclLists(std::move(dlAST), parseTopLevelElem());
    }

    finish(programPos);
    match(Token::END_OF_FILE);

    return std::make_unique<Program>(std::move(dlAST), programPos);
}

std::unique_ptr<ASTList<Decl>> Parser::parseTopLevelElem() {
    if (peek(2).kind == Token::LPAREN) {
        std::unique_ptr<Decl> fAST = parseFunDefinition();

        Position funPos = fAST->position;

        return std::make_unique<DeclList>(std::move(fAST), std::make_unique<EmptyDeclList>(dummyPos), funPos);
    }

    return parseDeclStmt(true);
}

std::unique_ptr<Decl> Parser::parseFunDefinition() {
    Position funPos;
    start(funPos);

    std::unique_ptr<Type> tAST;
    std::unique_ptr<Ident> iAST;
    std::unique_ptr<ASTList<Decl>> fplAST;
    parseFunSignature(tAST, iAST, fplAST);

    std::unique_ptr<Stmt> cAST = parseCompoundStmt();

    finish(funPos);

    return std::make_unique<FuncDecl>(std::move(tAST), std::move(iAST), std::move(fplAST), std::move(cAST), funPos);
}

void Parser::parseFunSignature(std::unique_ptr<Type>& tAST, std::unique_ptr<Ident>& iAST, std::unique_ptr<ASTList<Decl>>& fplAST) {
    tAST = parseTyyDecl();
    iAST = parseIdentifier();
    match(Token::LPAREN);
    if (currentToken.kind == Token::VOID || 
        currentToken.kind == Token::INT || 
        currentToken.kind == Token::FLOAT) {
        fplAST = parseTtyidPairList();
    }
    match(Token::RPAREN);
}

// might remove soon
std::unique_ptr<ASTList<Decl>> Parser::parseParaList() {
    Position formalsPos;
    start(formalsPos);

    match(Token::LPAREN);

    // no parameters
    if (currentToken.kind == Token::RPAREN) {
        match(Token::RPAREN);
        finish(formalsPos);
        return std::make_unique<EmptyParaList>(formalsPos);
    }

    std::unique_ptr<ASTList<Decl>> plAST = parseTtyidPairList();
    match(Token::RPAREN);
    return plAST;
}


// tyyid-pair { ',' tyyid-pair }

// int a -> int b -> ... int x -> empty node
std::unique_ptr<ASTList<Decl>> Parser::parseTtyidPairList() {
    Position listPos;
    start(listPos);

    // parse current
    std::unique_ptr<Decl> pAST = parseTtyidPair();

    // then parse the rest of the list
    std::unique_ptr<ASTList<Decl>> restAST;
    if (currentToken.kind == Token::COMMA) {
        match(Token::COMMA);
        restAST = parseTtyidPairList();
    } else {
        // every AST List node we have will have a dummy node at the end 
        // instead of a nullptr. this signifies the end of our parameter list.
        // dummyPos is a fake position node since EmptyParaList doesn't actually 
        // have a source position.
        restAST = std::make_unique<EmptyParaList>(dummyPos);
    }

    finish(listPos);
    return std::make_unique<ParaList>(std::move(pAST), std::move(restAST), listPos);
}



std::unique_ptr<ASTList<Decl>> Parser::parseDeclStmt(bool isGlobal) {
    std::unique_ptr<Type> tAST = parseTyyDecl();
    std::unique_ptr<ASTList<Decl>> dlAST = parseInitList(*tAST, isGlobal);
    match(Token::SEMICOLON);
    return dlAST;
}

std::unique_ptr<ASTList<Decl>> Parser::parseInitList(const Type& tAST, bool isGlobal) {
    Position pos;
    start(pos);
    std::unique_ptr<Decl> dAST = parseInitDecl(tAST, isGlobal);

    std::unique_ptr<ASTList<Decl>> next;
    if (currentToken.kind == Token::COMMA) {
        match(Token::COMMA);
        next = parseInitList(tAST, isGlobal);
    } else {
        next = std::make_unique<EmptyDeclList>(dummyPos);
    }

    finish(pos);
    return std::make_unique<DeclList>(std::move(dAST), std::move(next), pos);
}

static std::unique_ptr<Type> cloneType(const Type& t) {
    if (dynamic_cast<const IntType*>(&t)) {
        return std::make_unique<IntType>(t.position);
    }
    if (dynamic_cast<const FloatType*>(&t)) {
        return std::make_unique<FloatType>(t.position);
    }
    return std::make_unique<VoidType>(t.position);
}


std::unique_ptr<Decl> Parser::parseInitDecl(const Type& tAST, bool isGlobal) {
    Position pos;
    start(pos);
    std::unique_ptr<Type> tCopy = cloneType(tAST);
    std::unique_ptr<Ident> iAST;
    parseDeclarator(tCopy, iAST);
    std::unique_ptr<Expr> eAST;
    if (currentToken.kind == Token::EQ) {
        match(Token::EQ);
        eAST = parseInitialiser();
    } else {
        Position emptyPos;
        eAST = std::make_unique<EmptyExpr>(emptyPos);
    }
    finish(pos);
    if (isGlobal) {
        return std::make_unique<GlobalVarDecl>(std::move(tCopy), std::move(iAST), std::move(eAST), pos);
    }
    return std::make_unique<LocalVarDecl>(std::move(tCopy), std::move(iAST), std::move(eAST), pos);
}

void Parser::parseDeclarator(std::unique_ptr<Type>& tAST, std::unique_ptr<Ident>& iAST) {
    iAST = parseIdentifier();
    if (currentToken.kind == Token::LBRACKET) {
        Position arrPos;
        start(arrPos);
        match(Token::LBRACKET);
        std::unique_ptr<Expr> sizeAST;
        if (currentToken.kind == Token::INTLITERAL) {
            Position litPos = currentToken.position;
            std::string spelling = currentToken.spelling;
            match(Token::INTLITERAL);
            sizeAST = std::make_unique<IntExpr>(std::make_unique<IntLiteral>(spelling, litPos), litPos);
        } else {
            Position emptyPos;
            sizeAST = std::make_unique<EmptyExpr>(emptyPos);
        }
        match(Token::RBRACKET);
        finish(arrPos);
        tAST = std::make_unique<ArrayType>(std::move(tAST), std::move(sizeAST), arrPos);
    }
}

std::unique_ptr<Expr> Parser::parseInitialiser() {
    if (currentToken.kind == Token::LCURLY) {
        Position pos;
        start(pos);
        match(Token::LCURLY);
        std::unique_ptr<ASTList<Expr>> elAST = parseExprList();
        match(Token::RCURLY);
        finish(pos);
        return std::make_unique<ArrayInitExpr>(std::move(elAST), pos);
    }
    return parseExpression();
}


std::unique_ptr<Stmt> Parser::parseCompoundStmt() {
    Position pos;
    start(pos);
    match(Token::LCURLY);
    std::unique_ptr<ASTList<Decl>> dlAST = std::make_unique<EmptyDeclList>(dummyPos);
    while (currentToken.kind == Token::VOID ||
           currentToken.kind == Token::INT ||
           currentToken.kind == Token::FLOAT) {
        dlAST = concatDeclLists(std::move(dlAST), parseDeclStmt(false));
    }
    std::unique_ptr<ASTList<Stmt>> slAST = parseStmtList();

    match(Token::RCURLY);
    finish(pos);

    if (dlAST->isEmpty() && slAST->isEmpty()) {
        return std::make_unique<EmptyCompStmt>(pos);
    }
    return std::make_unique<CompoundStmt>(std::move(dlAST), std::move(slAST), pos);
}

std::unique_ptr<ASTList<Stmt>> Parser::parseStmtList() {
    // no statements left
    if (currentToken.kind == Token::RCURLY ||
        currentToken.kind == Token::END_OF_FILE) {
        return std::make_unique<EmptyStmtList>(dummyPos);
    }

    Position pos;
    start(pos);
    std::unique_ptr<Stmt> sAST = parseStatement();
    std::unique_ptr<ASTList<Stmt>> next = parseStmtList();  // the rest
    finish(pos);
    return std::make_unique<StmtList>(std::move(sAST), std::move(next), pos);
}

std::unique_ptr<Stmt> Parser::parseStatement() {
    switch (currentToken.kind) {
        case Token::LCURLY:   return parseCompoundStmt();
        case Token::IF:       return parseIfStmt();
        case Token::FOR:      return parseForStmt();
        case Token::WHILE:    return parseWhileStmt();
        case Token::BREAK:    return parseBreakStmt();
        case Token::CONTINUE: return parseContinueStmt();
        case Token::RETURN:   return parseReturnStmt();
        default:              return parseExprStmt();
    }
}

std::unique_ptr<Stmt> Parser::parseIfStmt() {
    Position pos;
    start(pos);
    match(Token::IF);
    match(Token::LPAREN);
    std::unique_ptr<Expr> eAST = parseExpression();
    match(Token::RPAREN);
    std::unique_ptr<Stmt> s1AST = parseStatement();

    if (currentToken.kind == Token::ELSE) {
        match(Token::ELSE);
        std::unique_ptr<Stmt> s2AST = parseStatement();
        finish(pos);
        return std::make_unique<IfStmt>(std::move(eAST), std::move(s1AST), std::move(s2AST), pos);
    }

    finish(pos);
    return std::make_unique<IfStmt>(std::move(eAST), std::move(s1AST), pos);
}

std::unique_ptr<Stmt> Parser::parseForStmt() {
    Position pos;
    start(pos);
    match(Token::FOR);
    match(Token::LPAREN);
    std::unique_ptr<Expr> e1AST;
    if (currentToken.kind == Token::SEMICOLON) {
        e1AST = std::make_unique<EmptyExpr>(dummyPos);
    } else {
        e1AST = parseExpression();
    }
    match(Token::SEMICOLON);
    std::unique_ptr<Expr> e2AST;
    if (currentToken.kind == Token::SEMICOLON) {
        e2AST = std::make_unique<EmptyExpr>(dummyPos);
    } else {
        e2AST = parseExpression();
    }
    match(Token::SEMICOLON);
    std::unique_ptr<Expr> e3AST;
    if (currentToken.kind == Token::RPAREN) {   // note: ')' not ';'
        e3AST = std::make_unique<EmptyExpr>(dummyPos);
    } else {
        e3AST = parseExpression();
    }
    match(Token::RPAREN);
    std::unique_ptr<Stmt> sAST = parseStatement();
    finish(pos);
    return std::make_unique<ForStmt>(std::move(e1AST), std::move(e2AST), std::move(e3AST), std::move(sAST), pos);
}

std::unique_ptr<Stmt> Parser::parseWhileStmt() {
    Position pos;
    start(pos);
    match(Token::WHILE);
    match(Token::LPAREN);
    std::unique_ptr<Expr> eAST = parseExpression();
    match(Token::RPAREN);
    std::unique_ptr<Stmt> sAST = parseStatement();
    finish(pos);
    return std::make_unique<WhileStmt>(std::move(eAST), std::move(sAST), pos);
}

std::unique_ptr<Stmt> Parser::parseBreakStmt() {
    Position pos;
    start(pos);
    match(Token::BREAK);
    match(Token::SEMICOLON);
    finish(pos);
    return std::make_unique<BreakStmt>(pos);
}

std::unique_ptr<Stmt> Parser::parseContinueStmt() {
    Position pos;
    start(pos);
    match(Token::CONTINUE);
    match(Token::SEMICOLON);
    finish(pos);
    return std::make_unique<ContinueStmt>(pos);
}

std::unique_ptr<Stmt> Parser::parseReturnStmt() {
    Position pos;
    start(pos);
    match(Token::RETURN);

    std::unique_ptr<Expr> eAST;
    if (currentToken.kind == Token::SEMICOLON) {
        eAST = std::make_unique<EmptyExpr>(dummyPos);
    } else {
        eAST = parseExpression();
    }

    match(Token::SEMICOLON);
    finish(pos);
    return std::make_unique<ReturnStmt>(std::move(eAST), pos);
}

std::unique_ptr<Stmt> Parser::parseExprStmt() {
    Position pos;
    start(pos);

    std::unique_ptr<Expr> eAST;
    if (currentToken.kind == Token::SEMICOLON) {
        eAST = std::make_unique<EmptyExpr>(dummyPos);
    } else {
        eAST = parseExpression();
    }

    match(Token::SEMICOLON);
    finish(pos);
    return std::make_unique<ExprStmt>(std::move(eAST), pos);

}

std::unique_ptr<ASTList<Expr>> Parser::parseExprList() {
    Position pos;
    start(pos);

    std::unique_ptr<Expr> exprAST = parseExpression();
    std::unique_ptr<ASTList<Expr>> restAST;

    if (currentToken.kind == Token::COMMA) {
        match(Token::COMMA);
        restAST = parseExprList();
    } else {
        restAST = std::make_unique<EmptyArrayExprList>(dummyPos);
    }

    finish(pos);
    return std::make_unique<ArrayExprList>(std::move(exprAST), std::move(restAST), pos);
}

// '(' [ expr-list ] ')' of a call -> ArgList / EmptyArgList
std::unique_ptr<ASTList<Arg>> Parser::parseArgList() {
    match(Token::LPAREN);

    std::unique_ptr<ASTList<Arg>> alAST;
    if (currentToken.kind == Token::RPAREN) {
        alAST = std::make_unique<EmptyArgList>(dummyPos);
    } else {
        alAST = parseProperArgList();
    }

    match(Token::RPAREN);
    return alAST;
}

// arg { ',' arg }
std::unique_ptr<ASTList<Arg>> Parser::parseProperArgList() {
    Position pos;
    start(pos);

    std::unique_ptr<Arg> aAST = parseArg();
    std::unique_ptr<ASTList<Arg>> restAST;

    if (currentToken.kind == Token::COMMA) {
        match(Token::COMMA);
        restAST = parseProperArgList();
    } else {
        restAST = std::make_unique<EmptyArgList>(dummyPos);
    }

    finish(pos);
    return std::make_unique<ArgList>(std::move(aAST), std::move(restAST), pos);
}

std::unique_ptr<Arg> Parser::parseArg() {
    Position pos;
    start(pos);

    std::unique_ptr<Expr> eAST = parseExpression();

    finish(pos);
    return std::make_unique<Arg>(std::move(eAST), pos);
}

std::unique_ptr<Expr> Parser::parseExpression() {
    return parseAssignExpr();
}

std::unique_ptr<Expr> Parser::parseAssignExpr() {
    Position pos;
    start(pos);
    std::unique_ptr<Expr> e1 = parseLogOrExpr();
    if (currentToken.kind == Token::EQ) {
        match(Token::EQ);
        std::unique_ptr<Expr> e2 = parseAssignExpr();
        finish(pos);
        return std::make_unique<AssignExpr>(std::move(e1), std::move(e2), pos);
    }       

    finish(pos);
    return e1;
}

std::unique_ptr<Expr> Parser::parseLogOrExpr() {
    Position startPos;
    start(startPos);

    std::unique_ptr<Expr> exprAST = parseLogAndExpr();

    while (currentToken.kind == Token::OROR) {
        std::unique_ptr<Operator> opAST = acceptOperator();
        std::unique_ptr<Expr> e2AST = parseLogAndExpr();

        Position binPos;
        copyStart(startPos, binPos);
        finish(binPos);

        exprAST = std::make_unique<BinaryExpr>(std::move(exprAST), std::move(opAST), std::move(e2AST), binPos);
    }

    return exprAST;
}

std::unique_ptr<Expr> Parser::parseLogAndExpr() {
    Position startPos;
    start(startPos);

    std::unique_ptr<Expr> exprAST = parseEqOpExpr();

    while (currentToken.kind == Token::ANDAND) {
        std::unique_ptr<Operator> opAST = acceptOperator();
        std::unique_ptr<Expr> e2AST = parseEqOpExpr();

        Position binPos;
        copyStart(startPos, binPos);
        finish(binPos);

        exprAST = std::make_unique<BinaryExpr>(std::move(exprAST), std::move(opAST), std::move(e2AST), binPos);
    }

    return exprAST;
}

std::unique_ptr<Expr> Parser::parseEqOpExpr() {
    Position startPos;
    start(startPos);

    std::unique_ptr<Expr> exprAST = parseRelopExpr();

    while (currentToken.kind == Token::EQEQ || currentToken.kind == Token::NOTEQ) {
        std::unique_ptr<Operator> opAST = acceptOperator();
        std::unique_ptr<Expr> e2AST = parseRelopExpr();

        Position binPos;
        copyStart(startPos, binPos);
        finish(binPos);

        exprAST = std::make_unique<BinaryExpr>(std::move(exprAST), std::move(opAST), std::move(e2AST), binPos);
    }

    return exprAST;
}

std::unique_ptr<Expr> Parser::parseRelopExpr() {
    Position startPos;
    start(startPos);

    std::unique_ptr<Expr> exprAST = parseAddExpr();

    while (currentToken.kind == Token::LT || currentToken.kind == Token::LTEQ ||
           currentToken.kind == Token::GT || currentToken.kind == Token::GTEQ) {
        std::unique_ptr<Operator> opAST = acceptOperator();
        std::unique_ptr<Expr> e2AST = parseAddExpr();

        Position binPos;
        copyStart(startPos, binPos);
        finish(binPos);

        exprAST = std::make_unique<BinaryExpr>(std::move(exprAST), std::move(opAST), std::move(e2AST), binPos);
    }

    return exprAST;
}

// add-expr ::= mult-expr { ( '+' | '-' ) mult-expr }
std::unique_ptr<Expr> Parser::parseAddExpr() {
    Position startPos;
    start(startPos);

    std::unique_ptr<Expr> exprAST = parseMultExpr();

    while (currentToken.kind == Token::PLUS || currentToken.kind == Token::MINUS) {
        std::unique_ptr<Operator> opAST = acceptOperator();
        std::unique_ptr<Expr> e2AST = parseMultExpr();

        Position binPos;
        copyStart(startPos, binPos);
        finish(binPos);

        exprAST = std::make_unique<BinaryExpr>(std::move(exprAST), std::move(opAST), std::move(e2AST), binPos);
    }

    return exprAST;
}

// mult-expr ::= unary { ( '*' | '/' ) unary }
std::unique_ptr<Expr> Parser::parseMultExpr() {
    Position startPos;
    start(startPos);

    std::unique_ptr<Expr> exprAST = parseUnary();

    while (currentToken.kind == Token::MULT || currentToken.kind == Token::DIV) {
        std::unique_ptr<Operator> opAST = acceptOperator();
        std::unique_ptr<Expr> e2AST = parseUnary();

        Position binPos;
        copyStart(startPos, binPos);
        finish(binPos);

        exprAST = std::make_unique<BinaryExpr>(std::move(exprAST), std::move(opAST), std::move(e2AST), binPos);
    }

    return exprAST;
}

std::unique_ptr<Expr> Parser::parseUnary() {
    Position unaryPos;
    start(unaryPos);

    if (currentToken.kind == Token::PLUS || 
        currentToken.kind == Token::MINUS || 
        currentToken.kind == Token::NOT
    ) {
        std::unique_ptr<Operator> oAST = acceptOperator();
        std::unique_ptr<Expr> eAST = parseUnary();
        finish(unaryPos);
        return std::make_unique<UnaryExpr>(std::move(oAST), std::move(eAST), unaryPos);

    } else if (
        currentToken.kind == Token::LPAREN ||
        currentToken.kind == Token::ID ||
        currentToken.kind == Token::INTLITERAL ||
        currentToken.kind == Token::FLOATLITERAL ||
        currentToken.kind == Token::STRINGLITERAL
    ) {
        return parsePrimary();

    } else {
        syntacticError("parse error (unary)", currentToken.spelling);
        // no return handled
    }
}

std::unique_ptr<Expr> Parser::parsePrimary() {
    switch (currentToken.kind) {
        case Token::LPAREN:
            return parsePrimExpr();

        case Token::ID:
            return parsePrimIdent();

        case Token::INTLITERAL:
        case Token::FLOATLITERAL:
        case Token::STRINGLITERAL:
            return parsePrimLiteral();

        default:
            syntacticError("parse error (primary)", currentToken.spelling);
            // no return handled
    }
}

std::unique_ptr<Expr> Parser::parsePrimExpr() {    
    match(Token::LPAREN);
    std::unique_ptr<Expr> eAST = parseExpression();
    match(Token::RPAREN);
    return eAST;
}

std::unique_ptr<Expr> Parser::parsePrimIdent() {
    Position pos;
    start(pos);

    std::unique_ptr<Ident> iAST = parseIdentifier();
    Position identPos = iAST->positon;

    if (currentToken.kind == Token::LPAREN) {
        std::unique_ptr<ASTList<Arg>> argAST = parseArgList();
        finish(pos);
        return std::make_unique<CallExpr>(std::move(iAST), std::move(argAST), pos);

    } else if (currentToken.kind == Token::LBRACKET) {
        match(Token::LBRACKET);
        std::unique_ptr<Expr> eAST = parseExpression();
        match(Token::RBRACKET);
        finish(pos);
        std::unique_ptr<Var> vAST = std::make_unique<SimpleVar>(std::move(iAST), identPos);
        return std::make_unique<ArrayExpr>(std::move(vAST), std::move(eAST), pos);
    }

    finish(pos);
    std::unique_ptr<Var> vAST = std::make_unique<SimpleVar>(std::move(iAST), identPos);
    return std::make_unique<VarExpr>(vAST, pos);
}

std::unique_ptr<Expr> Parser::parsePrimLiteral() {
    Position pos;
    start(pos);

    if (currentToken.kind == Token::INTLITERAL) {
        std::unique_ptr<IntLiteral> ilAST = parseIntConst();
        finish(pos);
        return std::make_unique<IntExpr>(std::move(ilAST), pos);
    } else if (currentToken.kind == Token::FLOATLITERAL) {
        std::unique_ptr<FloatLiteral> flAST = parseFloatConst();
        finish(pos);
        return std::make_unique<FloatExpr>(std::move(flAST), pos);
    } else if (currentToken.kind == Token::STRINGLITERAL) {
        std::unique_ptr<StringLiteral> slAST = parseStrConst();
        finish(pos);
        return std::make_unique<StringExpr>(std::move(slAST), pos);
    } else {
        syntacticError("parse error", currentToken.spelling);
    }
}

std::unique_ptr<ASTList<Decl>> Parser::parseTtyidPairList() {
    Position pos;
    start(pos);
    std::unique_ptr<Decl> head = parseTtyidPair();

    std::unique_ptr<ASTList<Decl>> next;
    if (currentToken.kind == Token::COMMA) {
        match(Token::COMMA);
        next = parseTtyidPairList();
    } else {
        Position emptyPos;
        next = std::make_unique<EmptyParaList>(emptyPos);
    }
    finish(pos);
    return std::make_unique<ParaList>(std::move(head), std::move(next), pos);
}

std::unique_ptr<Decl> Parser::parseTtyidPair() {
    Position pos;
    start(pos);
    std::unique_ptr<Type> tAST = parseTyyDecl();
    std::unique_ptr<Ident> iAST;
    parseDeclarator(tAST, iAST);
    finish(pos);
    return std::make_unique<ParaDecl>(std::move(tAST), std::move(iAST), pos);
}

std::unique_ptr<Type> Parser::parseTyyDecl() {
    Position pos;
    start(pos);
    switch (currentToken.kind) {
        case Token::VOID:
            match(Token::VOID);
            finish(pos);
            return std::make_unique<VoidType>(pos);
        case Token::INT:
            match(Token::INT);
            finish(pos);
            return std::make_unique<IntType>(pos);
        case Token::FLOAT:
            match(Token::FLOAT);
            finish(pos);
            return std::make_unique<FloatType>(pos);
        default:
            syntacticError("Failed Parsing Type", currentToken.spelling);
            return nullptr;
    }
}

std::unique_ptr<Ident> Parser::parseIdentifier() {
    Position pos;
    start(pos);
    std::string spelling = currentToken.spelling;

    match(Token::ID);
    finish(pos);

    return std::make_unique<Ident>(spelling, pos);
}

std::unique_ptr<IntLiteral> Parser::parseIntConst() {
    Position pos;
    start(pos);
    std::string spelling = currentToken.spelling;

    match(Token::INTLITERAL);
    finish(pos);

    return std::make_unique<IntLiteral>(spelling, pos);
}

std::unique_ptr<FloatLiteral> Parser::parseFloatConst() {
    Position pos;
    start(pos);
    std::string spelling = currentToken.spelling;

    match(Token::FLOATLITERAL);
    finish(pos);

    return std::make_unique<FloatLiteral>(spelling, pos);
}

std::unique_ptr<StringLiteral> Parser::parseStrConst() {
    Position pos;
    start(pos);
    std::string spelling = currentToken.spelling;

    match(Token::STRINGLITERAL);
    finish(pos);

    return std::make_unique<StringLiteral>(spelling, pos);
}
