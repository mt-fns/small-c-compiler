#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <string>

#include "Checker.h"
#include "Colour.h"
#include "Emitter.h"
#include "ErrorReporter.h"
#include "Parser.h"
#include "Recogniser.h"
#include "Scanner.h"
#include "Source.h"
#include "SyntaxError.h"
#include "Token.h"

#include "ASTs/Program.h"

namespace fs = std::filesystem;

namespace {

void usage() {
    std::cout << "\n[Usage: compiler [--tokens] [--recognise] filename.c [-o program]]\n"
                 "  writes filename.ll; with -o, also builds a program from it with clang\n"
                 "  --tokens     print every token the scanner reads\n"
                 "  --recognise  only check the syntax with the recogniser, as tests/recogniser expects\n";
    std::exit(1);
}

void fail(const std::string& message) {
    std::cout << colour::error() << "[Error]: " << colour::reset() << message << '\n';
    std::cout << "Compilation was unsuccessful.\n";
    std::exit(1);
}

std::string shellQuote(const std::string& s) {
    std::string out = "'";
    for (char c : s) {
        out += c == '\'' ? std::string("'\\''") : std::string(1, c);
    }
    return out + "'";
}

}

int main(int argc, char* argv[]) {
    std::cout << colour::bold() << "Small C Compiler" << colour::reset() << "\n\n";

    std::string inputFilename;
    std::string programFilename;
    bool showTokens = false;
    bool recogniseOnly = false;
    for (int i = 1; i < argc; i++) {
        std::string arg = argv[i];
        if (arg == "--tokens") {
            showTokens = true;
        } else if (arg == "--recognise") {
            recogniseOnly = true;
        } else if (arg == "-o" && i + 1 < argc) {
            programFilename = argv[++i];
        } else if (inputFilename.empty() && arg[0] != '-') {
            inputFilename = arg;
        } else {
            usage();
        }
    }
    if (inputFilename.empty()) {
        std::cout << colour::error() << "[Error]: " << colour::reset() << "no input file\n";
        usage();
    }

    if (showTokens) {
        std::cout << colour::note() << "[Running Scanner]" << colour::reset() << '\n';
        Source source(inputFilename);
        ErrorReporter reporter;
        Scanner scanner(source, reporter);
        scanner.enableDebugging();
        while (scanner.getToken().kind != Token::END_OF_FILE) {}
        std::cout << '\n';
    }

    ErrorReporter reporter;
    Source source(inputFilename);
    Scanner scanner(source, reporter);

    if (recogniseOnly) {
        std::cout << colour::note() << "[Running Recogniser]" << colour::reset() << '\n';
        try {
            Recogniser(scanner, reporter).parseTopLevel();
        } catch (const SyntaxError&) {
            // already reported by the recogniser
        }
        if (reporter.getNumErrors() != 0) {
            fail("syntax errors");
        }
        std::cout << "Compilation was successful.\n";
        return 0;
    }

    std::cout << colour::note() << "[Running Parser]" << colour::reset() << '\n';
    std::unique_ptr<Program> program;
    try {
        Parser parser(scanner, reporter);
        program = parser.parseTopLevel();
    } catch (const SyntaxError&) {
        // already reported by the parser
    }
    if (!program || reporter.getNumErrors() != 0) {
        fail("syntax errors");
    }

    std::cout << colour::note() << "[Running Checker]" << colour::reset() << '\n';
    Checker(reporter).check(program.get());
    if (reporter.getNumErrors() != 0) {
        fail("type errors");
    }

    std::cout << colour::note() << "[Running Code Generator]" << colour::reset() << '\n';
    std::string llFilename = fs::path(inputFilename).replace_extension(".ll").string();
    std::string ir = Emitter().emit(program.get());
    std::ofstream(llFilename) << ir;
    std::cout << "Wrote " << llFilename << '\n';

    if (!programFilename.empty()) {
        std::string command = "clang -Wno-override-module " + shellQuote(llFilename) + " " + shellQuote(SCC_RUNTIME) +
                              " -o " + shellQuote(programFilename);
        if (std::system(command.c_str()) != 0) {
            fail("clang could not build " + programFilename + " from " + llFilename);
        }
        std::cout << "Built " << programFilename << '\n';
    }

    std::cout << "Compilation was successful.\n";
    return 0;
}
