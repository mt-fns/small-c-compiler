# Parser Progress

## Grammar::Syntactic::SmallC

### +Syntax::TopLevel -> Michael

- [x] `top-level ::= { top-level-elem }`
- [x] `top-level-elem ::= fun-definition | decl-stmt`

### +Syntax::Functions -> Tet

- [x] `fun-definition ::= fun-signature compound-stmt`
- [ ] `fun-signature ::= tyy-decl identifier '(' [ tyyid-pair-list ] ')'`

### +Syntax::Declarations -> Coco

- [ ] `decl-stmt ::= tyy-decl init-list ';'`
- [ ] `init-list ::= init-decl { ',' init-decl }`
- [ ] `init-decl ::= declarator [ '=' initialiser ]`
- [ ] `declarator ::= identifier [ '[' [ int-const ] ']' ]`
- [ ] `initialiser ::= expression | '{' expr-list '}'`

### +Syntax::Statements -> Prashant

- [ ] `compound-stmt ::= '{' { decl-stmt } { statement } '}'`
- [ ] `statement ::= compound-stmt | if-stmt | for-stmt | while-stmt | break-stmt | continue-stmt | return-stmt | expr-stmt`
- [ ] `if-stmt ::= kw-if '(' expression ')' statement [ kw-else statement ]`
- [ ] `for-stmt ::= kw-for '(' [ expression ] ';' [ expression ] ';' [ expression ] ')' statement`
- [ ] `while-stmt ::= kw-while '(' expression ')' statement`
- [ ] `break-stmt ::= kw-break ';'`
- [ ] `continue-stmt ::= kw-continue ';'`
- [ ] `return-stmt ::= kw-return [ expression ] ';'`
- [ ] `expr-stmt ::= [ expression ] ';'`

### +Syntax::Expression -> Michael

- [ ] `expr-list ::= expression { ',' expression }`
- [ ] `expression ::= assign-expr`
- [ ] `assign-expr ::= logor-expr [ '=' assign-expr ]`

### +Syntax::Binary-Expression -> Michael

- [x] `logor-expr ::= logand-expr { "||" logand-expr }`
- [x] `logand-expr ::= eqop-expr { "&&" eqop-expr }`
- [x] `eqop-expr ::= relop-expr { ( "==" | "!=" ) relop-expr }`
- [x] `relop-expr ::= add-expr { ( '<' | "<=" | '>' | ">=" ) add-expr }`
- [x] `add-expr ::= mult-expr { ( '+' | '-' ) mult-expr }`
- [x] `mult-expr ::= unary { ( '*' | '/' ) unary }`

### +Syntax::Unary-Expression -> Tet

- [ ] `unary ::= '+' unary | '-' unary | '!' unary | primary`

### +Syntax::Primary -> Prashant

- [ ] `primary ::= prim-expr | prim-ident | prim-literal`
- [ ] `prim-expr ::= '(' expression ')'`
- [ ] `prim-ident ::= identifier [ '(' [ expr-list ] ')' | '[' expression ']' ]`
- [ ] `prim-literal ::= int-const | float-const | str-const`

### +Syntax::Types -> Coco

- [x] `tyyid-pair-list ::= tyyid-pair { ',' tyyid-pair }`
- [ ] `tyyid-pair ::= tyy-decl declarator`
- [ ] `tyy-decl ::= kw-void | kw-int | kw-float`

## Grammar::Lexical::SmallC

### +Lexical::Keywords

- [x] `kw-break ::= "break"`
- [x] `kw-continue ::= "continue"`
- [x] `kw-else ::= "else"`
- [x] `kw-float ::= "float"`
- [x] `kw-for ::= "for"`
- [x] `kw-if ::= "if"`
- [x] `kw-int ::= "int"`
- [x] `kw-return ::= "return"`
- [x] `kw-void ::= "void"`
- [x] `kw-while ::= "while"`

### +Lexical::LiteralTokens

- [x] `int-const ::= digit { digit }`
- [x] `float-const ::= [ int-const ] '.' int-const`
- [x] `str-const ::= '"' { character } '"'`
- [x] `identifier ::= ( letter | '_' ) { letter | digit | '_' }`
- [x] `letter ::= 'a' | 'b' | ... | 'z' | 'A' | 'B' | ... | 'Z'`
- [x] `digit ::= '0' | '1' | '2' | '3' | '4' | '5' | '6' | '7' | '8' | '9'`
- [x] `character ::= printable | char-escape`
- [x] `printable ::= ' ' | '!' | '#' | ... | '|' | '}' | '~'`
- [x] `char-escape ::= '\' escapable`
- [x] `escapable ::= 'n' | 'a' | 'b' | 't' | 'f' | 'r' | 'v' | '\' | "'" | '"' | '?' | '0'`
- [x] `comment ::= "//" { any-char } "\n" | "/*" { any-char } "*/"`
