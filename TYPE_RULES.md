# Small C type rules

These are Small C's type rules, taken from the VC Language Definition. Each section describes one kind of construct in plain English, then gives pseudocode for the checker's visitor method. `src/Checker.cpp` implements them. It also does identification in the same pass, which is left out here: every identifier's `decl` is assumed to already point at its declaration, or to be null if the name was undeclared (identification reported that already).

## General rules

- **Every expression has a type.** The checker works it out from the expression's parts, stores it in `ast->type`, and returns it.
- **Don't pile on errors.** If any part of an expression already has the `error` type, give the whole expression `error` too and report nothing new.
- **Report once, then move on.** When a rule fails, report its error code and give the expression the `error` type.

## Types

- A variable can be `int`, `float`, an `int` array or a `float` array.
- A function can return `void`, `int` or `float`.
- Comparisons (`<`, `==`, ...) and logical operators (`&&`, `||`, `!`) produce a `boolean`. Small C has no `boolean` keyword, so you can't declare a boolean variable. Booleans only exist inside expressions, mainly as conditions.
- A string literal like `"hi"` has type `string`. It can only be passed to `putString` or `putStringLn`.
- `error` is given by the checker to anything ill-typed. Programmers never write it.

## Helpers used by every rule

A "slot" is anywhere a value is stored or passed: the left side of `=`, a variable's initialiser, a function parameter, or a function's return value. `coerce` decides whether a value can go into a slot, and converts it if it needs to. It is the only conversion rule in the language: an `int` can become a `float`, and nothing else converts.

```text
isNumber(t):
    return t is int or t is float

coerce(slotType, expr):                    // expr must already be checked, so expr.type is set
    if not slotType.assignable(expr.type):
        return false                       // e.g. float into int is never allowed
    if slotType is float and expr.type is int:
        replace expr in the AST with  i2f(expr)   // a UnaryExpr with operator "i2f", type float
    return true
```

`assignable` is what each `Type` class says it accepts:

- An `error` value is accepted by every scalar slot, and an `error` slot accepts anything, so the checker stays quiet after an earlier error.
- `int`, `float`, `boolean`, `string` and `void` accept their own type. `string` only matters for `putString` and `putStringLn`. No slot is ever `void`, because #3 and `checkReturn` catch that first.
- `float` also accepts `int`. This is the one case where `coerce` inserts an `i2f`.
- An array slot accepts nothing, not even `error`. Rules that can see an array, like `checkArgument`, test for arrays before they call `coerce`.
- Everything else is rejected, e.g. a `float` into an `int`.

`coerce` is `Checker::coerce` in `src/Checker.cpp`. It takes the `std::unique_ptr<Expr>&` that holds the expression, so that it can swap in the `i2f` node.

## Built-in functions

These are always available and are checked like any other function:

| Function | Takes | Returns |
| --- | --- | --- |
| `getInt` | nothing | `int` |
| `getFloat` | nothing | `float` |
| `putInt`, `putIntLn` | an `int` | nothing (`void`) |
| `putFloat`, `putFloatLn` | a `float` | nothing |
| `putBool`, `putBoolLn` | a `boolean` | nothing |
| `putString`, `putStringLn` | a string literal | nothing |
| `putLn` | nothing | nothing |

## The program -> Michael

The program must have a function called `main`, and `main` must return `int`.

```text
checkProgram(program):
    check every declaration in the program
    main = the function named "main", if there is one
    if there is no main:
        report #0
    else if main's return type is not int:
        report #1
```

## Declarations -> Coco

A variable or parameter can't be `void` or a `void` array. An array variable needs a size, written as `[N]` or taken from its initialiser. Array parameters like `int a[]` don't need one.

```text
checkVarDecl(decl):                        // global or local variable
    if decl.type is void:          report #3
    if decl.type is void array:    report #4
    if decl.type is an array with no size and decl has no initialiser:
        report #18
    if decl has an initialiser:
        checkInitialiser(decl)

checkParaDecl(param):
    if param.type is void:         report #3
    if param.type is void array:   report #4
```
 
### Initialisers

A scalar takes a single expression that fits it. An array takes `{...}`, where each element fits the element type and there are no more elements than the size. An array with no size gets its size from the element count.

```text
checkInitialiser(decl):
    if decl.type is a scalar:
        if the initialiser is {...}:
            report #14
            return
        check(initialiser)
        if not coerce(decl.type, initialiser):
            report #6

    else:                                  // decl.type is an array of T, size N (may be missing)
        if the initialiser is not {...}:
            report #15
            return
        for each element e in {...}:
            check(e)
            if not coerce(T, e):
                report #13                 // once per bad element
        count = number of elements
        if N is given and count > N:
            report #16
        if N is missing:
            set N = count in the AST       // replace the EmptyExpr size with an IntExpr
```

## Expressions -> Michael + Prashant

Every `check...` below returns the expression's type and also stores it in `ast->type`.

### Literals -> Prashant

```text
checkIntLiteral:     return int        // 42
checkFloatLiteral:   return float      // 3.5
checkStringLiteral:  return string     // "hi"
```

### Variables -> Prashant

A scalar variable has its declared type. An array name on its own is only allowed as a whole argument to a function, like `f(a)`. A function name can't be used as a variable.

```text
checkVariable(x):
    d = x.decl
    if d is null:
        return error                       // undeclared; identification already reported it
    if d is a function:
        report #11
        return error
    if d.type is an array:
        if x is a whole argument in a function call:
            return d.type
        report #11                         // e.g. a + 1 where a is an array
        return error
    return d.type
```

### Array access `a[i]` -> Prashant

`a` must be an array and `i` must be an `int`. The result has the array's element type.

```text
checkIndex(a[i]):
    indexType = check(i)
    d = a.decl
    if d is null:
        return error
    if d is not an array variable:
        report #12                         // scalar or function used as an array
        return error
    if indexType is not error and indexType is not int:
        report #17
        return error
    return d's element type                // a[i] on a float array is float
```

### Unary operators `+x`, `-x`, `!x` -> Prashant

`+` and `-` need a number and keep its type. `!` needs a `boolean`.

```text
checkUnary(op, e):
    t = check(e)
    if t is error:
        return error

    if op is "+" or "-":
        if not isNumber(t):
            report #10
            return error
        rename op to ("f" if t is float else "i") + op     // e.g. "i-"
        return t

    if op is "!":
        if t is not boolean:
            report #10
            return error
        rename op to "i!"
        return boolean
```

### Binary operators `e1 op e2` -> Michael

- `+ - * /` need two numbers. The result is `float` if either side is `float`, otherwise `int`.
- `< <= > >=` need two numbers and give a `boolean`.
- `== !=` need two numbers or two booleans and give a `boolean`.
- `&& ||` need two booleans and give a `boolean`.

When one side is `int` and the other `float`, the `int` side is converted. Each operator is renamed with an `i` or `f` prefix so the code generator knows which version to use.

```text
checkBinary(e1 op e2):
    t1 = check(e1)
    t2 = check(e2)
    if t1 is error or t2 is error:
        return error

    if op is "&&" or "||":
        if t1 is boolean and t2 is boolean:
            rename op to "i" + op
            return boolean
        report #9
        return error

    if op is "==" or "!=" and t1 is boolean and t2 is boolean:
        rename op to "i" + op
        return boolean

    // every remaining case needs two numbers
    if not isNumber(t1) or not isNumber(t2):
        report #9
        return error

    if t1 is float or t2 is float:
        if t1 is int: replace e1 with i2f(e1)
        if t2 is int: replace e2 with i2f(e2)
        rename op to "f" + op
        resultIfArithmetic = float
    else:
        rename op to "i" + op
        resultIfArithmetic = int

    if op is "+", "-", "*" or "/":
        return resultIfArithmetic
    else:                                  // < <= > >= == !=
        return boolean
```

### Assignment `lhs = rhs` -> Michael

The left side must be a scalar variable or an array element. The right side must fit it. The result has the left side's type, so `a = b = 0` works.

```text
checkAssign(lhs = rhs):
    if lhs is not a variable and not an array element:
        report #7                          // e.g. 3 = x
        check(rhs)
        return error
    if lhs is a variable whose declaration is an array or a function:
        report #7                          // e.g. a = 1 where a is an array
        check(rhs)
        return error

    lt = check(lhs)
    check(rhs)
    if not coerce(lt, rhs):
        report #6
        return error
    return lt
```

### Function calls `f(args)` -> Michael

`f` must be a function, with exactly as many arguments as parameters. Each argument must fit its parameter. An array parameter only accepts an array name with exactly the same element type.

```text
checkCall(f(args)):
    d = f.decl
    if d is null:
        check every argument
        return error
    if d is not a function:
        report #19                         // scalar or array called like a function
        check every argument
        return error

    params = d's parameter list
    if there are more args than params:  report #25
    if there are fewer args than params: report #26

    for each (arg, param) pair, up to the shorter list:
        checkArgument(arg, param)
    check any leftover arguments on their own

    return d's return type

checkArgument(arg, param):
    t = check(arg)                         // an array name is allowed here
    if t is error:
        return
    if param.type is an array:
        if t is not an array, or t's element type differs from param's element type:
            report #27                     // int[] never fits float[]
    else:
        if t is an array or not coerce(param.type, arg):
            report #27
```

## Statements -> Tet

Statements don't have a type; the checker just checks what's inside them. Two pieces of context are needed:

- **The current function**, so `return` knows the expected type. Pass it down through `o`.
- **`loopDepth`**, a counter of how many loops the checker is inside. Keep it as a member variable, starting at 0.

### Conditions

The condition of an `if`, `while` or `for` must be a `boolean`, so `while (1)` is an error, as in VC. A `for` may leave its condition empty, as in `for (;;)`. The first and third parts of a `for` can be any type.

```text
checkIf(if (cond) thenStmt else elseStmt):
    t = check(cond)
    if t is not error and t is not boolean:
        report #20
    check(thenStmt)
    check(elseStmt)                        // if there is one

checkWhile(while (cond) body):
    t = check(cond)
    if t is not error and t is not boolean:
        report #22
    loopDepth = loopDepth + 1
    check(body)
    loopDepth = loopDepth - 1

checkFor(for (init; cond; update) body):
    check(init)                            // any type, may be empty
    if cond is not empty:
        t = check(cond)
        if t is not error and t is not boolean:
            report #21
    check(update)                          // any type, may be empty
    loopDepth = loopDepth + 1
    check(body)
    loopDepth = loopDepth - 1
```

### break and continue

`break` and `continue` must be inside a `while` or `for`.

```text
checkBreak:
    if loopDepth == 0:
        report #23

checkContinue:
    if loopDepth == 0:
        report #24
```

### return

A `void` function must use `return;`. Any other function must use `return e;` where `e` fits its return type.

```text
checkReturn(return e, currentFunction):
    R = currentFunction's return type
    if e is empty:
        if R is not void:
            report #8                      // return; in an int or float function
        return
    check(e)
    if R is void:
        report #8                          // return e; in a void function
    else if not coerce(R, e):
        report #8
```

### Other statements

```text
checkExprStmt(e;):
    check(e)                               // any type is fine

checkCompoundStmt({ decls stmts }):
    check each declaration, then each statement, in order
```

### Optional checks

- A statement directly after a `return` in the same block: report **#30**.
- A non-`void` function that can reach its end without a `return`: report **#31**.

## Error codes

Each reported message must contain the text below. Extra detail, such as the identifier's name, can follow it.

| Code | Message | Checked in |
| --- | --- | --- |
| #0 | `main function is missing` | `checkProgram` |
| #1 | `return type of main is not int` | `checkProgram` |
| #3 | `identifier declared void` | `checkVarDecl`, `checkParaDecl` |
| #4 | `identifier declared void[]` | `checkVarDecl`, `checkParaDecl` |
| #6 | `incompatible type for =` | `checkAssign`, `checkInitialiser` |
| #7 | `invalid lvalue in assignment` | `checkAssign` |
| #8 | `incompatible type for return` | `checkReturn` |
| #9 | `incompatible type for this binary operator` | `checkBinary` |
| #10 | `incompatible type for this unary operator` | `checkUnary` |
| #11 | `attempt to use an array/function as a scalar` | `checkVariable` |
| #12 | `attempt to use a scalar/function as an array` | `checkIndex` |
| #13 | `wrong type for element in array initialiser` | `checkInitialiser` |
| #14 | `invalid initialiser: array initialiser for scalar` | `checkInitialiser` |
| #15 | `invalid initialiser: scalar initialiser for array` | `checkInitialiser` |
| #16 | `excess elements in array initialiser` | `checkInitialiser` |
| #17 | `array subscript is not an integer` | `checkIndex` |
| #18 | `array size missing` | `checkVarDecl` |
| #19 | `attempt to reference a scalar/array as a function` | `checkCall` |
| #20 | `if conditional is not boolean` | `checkIf` |
| #21 | `for conditional is not boolean` | `checkFor` |
| #22 | `while conditional is not boolean` | `checkWhile` |
| #23 | `break must be in a while/for` | `checkBreak` |
| #24 | `continue must be in a while/for` | `checkContinue` |
| #25 | `too many actual parameters` | `checkCall` |
| #26 | `too few actual parameters` | `checkCall` |
| #27 | `wrong type for actual parameter` | `checkArgument` |
| #30 | `statement(s) not reached` (optional) | statement lists |
| #31 | `missing return statement` (optional) | function bodies |

\#2 (identifier redeclared) and #5 (identifier undeclared) belong to identification. #28 and #29 are reserved.
