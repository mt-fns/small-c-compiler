#pragma once

#include <memory>
#include <vector>

class FuncDecl;
class Type;

// The primitive types and built-in functions. They are created once and live for
// the whole run, so the AST can keep pointing at them after checking.
namespace StdEnvironment {
    Type* intType();
    Type* floatType();
    Type* booleanType();
    Type* stringType();
    Type* voidType();
    Type* errorType();

    const std::vector<std::unique_ptr<FuncDecl>>& functions();
}
