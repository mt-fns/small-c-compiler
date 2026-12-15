#include "StdEnvironment.h"

#include <string>

#include "Position.h"
#include "ASTs/BooleanType.h"
#include "ASTs/EmptyParaList.h"
#include "ASTs/EmptyStmt.h"
#include "ASTs/ErrorType.h"
#include "ASTs/FloatType.h"
#include "ASTs/FuncDecl.h"
#include "ASTs/Ident.h"
#include "ASTs/IntType.h"
#include "ASTs/ParaDecl.h"
#include "ASTs/ParaList.h"
#include "ASTs/StringType.h"
#include "ASTs/VoidType.h"

namespace {

std::unique_ptr<FuncDecl> stdFunc(Type* resultType, const std::string& id, Type* paramType) {
    Position pos;
    std::unique_ptr<ASTList<Decl>> params = std::make_unique<EmptyParaList>(pos);
    if (paramType) {
        auto param = std::make_unique<ParaDecl>(paramType->cloneType(), std::make_unique<Ident>("", pos), pos);
        params = std::make_unique<ParaList>(std::move(param), std::move(params), pos);
    }
    return std::make_unique<FuncDecl>(resultType->cloneType(), std::make_unique<Ident>(id, pos), std::move(params), std::make_unique<EmptyStmt>(pos), pos);
}

}

Type* StdEnvironment::intType() {
    static IntType type{Position()};
    return &type;
}

Type* StdEnvironment::floatType() {
    static FloatType type{Position()};
    return &type;
}

Type* StdEnvironment::booleanType() {
    static BooleanType type{Position()};
    return &type;
}

Type* StdEnvironment::stringType() {
    static StringType type{Position()};
    return &type;
}

Type* StdEnvironment::voidType() {
    static VoidType type{Position()};
    return &type;
}

Type* StdEnvironment::errorType() {
    static ErrorType type{Position()};
    return &type;
}

const std::vector<std::unique_ptr<FuncDecl>>& StdEnvironment::functions() {
    static const std::vector<std::unique_ptr<FuncDecl>> functions = [] {
        std::vector<std::unique_ptr<FuncDecl>> fs;
        fs.push_back(stdFunc(intType(), "getInt", nullptr));
        fs.push_back(stdFunc(voidType(), "putInt", intType()));
        fs.push_back(stdFunc(voidType(), "putIntLn", intType()));
        fs.push_back(stdFunc(floatType(), "getFloat", nullptr));
        fs.push_back(stdFunc(voidType(), "putFloat", floatType()));
        fs.push_back(stdFunc(voidType(), "putFloatLn", floatType()));
        fs.push_back(stdFunc(voidType(), "putBool", booleanType()));
        fs.push_back(stdFunc(voidType(), "putBoolLn", booleanType()));
        fs.push_back(stdFunc(voidType(), "putString", stringType()));
        fs.push_back(stdFunc(voidType(), "putStringLn", stringType()));
        fs.push_back(stdFunc(voidType(), "putLn", nullptr));
        return fs;
    }();
    return functions;
}
