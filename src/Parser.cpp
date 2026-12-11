#include "Parser.h"
#include "Position.h"
#include "SyntaxError.h"
#include "Token.h"

#include "ASTs/DeclList.h"
#include "ASTs/EmptyDeclList.h"
#include "ASTs/FuncDecl.h"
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

std::unique_ptr<Operator> Parser::acceptOperator() {
    return nullptr;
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

static std::unique_ptr<Type> copyType(const Type& t) {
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
    std::unique_ptr<Type> tCopy = copyType(tAST);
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
    return nullptr;
}

std::unique_ptr<Stmt> Parser::parseStatement() {
    return nullptr;
}

std::unique_ptr<Stmt> Parser::parseIfStmt() {
    return nullptr;
}

std::unique_ptr<Stmt> Parser::parseForStmt() {
    return nullptr;
}

std::unique_ptr<Stmt> Parser::parseWhileStmt() {
    return nullptr;
}

std::unique_ptr<Stmt> Parser::parseBreakStmt() {
    return nullptr;
}

std::unique_ptr<Stmt> Parser::parseContinueStmt() {
    return nullptr;
}

std::unique_ptr<Stmt> Parser::parseReturnStmt() {
    return nullptr;
}

std::unique_ptr<Stmt> Parser::parseExprStmt() {
    return nullptr;
}

std::unique_ptr<ASTList<Expr>> Parser::parseExprList() {
    return nullptr;
}

std::unique_ptr<ASTList<Arg>> Parser::parseArgList() {
    return nullptr;
}

std::unique_ptr<Expr> Parser::parseExpression() {
    return nullptr;
}

std::unique_ptr<Expr> Parser::parseAssignExpr() {
    return nullptr;
}

std::unique_ptr<Expr> Parser::parseLogOrExpr() {
    return nullptr;
}

std::unique_ptr<Expr> Parser::parseLogAndExpr() {
    return nullptr;
}

std::unique_ptr<Expr> Parser::parseEqOpExpr() {
    return nullptr;
}

std::unique_ptr<Expr> Parser::parseRelopExpr() {
    return nullptr;
}

std::unique_ptr<Expr> Parser::parseAddExpr() {
    return nullptr;
}

std::unique_ptr<Expr> Parser::parseMultExpr() {
    return nullptr;
}

std::unique_ptr<Expr> Parser::parseUnary() {
    return nullptr;
}

std::unique_ptr<Expr> Parser::parsePrimary() {
    return nullptr;
}

std::unique_ptr<Expr> Parser::parsePrimExpr() {
    return nullptr;
}

std::unique_ptr<Expr> Parser::parsePrimIdent() {
    return nullptr;
}

std::unique_ptr<Expr> Parser::parsePrimLiteral() {
    return nullptr;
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
    return nullptr;
}

std::unique_ptr<IntLiteral> Parser::parseIntConst() {
    return nullptr;
}

std::unique_ptr<FloatLiteral> Parser::parseFloatConst() {
    return nullptr;
}

std::unique_ptr<StringLiteral> Parser::parseStrConst() {
    return nullptr;
}
