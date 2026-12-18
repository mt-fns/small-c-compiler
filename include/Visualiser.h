#pragma once

#include <iostream>
#include <string>

class Program;

// Coloured terminal views (tokens come from Scanner::enableDebugging).
namespace visualiser {
    // with types, i2f nodes, renamed operators and name links
    void printAst(Program* program, std::ostream& out = std::cout);

    void printIr(const std::string& ir, std::ostream& out = std::cout);
}
