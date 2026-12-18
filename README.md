# Small C Compiler

**scc** compiles Small C, a subset of C, into LLVM IR, and builds a native program from it with clang.

- Grammar: [EBNF.md](EBNF.md)
- Type rules and error codes: [TYPE_RULES.md](TYPE_RULES.md)

## Requirements

- CMake 3.20 or later
- A C++20 compiler, such as g++ 11 or clang 14
- clang 14 (to build programs from the generated IR)

On Ubuntu 22.04:

```sh
sudo apt install build-essential cmake clang
```

The compiler writes LLVM 14 IR with typed pointers (`i32*`). LLVM 17 and later reject it, so use clang 14.

## Build

From the repository root:

```sh
cmake -S . -B build
cmake --build build
```

This builds the compiler, `build/compiler`, and the test programs.

## Compile and run a program

```sh
./build/compiler examples/hello_gcd.c -o hello_gcd
./hello_gcd
```

This writes `examples/hello_gcd.ll` (the LLVM IR) and builds the `hello_gcd` program from it.
Without `-o`, the compiler only writes the `.ll` file.

The program's exit code is the value `main` returns.

## See each stage

Add these flags to see what the compiler produces at each stage:

| Flag | Shows |
| --- | --- |
| `--tokens` | every token the scanner reads |
| `--ast` | the AST after type checking: types, `i2f` conversions, renamed operators, and what each name refers to |
| `--ll` | the generated LLVM IR |
| `--all` | all three |
| `--recognise` | only checks the syntax, with the recogniser |

For example:

```sh
./build/compiler --ast --ll examples/hello_gcd.c
```

### Sample `--ast` output

For this program, `average.c`:

```c
float average(int a, int b) {
    return (a + b) / 2.0;
}

int main() {
    putFloatLn(average(3, 4));
    return 0;
}
```

`./build/compiler --ast average.c` prints:

![Coloured --ast output for average.c: a tree of the program with each expression's type, the i2f conversion and renamed operators the checker added, and links from each name to its declaration](docs/ast-output.svg)

## Run the tests

After building:

```sh
./build/parser_tests
./build/checker_tests
./build/codegen_tests
tests/recogniser/run_tests.sh
```

To run only some tests, pass part of their names, e.g. `./build/checker_tests binary calls`.

## Built-in functions

Every program can use these, without declaring them:

| Function | Does |
| --- | --- |
| `getInt()`, `getFloat()` | read a number from input (0 if there isn't one) |
| `putInt(i)`, `putIntLn(i)` | print an int |
| `putFloat(f)`, `putFloatLn(f)` | print a float, e.g. `2.0`, `0.1` |
| `putBool(b)`, `putBoolLn(b)` | print `true` or `false` |
| `putString(s)`, `putStringLn(s)` | print a string literal |
| `putLn()` | print a newline |

The `Ln` versions print a newline after the value.

## Project layout

| Path | Contents |
| --- | --- |
| `src/Scanner.cpp`, `src/Parser.cpp` | turn source text into an AST |
| `src/Checker.cpp` | identification and type checking |
| `src/Emitter.cpp` | turns the checked AST into LLVM IR |
| `src/Visualiser.cpp` | the `--ast` and `--ll` views |
| `src/compiler.cpp` | the `compiler` command |
| `runtime/runtime.c` | the built-in functions, linked into every program |
| `tests/` | tests for each stage |
| `examples/` | example programs |
