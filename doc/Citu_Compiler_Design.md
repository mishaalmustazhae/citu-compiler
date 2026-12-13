---
title: "Citu Compiler: Design Document"
subtitle: "Compiler Construction, Information Technology University, Lahore"
author: "Mishaal Mustazhar (BSCS23198)"
date: "November 2026"
---

# 0. Overview

Citu (also called C2) is a small C-like language that uses Urdu keywords. This document fixes the design that every later module of the compiler follows. It covers:

1. Three example programs written in Citu
2. The complete Citu grammar: lexical rules and syntax rules
3. The data structures used inside each module
4. The format of the intermediate file each module writes
5. Changes made to earlier phases after they were submitted
6. The Git repository: student ID, URL and access

## 0.1 Pipeline and module coordination

The compiler is a chain of **separate programs**. No module passes data to the next one in memory or calls its functions. Each module:

1. reads its input file from the file system,
2. does all of its work,
3. writes its complete output file, and only then
4. starts the next module's executable, giving it the path of that file.

If a module finds an error, it writes what it can, prints the error, exits with status 1, and does **not** start the next module.

| # | Module | Executable | Reads | Writes | Starts next | Status |
|---|---|---|---|---|---|---|
| 1 | Docs and design | n/a | n/a | this document | n/a | Phase 1, done |
| 2a | Lexer | `bin/lexer` | `prog.citu` | `prog.tok` | parser | Phase 2, done |
| 2b | Parser | `bin/parser` | `prog.tok` | `prog.tree`, `prog.ptree`, `prog.trace`, `ll1_table.txt` | semantic | Phase 2, done |
| 3 | Semantic analysis | `bin/semantic` | `prog.tree` | `prog.sym`, `prog.atree` | icg | Phase 3, done |
| 4 | Code generation 1 (intermediate) | `bin/icg` | `prog.atree`, `prog.sym` | `prog.tac`, `prog.ptac` | opt1 (or codegen) | Phase 4, done |
| 5 | Optimizer 1 (machine-independent) | `bin/opt1` | `prog.tac` | `prog.otac`, `prog.potac`, `prog.optlog` | codegen | Phase 5, done |
| 6 | Code generation 2 (target) | `bin/codegen` | `prog.otac` (or `prog.tac`), `prog.sym` | `prog.asm` | opt2 (or assemble) | done |
| 7 | Optimizer 2 (peephole) | `bin/opt2` | `prog.asm` | `prog.oasm` | assemble | done |
| 8 | Create executable | `bin/assemble` | `prog.oasm` | `prog.o`, `prog.objs` | link | done |
| 9 | Linker | `bin/link` | `prog.objs` (`prog.o` + `citurt.o`) | `prog` (executable), `prog.map` | none (last) | done |

The data flow is lexer → parser → semantic → ICG → optimizer 1 → code generator → optimizer 2 → assembler → linker, and it ends with a program you can run. The course builds the code generator before the optimizers, so optimizer 1 writes exactly the same format it reads (`.otac` has the same format as `.tac`). Until optimizer 1 exists, the ICG starts the code generator directly with `prog.tac`, and later stages work the same way.

The `run_next_module()` helper in `src/common/citu.h` does the hand-over. It looks for the next executable in the same `bin/` folder. If that file exists, it replaces the current process with it (`execl`). If it doesn't exist yet, it prints `next module '<name>' not built yet` and stops cleanly. This is how a new module plugs into the chain without changing the earlier ones.

## 0.2 Rules every file follows

To keep the readers and writers simple, every intermediate text file follows the same conventions:

- **Line 1** is a header: `# CITU-<KIND> v1 <key=value ...>`, for example `# CITU-TOKENS v1 source=examples/ex1_sum.citu`.
- Any line starting with `#` is a comment, and readers skip it.
- A data line holds one record. Fields are separated by **one TAB character**. The last field may contain spaces.
- **The last line** is a footer: `# END <counts>`. A reader that never sees this line knows the file was cut short.
- Files go in the output folder (default `out/`) and are named `<stem>.<ext>`, where the stem is the source file's name without its extension.

# 1. Example Programs

The three programs below are in `examples/`. Between them they use every construct of the language. All three are accepted by the Phase 2 lexer and parser, and their outputs are in `examples/output/`.

| Feature | ex1 | ex2 | ex3 |
|---|:-:|:-:|:-:|
| Function with parameters, `wapis` (return) | ✓ | ✓ | ✓ |
| `khali` (void) function |  | ✓ |  |
| Call as a statement / inside an expression | ✓ | ✓ | ✓ |
| `jabtak` (while) | ✓ | ✓ | ✓ |
| `agar` (if) / `magar` (else) |  | ✓ | ✓ |
| `nikal` (break) |  |  | ✓ |
| Global array, array indexing |  | ✓ |  |
| `dhancha` (struct): definition, variable, `.` member access |  |  | ✓ |
| Types int16 / int32 / float / char | int32 | int16 | int32, float, char |
| `+` / `-` expressions, `<` `>` `=` conditions | ✓ | ✓ | ✓ |

## 1.1 Example 1: sum of 1..n (`ex1_sum.citu`)

```
// Example 1: functions, parameters, jabtak (while), arithmetic, wapis (return)
// jama(n) adds 1 + 2 + ... + n

int32 jama(int32 n)
shuro
    int32 i;
    int32 total;
    i meindalo 1;
    total meindalo 0;
    jabtak (i < n + 1)
    shuro
        total meindalo total + i;
        i meindalo i + 1;
    khatam
    wapis total;
khatam

int32 main()
shuro
    int32 result;
    result meindalo jama(10);
    wapis 0;
khatam
```

Citu has no `<=`, so `i <= n` is written as `i < n + 1`. A declaration can't also assign a value, so `int32 i;` and `i meindalo 1;` are two separate statements.

## 1.2 Example 2: marks statistics (`ex2_marks.citu`)

```
// Example 2: global array, khali (void) function, agar / magar (if / else),
// nested blocks. Finds the highest mark and counts passes and fails.

int16 marks[5];

khali bharo()
shuro
    marks[0] meindalo 45;
    marks[1] meindalo 72;
    marks[2] meindalo 38;
    marks[3] meindalo 91;
    marks[4] meindalo 60;
khatam

int16 main()
shuro
    int16 i;
    int16 max;
    int16 pass;
    int16 fail;

    bharo();
    max meindalo marks[0];
    pass meindalo 0;
    fail meindalo 0;
    i meindalo 0;

    jabtak (i < 5)
    shuro
        agar (marks[i] > max)
        shuro
            max meindalo marks[i];
        khatam

        agar (marks[i] > 49)
        shuro
            pass meindalo pass + 1;
        khatam
        magar
        shuro
            fail meindalo fail + 1;
        khatam

        i meindalo i + 1;
    khatam
    wapis max;
khatam
```

## 1.3 Example 3: struct and break (`ex3_point.citu`)

```
// Example 3: dhancha (struct), member access, nikal (break),
// float and char declarations, function call inside an expression.

dhancha Point
shuro
    int32 x;
    int32 y;
khatam;

dhancha Point origin;

int32 farq(int32 a, int32 b)
shuro
    agar (a > b)
    shuro
        wapis a - b;
    khatam
    magar
    shuro
        wapis b - a;
    khatam
khatam

int32 main()
shuro
    dhancha Point p;
    float speed;
    char grade;
    int32 steps;

    p.x meindalo 3;
    p.y meindalo 7;
    steps meindalo 0;

    jabtak (1 = 1)
    shuro
        p.x meindalo p.x + 1;
        steps meindalo steps + 1;
        agar (p.x = p.y)
        shuro
            nikal;
        khatam
    khatam

    speed meindalo 2.5;
    wapis farq(p.x, origin.y) + steps;
khatam
```

## 1.4 Negative tests

`examples/errors/` holds three programs that must be **rejected**:

- `no_braces.citu` has an `agar` whose body is a single statement without `shuro … khatam`. The parser reports `Syntax error (line 9, col 9): expected 'shuro' but found 'x' (Citu requires shuro ... khatam around every block)`. This is the "no if without braces" rule enforced by the grammar.
- `bad_chars.citu` contains `9abc` and `@`. The lexer reports both, writes them as `ERROR` tokens, and does not start the parser.
- `sem_errors.citu` is syntactically valid, so the lexer and parser accept it. It breaks every semantic rule once: the semantic module reports 20 errors and 8 warnings (§3.4.1), each on its own commented line, and does not start the next module.

# 2. Citu Language Grammar

## 2.1 Language rules

These rules come from the language specification. Each one is enforced either by the grammar (G) or by the semantic module (S).

| Rule | Where |
|---|---|
| Keywords are Urdu words: `jabtak` (while), `agar` (if), `magar` (else), `nikal` (break), `wapis` (return), `dhancha` (struct), `khali` (void) | G |
| Assignment uses `meindalo`. `=` is only an equality test. | G |
| `shuro` / `khatam` are Citu's curly braces `{ }`. They are **required** around every function body, loop body, `agar` body and `magar` body, even when the body is a single statement. | G |
| A free-standing `shuro … khatam` block statement is allowed and opens a new scope | G, S |
| A declaration can't assign a value (`int32 x;` then `x meindalo 5;`) | G |
| Only the restricted types are allowed: `int16 int32 uint16 uint32 float char` | G |
| Functions are supported: parameters, return type or `khali`, calls, `wapis` | G |
| Structs (`dhancha`) are supported: definition, variables, `.` member access | G |
| **No classes** and **no do-while**: no rules or keywords exist for them | G |
| A program needs a function named `main` | S |
| `nikal` only inside `jabtak`; `wapis` value must match the function's return type | S |
| Names are declared before use and not redeclared in the same scope | S |

## 2.2 Lexical rules (tokens)

The lexer reads characters and groups them into tokens using the **longest match** rule. A word is read completely and only then looked up in the reserved-word table, so `agarx` is an identifier, not `agar` followed by `x`.

| Token | Pattern / lexemes | Notes |
|---|---|---|
| Keywords | `jabtak agar magar nikal wapis dhancha khali shuro khatam meindalo` | reserved, lower case only |
| Type keywords | `int16 int32 uint16 uint32 float char` | each is its own token |
| `id` | `[A-Za-z_][A-Za-z0-9_]*`, at most 31 characters | anything not reserved |
| `num` | `[0-9]+ ( . [0-9]+ )?` | integer or decimal, e.g. `10`, `2.5` |
| Relational | `<` `>` `=` | `=` compares and never assigns |
| Arithmetic | `+` `-` | |
| Punctuation | `(` `)` `[` `]` `;` `,` `.` | `.` is member access |
| Comment | `//` up to the end of the line, or `/*` … `*/` (may span lines; `//` inside it is ignored) | discarded; newlines inside a block comment still count for line numbers |
| White space | space, tab, CR, newline | discarded; a newline advances the line count |
| End of input | `$` | added by the parser after the last token |

**Lexical errors** (reported with line and column, the source line and a `^` under the column; written to `.tok` as `ERROR`; parser not started):

- a character outside the alphabet, e.g. `@ # $ & ! { }`
- a malformed number: digits immediately followed by letters, e.g. `9abc`
- an identifier longer than 31 characters
- a `/*` comment that is never closed (one error, at the position where it opens)
- a non-ASCII character, such as an Urdu letter typed by accident (one error for the whole multi-byte character)
- an invisible control character, named by its code, e.g. `'\x07'`

```
Lexical error (line 3, col 1): malformed number '9abc'
    9abc @ #
    ^
```

## 2.3 Syntax rules

### Base grammar from the specification

```
Program  -> StmtList
StmtList -> Stmt StmtList | eps
Stmt     -> Decl | While | If | Break | Assign
Decl     -> Type id DeclTail
DeclTail -> [ num ] ; | ;
Type     -> int16 | int32 | uint16 | uint32 | float | char
While    -> jabtak ( Cond ) shuro StmtList khatam
If       -> agar ( Cond ) shuro StmtList khatam
Break    -> nikal ;
Assign   -> id meindalo Expr ;
Cond     -> Expr Rel Expr
Rel      -> < | > | =
Expr     -> Factor ExprT
ExprT    -> + Factor ExprT | - Factor ExprT | eps
Factor   -> id | num | ( Expr )
```

### Complete grammar (base + functions, structs, if-else, blocks)

The rules added after the base grammar require functions, structs and if-else. To add them, the base grammar was extended as follows:

- **Top level.** A program is a list of top-level declarations: global variables, functions and struct definitions. `Type id` starts both a global variable and a function, so it is left-factored into `TopTail`.
- **`Block`.** `shuro StmtList khatam` became its own rule, and every function, loop, `agar` and `magar` body is a `Block`. A missing `shuro` is a syntax error.
- **`Else`.** `magar Block | eps` is attached after the `agar` block. Every block is closed by `khatam`, so there is no dangling-else ambiguity.
- **Statements starting with `id`.** The base `Assign` became `IdStmt -> id IdTail ;`, which is left-factored so that one lookahead token decides between a call `f(...)` and an assignment to `x`, `a[i]` or `p.x`.
- **`Factor`.** A factor can now also be a call, an array element or a struct member (`FactorTail`).

The productions are numbered exactly as the parser numbers them in `ll1_table.txt` and `.trace`:

```
  1. Program    -> TopList
  2. TopList    -> TopDecl TopList
  3. TopList    -> eps
  4. TopDecl    -> Type id TopTail
  5. TopDecl    -> khali id ( Params ) Block
  6. TopDecl    -> dhancha id StructTail
  7. TopTail    -> ( Params ) Block                 function
  8. TopTail    -> DeclTail                         global variable
  9. StructTail -> shuro FieldList khatam ;         struct definition
 10. StructTail -> id ;                             global struct variable
 11. FieldList  -> Type id DeclTail FieldList
 12. FieldList  -> eps
 13. Params     -> Param ParamList
 14. Params     -> eps
 15. ParamList  -> , Param ParamList
 16. ParamList  -> eps
 17. Param      -> Type id
 18. Block      -> shuro StmtList khatam
 19. StmtList   -> Stmt StmtList
 20. StmtList   -> eps
 21. Stmt       -> Decl
 22. Stmt       -> While
 23. Stmt       -> If
 24. Stmt       -> Break
 25. Stmt       -> Return
 26. Stmt       -> IdStmt
 27. Stmt       -> Block
 28. Decl       -> Type id DeclTail
 29. Decl       -> dhancha id id ;                  local struct variable
 30. DeclTail   -> [ num ] ;
 31. DeclTail   -> ;
 32. Type       -> int16
 33. Type       -> int32
 34. Type       -> uint16
 35. Type       -> uint32
 36. Type       -> float
 37. Type       -> char
 38. While      -> jabtak ( Cond ) Block
 39. If         -> agar ( Cond ) Block Else
 40. Else       -> magar Block
 41. Else       -> eps
 42. Break      -> nikal ;
 43. Return     -> wapis RetVal ;
 44. RetVal     -> Expr
 45. RetVal     -> eps
 46. IdStmt     -> id IdTail ;
 47. IdTail     -> ( Args )                         call statement
 48. IdTail     -> Access meindalo Expr             assignment
 49. Access     -> [ Expr ]
 50. Access     -> . id
 51. Access     -> eps
 52. Cond       -> Expr Rel Expr
 53. Rel        -> <
 54. Rel        -> >
 55. Rel        -> =
 56. Expr       -> Factor ExprT
 57. ExprT      -> + Factor ExprT
 58. ExprT      -> - Factor ExprT
 59. ExprT      -> eps
 60. Factor     -> id FactorTail
 61. Factor     -> num
 62. Factor     -> ( Expr )
 63. FactorTail -> ( Args )
 64. FactorTail -> [ Expr ]
 65. FactorTail -> . id
 66. FactorTail -> eps
 67. Args       -> Expr ArgList
 68. Args       -> eps
 69. ArgList    -> , Expr ArgList
 70. ArgList    -> eps
```

**Start symbol:** `Program`. **Non-terminals:** 32. **Terminals:** 30, plus `$`.

## 2.4 The grammar is LL(1)

The grammar has no left recursion. Lists use right recursion, `X -> item X | eps`, and the expression rule keeps the base grammar's `Expr -> Factor ExprT` form. Every choice has been left-factored. The parser does not trust this by hand: it computes FIRST and FOLLOW itself at start-up, fills the table, and refuses to run if any cell gets two productions. The result is **no conflicts**.

FIRST and FOLLOW of the non-terminals where a choice is made (all of them are in `ll1_table.txt`):

| Non-terminal | FIRST | FOLLOW |
|---|---|---|
| TopDecl | dhancha khali *types* | dhancha khali *types* $ |
| TopTail | `(` `[` `;` | dhancha khali *types* $ |
| StructTail | shuro id | dhancha khali *types* $ |
| StmtList | jabtak agar nikal wapis dhancha shuro *types* id ε | khatam |
| Stmt | jabtak agar nikal wapis dhancha shuro *types* id | FIRST(Stmt) ∪ {khatam} |
| Else | magar ε | FIRST(Stmt) ∪ {khatam} |
| IdTail | meindalo `(` `[` `.` | `;` |
| Access | `[` `.` ε | meindalo |
| RetVal | id num `(` ε | `;` |
| ExprT | `+` `-` ε | `)` `]` `;` `,` `<` `>` `=` |
| FactorTail | `(` `[` `.` ε | `)` `]` `;` `,` `+` `-` `<` `>` `=` |
| Args / ArgList | id num `(` ε / `,` ε | `)` |

(*types* = int16 int32 uint16 uint32 float char)

The ε cases are the ones that could clash. In each of them the FOLLOW set doesn't overlap FIRST of the other alternative. For example, `magar` is not in FOLLOW(Else), so `Else -> magar Block` and `Else -> eps` never meet in the same cell.

**LL(1) parsing table.** The full table has 32 rows and 31 columns, so the non-empty cells are listed row by row as `lookahead=production`. Any cell not listed is a syntax error.

```
Program    : dhancha=1 khali=1 int16=1 int32=1 uint16=1 uint32=1 float=1 char=1 $=1
TopList    : dhancha=2 khali=2 int16=2 int32=2 uint16=2 uint32=2 float=2 char=2 $=3
TopDecl    : dhancha=6 khali=5 int16=4 int32=4 uint16=4 uint32=4 float=4 char=4
TopTail    : (=7 [=8 ;=8
StructTail : shuro=9 id=10
FieldList  : khatam=12 int16=11 int32=11 uint16=11 uint32=11 float=11 char=11
Params     : int16=13 int32=13 uint16=13 uint32=13 float=13 char=13 )=14
ParamList  : )=16 ,=15
Param      : int16=17 int32=17 uint16=17 uint32=17 float=17 char=17
Block      : shuro=18
StmtList   : jabtak=19 agar=19 nikal=19 wapis=19 dhancha=19 shuro=19 khatam=20
             int16=19 int32=19 uint16=19 uint32=19 float=19 char=19 id=19
Stmt       : jabtak=22 agar=23 nikal=24 wapis=25 dhancha=21 shuro=27 int16=21
             int32=21 uint16=21 uint32=21 float=21 char=21 id=26
Decl       : dhancha=29 int16=28 int32=28 uint16=28 uint32=28 float=28 char=28
DeclTail   : [=30 ;=31
Type       : int16=32 int32=33 uint16=34 uint32=35 float=36 char=37
While      : jabtak=38
If         : agar=39
Else       : magar=40 jabtak=41 agar=41 nikal=41 wapis=41 dhancha=41 khali=41
             shuro=41 khatam=41 int16=41 int32=41 uint16=41 uint32=41 float=41
             char=41 id=41
Break      : nikal=42
Return     : wapis=43
RetVal     : id=44 num=44 (=44 ;=45
IdStmt     : id=46
IdTail     : meindalo=48 (=47 [=48 .=48
Access     : meindalo=51 [=49 .=50
Cond       : id=52 num=52 (=52
Rel        : <=53 >=54 ==55
Expr       : id=56 num=56 (=56
ExprT      : )=59 ]=59 ;=59 ,=59 +=57 -=58 <=59 >=59 ==59
Factor     : id=60 num=61 (=62
FactorTail : (=63 )=66 [=64 ]=66 ;=66 ,=66 .=65 +=66 -=66 <=66 >=66 ==66
Args       : id=67 num=67 (=67 )=68
ArgList    : )=70 ,=69
```

# 3. Data Structures

## 3.1 Shared definitions (`src/common/citu.h`)

| Structure | Definition | Purpose |
|---|---|---|
| `Sym` | `enum`: 30 terminals, then `T_END` (`$`), then 32 non-terminals | One integer for every grammar symbol. `IS_T(s)` is just `s < NUM_T`, and `NT(s) = s - NUM_T` gives the row of a non-terminal in the parser's tables. |
| `SYM_NAME[]` | `const char*[NUM_SYM]` | Printable name of each symbol. For terminals, this is also the TOKEN text in `.tok`, so the lexer writes it and the parser looks it up (`sym_from_name`). |
| `Token` | `{ Sym sym; char lex[64]; int line, col; }` | One token: its type, the exact source text, and its position. |

## 3.2 Lexer (implemented)

| Structure | Definition | Purpose |
|---|---|---|
| Source buffer | `char *src` (whole file read at once, `\0`-terminated) | The scanner walks it with a pointer `p`, so lookahead is just `p[1]`. |
| Reserved-word table | `const Sym RESERVED[16]` | The 10 keywords and 6 types. A fully read word is compared against `SYM_NAME[RESERVED[k]]`; if nothing matches, it's an `id`. |
| Token list | `Token *toks; int ntoks, cap;` (dynamic array, doubles when full) | All tokens in order. It's written to `.tok` only after the whole file has been scanned. |
| DFA | implicit in code: the first character picks the branch | start → letter → `[A-Za-z0-9_]*` → keyword lookup; start → digit → `[0-9]*` → optional `.digits`; start → `//` → skip to newline; start → symbol → one-character token |
| Error count | `int nerrors` | If it's not zero, the lexer doesn't start the parser. |

## 3.3 Parser (implemented)

| Structure | Definition | Purpose |
|---|---|---|
| Grammar text | `const char *GRAMMAR[]`, one rule per line, e.g. `"Break -> nikal ;"` | Readable source of truth. It's split into productions at start-up. |
| Production | `typedef struct { Sym lhs; int len; Sym rhs[8]; } Prod;` with `Prod G[128]` | `len == 0` means ε. The index + 1 is the production number used everywhere. |
| FIRST | `unsigned char first[NUM_SYM][NUM_T]` plus `nullable[NUM_SYM]` | Bit matrix: `first[X][t] = 1` when `t ∈ FIRST(X)`. Computed by iterating until nothing changes. |
| FOLLOW | `unsigned char follow[NUM_NT][NUM_T]` | `$ ∈ FOLLOW(Program)`, then iterated until nothing changes. |
| LL(1) table | `short table[NUM_NT][NUM_T]` | `table[A][t]` is a production index, or `-1` for error. Filling the same cell twice is reported as a conflict. |
| Token array | `Token *toks` | Rebuilt from the `.tok` file, followed by an extra `$` token. |
| Parse stack | two parallel arrays: `Sym *sst` and `Node **nst` (grows by doubling) | `sst` holds the grammar symbols. `nst[i]` is the tree node that symbol fills in when it is expanded or matched, which lets the tree be built during the top-down parse. Starts as `$ Program`. |
| Parse tree node | `typedef struct Node { Sym sym; int prod; char lex[64]; int line, col; int nkids; struct Node *kid[8]; } Node;` | An n-ary tree. A non-terminal stores the production that expanded it and one child per right-hand-side symbol. A terminal stores its lexeme and position. A node with `nkids == 0` that isn't a terminal is an ε expansion. |

**Parsing algorithm:** let `X` be the top of the stack and `a` the current token. If both are `$`, accept. If `X` is a terminal, it must equal `a`: copy the lexeme into its node, then pop and advance. If `X` is a non-terminal, look up `p = table[X][a]` (error if it's -1), create one child node per symbol in `G[p].rhs`, pop `X`, and push the right-hand side in reverse.

**Error recovery.** The parser doesn't stop at the first syntax error. It reports it and carries on, so one run lists every error (at most 20). Any error still means REJECTED: no `.tree` is written and the semantic module isn't started.

1. **Missing `;`:** the parser is inside an expression tail (`ExprT`, `FactorTail`, `IdTail`, `Access`, `RetVal`) or expects `;`, and the token can start a statement or is `khatam`. It reports `missing ';' after line N` at the end of the previous token, then repairs the error by acting as if the `;` were there: it pops the stack down to the `;` it was heading for and drops it, without reading any input.
2. **Anything else, panic mode:** it skips tokens until a synchronising token: `;` (consumed), `khatam`, a statement keyword (`jabtak agar nikal wapis dhancha` or a type), or `$`. A whole `shuro … khatam` block met while skipping is skipped as one piece, so its `khatam` isn't mistaken for the end of the enclosing block. Then it pops the stack until the top can go on with the current token: an equal terminal, a non-terminal with a table entry for it (normally `StmtList`), or `$`.
3. **No progress:** if the next error happens at the same input position, one token is dropped, so recovery can never loop.

**Messages.** These are the special wordings for common mistakes:
- `missing ';' after line N`
- `expected 'shuro' but found 'x' (Citu requires shuro ... khatam around every block)`
- `expected a value (a name, a number or '(') but found ';'`
- `'magar' must come straight after the khatam of an 'agar' block`
- `unexpected end of file (a 'khatam' may be missing)`
- `expected 'T' but found 'x'` when exactly one token fits

Otherwise the parser lists every token that would have fitted. For `tests/parser/many_errors.citu`:

```
Syntax error (line 5, col 17): missing ';' after line 5
Syntax error (line 7, col 9): expected 'shuro' but found 'x' (Citu requires shuro ... khatam around every block)
Syntax error (line 8, col 21): expected a value (a name, a number or '(') but found ';'
[parser] REJECTED with 3 syntax error(s)
```

## 3.4 Semantic analysis (implemented, Module 3)

| Structure | Definition | Purpose |
|---|---|---|
| Tree node | `typedef struct Node { Sym sym; int is_t, prod; char lex[64]; int line, col; int nkids; struct Node *kid[8]; char type[48]; int symid; } Node;` | The parser's node plus two annotation fields, `type` and `symid`, which are written out as `.atree`. |
| Tree reader | a stack `Node *stack[512]` indexed by depth | Rebuilds the tree from `.tree`: the parent of a line at depth d is `stack[d-1]`. |
| Type | `typedef struct { Base base; int array_len; int struct_id; } Type;` where `Base = ERR, CHAR, INT16, UINT16, INT32, UINT32, FLOAT, VOID, STRUCT, INTLIT, FLOATLIT` | `array_len` is 0 for a scalar. `INTLIT`/`FLOATLIT` are the types of number literals, which fit any integer/float type. `ERR` stops one error from causing a chain of follow-on errors. |
| Symbol | `typedef struct Symbol { int id; char name[32]; Kind kind; Type type; int scope, line, col, offset, size, uses, func; struct Symbol *next; } Symbol;` with `Kind = VAR, PARAM, FUNC` | One declared name. `next` chains entries in the same hash bucket. `uses` counts reads and writes, for the unused-variable warning. `func` indexes the function table. |
| Scope | `typedef struct { int id, parent, level; char kind[8]; char owner[32]; Symbol *bucket[211]; } Scope;` | Hash table with separate chaining (211 buckets, djb2 hash). The kind is `global`, `func` or `block`, and `owner` is the enclosing function. |
| Scope stack | `int sstack[64]; int stop;` | Lookup walks from the innermost scope outwards. A function pushes a `func` scope that holds its parameters and the top level of its body. Every other `Block` (loop, `agar`, `magar`, bare `shuro … khatam`) pushes a `block` scope. |
| Struct table | `typedef struct { char name[32]; int nfields; Symbol *field[32]; int size, align, line; } StructDef;` | Struct names live here, in their own namespace (like C struct tags). Fields hold types and offsets. |
| Function table | `typedef struct { char name[32]; Type ret; int nparams; Type param[16]; int symid, framesize, has_return, line; } FuncSig;` | Checks argument count and types at calls, and `wapis` against the return type. |
| Offsets | `int g_off, f_off` | The next free byte in the global data area and in the current function's frame. Each variable is aligned to its own size (at most 4 bytes). |
| Loop depth, current function | `int loop_depth, cur_func` | `nikal` is an error when `loop_depth` is 0. `wapis` is checked against `funcs[cur_func]`. |
| Diagnostics | `char diag[512][200]` plus error and warning counts | Printed to stderr and also kept as `#` comment lines in `.sym`. |

**Type sizes (bytes):** int16 = 2, uint16 = 2, int32 = 4, uint32 = 4, float = 4, char = 1. An array is `len × element size`. A struct is the sum of its fields, each aligned to its own size, and the total is rounded up to the largest field alignment.

**Two passes.** Pass 1 records every struct definition and function signature, so a function can be called before its definition and can call itself. Pass 2 walks the program in source order: it declares globals as it meets them and checks each function body with the scope stack. Variables must be declared before they are used.

### 3.4.1 Semantic rules checked

| # | Check | Severity |
|---|---|---|
| 1 | Name declared twice in the same scope (variable, parameter, function, global). A name in an inner block may shadow an outer one. | error |
| 2 | Use of an undeclared variable, or a call to an undeclared function | error |
| 3 | Struct defined twice, two fields with the same name, struct with no fields | error |
| 4 | Variable of an unknown struct type, or of a struct defined later in the file | error |
| 5 | Array size not a whole number, or outside 1..65535 | error |
| 6 | Indexing something that is not an array; using an array without an index; float index | error |
| 7 | `.field` on something that is not a struct; struct has no such field; whole struct used as a value or assigned | error |
| 8 | Calling something that is not a function; a function used as a variable | error |
| 9 | Wrong number of arguments | error |
| 10 | `khali` (void) function used inside an expression | error |
| 11 | `wapis` with a value in a `khali` function; `wapis;` with no value in a non-`khali` function | error |
| 12 | `nikal` outside a `jabtak` loop | error |
| 13 | No function named `main` | error |
| 14 | A non-`khali` function that can reach its end without `wapis` ("does not return a value on every path") | error |
| 15 | Float value stored into an integer (assignment, argument, return) | warning |
| 16 | Wider integer stored into a narrower one (e.g. int32 into int16), or a literal that doesn't fit (e.g. 70000 into int16) | warning |
| 17 | Variable declared but never used; `main` taking parameters | warning |
| 18 | Unreachable statement: the first statement right after a `wapis` or `nikal` in the same list | warning |
| 19 | A local scalar variable read before anything is assigned to it, in source order (once per variable; parameters, globals, arrays and structs are not checked) | warning |

**Return paths (rule 14).** A statement list returns if any statement in it returns. A statement returns when it is:
- a `wapis`
- a bare `shuro … khatam` block whose list returns
- an `agar` that has a `magar`, where both branches return

A `jabtak` never counts, because its condition may be false the first time. Examples: `agar (a > 0) {wapis 1;} magar {wapis 2;}` passes, while `agar (a > 0) {wapis 1;}` with nothing after it, or a `wapis` only inside a loop, is an error.

**Order.** Diagnostics are collected while checking, then sorted by line and column (ties keep the order they were found in) before they are printed and written into `.sym`. Unused-variable warnings, found when a scope closes, therefore appear at their own lines and not at the end.

**Type rules.** All six types are numeric, so `+`, `-`, `<`, `>` and `=` work on any mix of them. The result of `a + b` or `a - b` has the wider of the two types, ranked char < int16 < uint16 < int32 < uint32 < float. A number literal takes the type of the other operand. A condition (`Cond`) gets type `bool`. Errors stop the pipeline. Warnings are reported, but the next module still runs.

## 3.5 Code generation 1: intermediate code (implemented, Module 4)

| Structure | Definition | Purpose |
|---|---|---|
| Tree node | the semantic module's `Node`, read back from `.atree` with its `type` and `symid` | `symid` connects each `id` token to its symbol. |
| Symbol records | `SymRec { int id; char name[32], kind[8], type[48]; int scope; }` and `FuncRec { char name[32], ret[48]; int nparams; }` read from `.sym` | Names for operands, `GLOBAL` declarations, and the parameter count for `FUNC`. |
| Quadruple | `typedef struct { TacOp op; char arg1[48], arg2[48], result[48]; } Quad;` | One three-address instruction (opcodes in §4.5). Unused fields are `-`. |
| Quad list | `Quad *code; int nquads, capquads;` (a growing array that doubles when full) | The whole program's code, in order. |
| Operand (`Place`) | `typedef char Place[48];` | A temporary `t1`, a label `L1`, a literal `5` / `2.5`, or a variable name. |
| Temp / label counters | `int ntemp, nlabel` | `new_temp()` gives `t1, t2, …`; `new_label()` gives `L1, L2, …` (numbered across the whole program). |
| Loop exit stack | `Place exit_label[64]; int loop_depth;` | The exit label of each enclosing `jabtak`. `nikal` becomes `GOTO` to the top entry. |

**Translation scheme**

| Citu | Three-address code |
|---|---|
| `a + b - c` | `t1 = a + b`, `t2 = t1 - c` (left to right, so left-associative) |
| `x meindalo e` | code for e, then `ASSIGN e - x` |
| `a[i]`, `p.x` (read) | `INDEX a i t`, `FIELD p x t` |
| `a[i] meindalo e`, `p.x meindalo e` | `STIDX e i a`, `STFLD e x p` (the index is evaluated before the value) |
| condition `a < b`, `a > b`, `a = b` | one **inverted** jump to the false target: `IFGE`, `IFLE`, `IFNE`. The true path falls through. |
| `jabtak (c) {body}` | `LABEL Ltop`, inverted jump to `Lend`, body, `GOTO Ltop`, `LABEL Lend` |
| `agar (c) {then}` | inverted jump to `Lend`, then, `LABEL Lend` |
| `agar (c) {then} magar {else}` | inverted jump to `Lelse`, then, `GOTO Lend`, `LABEL Lelse`, else, `LABEL Lend` |
| `nikal` | `GOTO` the exit label of the innermost loop |
| `f(a, b)` | evaluate a and b, `PARAM a`, `PARAM b`, `CALL f 2 t` (result `-` when it is a statement) |
| `wapis e` / `wapis` | `RET e` / `RET` |
| function | `FUNC f n`, body, implicit `RET` if the body falls off the end, `ENDFUNC f` |
| global variable | `GLOBAL name type` at the top of the file |
| declaration inside a function | no code: its storage is in `.sym` |

**Operand names.** A variable is written by its plain name. If two variables anywhere in the program share a name (shadowing, or the same local name in two functions), each is written `name@id`, using its `SYM` id from `.sym`, so the code generator can't confuse them. Example: an outer `a` and an inner-block `a` become `a@1` and `a@4`.

## 3.6 Optimizer 1 (implemented, Module 5)

| Structure | Definition | Purpose |
|---|---|---|
| Quad | `typedef struct { char op[12]; char a1[48], a2[48], r[48]; int dead; } Quad;` | One quad read back from `.tac`. A removed quad is only marked `dead` and is squeezed out when `.otac` is written. |
| Quad array | `Quad *q; int nq;` | The whole program. Each `FUNC … ENDFUNC` range is optimized on its own. |
| Basic block | `typedef struct { int first, last; int succ[2], nsucc; int reach; } Block;` | A block starts at the first quad, at every `LABEL` and after every jump or `RET`. Up to two successors: the jump target and the fall-through. |
| Control-flow graph | `Block blk[4096]` with a work stack | Reachability from the entry block (unreachable-code removal). |
| Copy table | `char cp_dst[128][48], cp_src[128][48]` | "x currently holds v" facts for constant and copy propagation. Emptied at every block boundary and every `CALL` (a call may change globals). |
| Available-expression table | `typedef struct { char op[12], a1[48], a2[48], holder[48]; int fwd; } Avail;` with `Avail av[128]` | "holder already contains op(a1, a2)" facts for local CSE. `fwd` marks facts created by a store (`STFLD`/`STIDX`) for store-to-load forwarding. |
| Pass table | `typedef struct { const char *name; int (*fn)(int, int); int *counter, *counter2; } Pass;` | The passes in running order. The driver calls each one and reads its counter before and after, which feeds the optimization log. |
| Log rows | `LogRow { func, round, pass, changes }` and `LogSum { func, before, after, rounds }` | Written to `.optlog`. |

**Passes.** They run in this order, per function, and the whole list repeats until a full round changes nothing:

| Pass | What it does | Example |
|---|---|---|
| Constant folding | `ADD`/`SUB` of two literals becomes `ASSIGN`. A conditional jump between two literals becomes `GOTO` (always true) or is deleted (always false). | `IFNE 1 1 L4` (from `jabtak (1 = 1)`) is deleted |
| Algebraic simplification | `x + 0`, `0 + x` and `x - 0` become `x`; `x - x` becomes `0`. A variable compared with itself is decided too: `x = x`, `x <= x`, `x >= x` always jump; `x != x`, `x < x`, `x > x` never do | `r = r - r` becomes `r = 0`; `jabtak (a > a)` disappears |
| Constant / copy propagation | Inside one basic block, after `x = v` a later read of `x` uses `v`, until `x` or `v` is written again. Array and struct names are never replaced, only scalar operands. | `i = 1; a[i+1] = 7` becomes `a[2] = 7` |
| Local CSE | Inside one block, a repeated `ADD`, `SUB`, `INDEX` or `FIELD` reuses the earlier result (`a + b` also matches `b + a`). The fact is forgotten when an operand or the holder is written, when the array or struct is stored into, at a `CALL`, and at every block boundary. | `u = a + b; v = b + a` becomes `v = u` |
| Store-to-load forwarding | After `p.x = v` a read of `p.x` in the same block is `v`. After `a[i] = v`, a read of `a[i]` with the same `i` is `v`. | ex3: the loop compares `t4` instead of reloading `p.x` |
| Temp coalescing | `t = a + b` followed by `x = t`, where `t` is read nowhere else, becomes `x = a + b` | `t2 = total + i; total = t2` becomes `total = total + i` |
| Dead temporaries | A temporary that is written but never read is deleted. For a `CALL`, only its result is dropped. | the leftover temps of a folded expression |
| Dead stores | A local scalar variable that is never read in its function loses all its stores. Globals, arrays and structs are always kept, and a `CALL` keeps the call and drops only the result. | ex3 `speed = 2.5` is removed; ex1 `result = call jama, 1` becomes `call jama, 1` |
| Unreachable code | Blocks not reachable from the function entry are deleted | the `GOTO L2 / LABEL L2 / RET` after both branches of `agar/magar` return |
| Jump threading | A jump to a label whose next quad is `GOTO L2` goes straight to `L2` | `nikal`'s jump out of the loop |
| Jump to next | A jump to the label that immediately follows is deleted | |
| Unused labels | Labels that no jump targets are deleted | |

**Results on the examples:** ex1 20 → 17 quads, ex2 38 → 33, ex3 39 → 28.

**Tests.** `make test` runs `tests/run_tests.sh`. Each program in `tests/opt1/` and each example goes through the whole pipeline, and its `.otac` is compared quad by quad with `tests/opt1/expected/`. The suite covers folding, algebra, propagation into indexes, CSE and every case where it must not reuse a value, dead stores (including a global and a loop-carried variable that must survive), and nested `nikal`. Every expected file was checked by hand against its source program. The `run` suite (`tests/run/` and the examples) compiles each program to assembly, assembles and links it, runs it, and compares its exit code (the value `main` returns, mod 256) with an expected value worked out by hand.

## 3.7 Code generation 2 (implemented, Module 6)

The code generator turns each quad into x86-64 instructions in NASM syntax, for Linux and the System V calling convention. It keeps the code simple and predictable: every operand lives in memory, and each quad loads its operands into registers, computes, and stores the result straight back.

| Structure | Definition | Purpose |
|---|---|---|
| Quad list | `Quad { char op[12], a1[48], a2[48], r[48]; }`, read from `.otac` (or `.tac`) | The input code. |
| Symbol records | `SymRec { id, name, kind, type, scope, offset, size }`, `ScopeRec { id, parent, kind, owner }`, `FuncRec { name, ret, nparams, framesize }`, `FieldRec { strct, name, type, offset }`, all from `.sym` | Addresses, sizes and types of every operand. |
| Temporary slots | `char temp_name[512][16]` per function | Each temporary used in the function gets one 8-byte stack slot. |
| Pending arguments | `char pending[16][48]` | `PARAM` operands waiting for the next `CALL`. |

**Stack frame** of a function (`rbp`-based):

```
[rbp - L, rbp)              parameters and locals at their .sym offsets
                            (L = FRAMESIZE rounded up to 8)
[rbp - L - 8k, rbp - L)     one 8-byte slot per temporary
rsp = rbp - total           total = L + 8k rounded up to 16 (keeps calls aligned)
```

A variable at `.sym` offset `o` is at `[rbp - (L - o)]`; array elements and struct fields count up from there. Globals are labels `g_<name>` in `.bss` (or `g_<name>_<id>` for a shared name), reached as `[rel g_<name>]`.

**Operands.** These are:
- literals (immediates)
- temporaries (`[rbp-…]` slots)
- `name@id` (that symbol)
- plain names (a variable of the current function first, then a global)

**Registers.** `rax` holds the first operand and the result, `rcx` the second operand or an index, and `rdx` an array's base address. Every load widens to 64 bits by type and every store narrows, so one signed 64-bit compare is right for all types:

| Type | Load | Store |
|---|---|---|
| `int32` | `movsxd rax, dword [..]` | `mov dword [..], eax` |
| `uint32` | `mov eax, dword [..]` | `mov dword [..], eax` |
| `int16` | `movsx rax, word [..]` | `mov word [..], ax` |
| `uint16` | `movzx eax, word [..]` | `mov word [..], ax` |
| `char` | `movzx eax, byte [..]` | `mov byte [..], al` |

**Translation**

| TAC | x86-64 |
|---|---|
| `ASSIGN a - r` | load a → rax; store rax → r |
| `ADD/SUB a b r` | load a → rax, b → rcx; `add/sub rax, rcx`; store |
| `INDEX a i r` / `STIDX v i a` | index → rcx; `lea rdx, [a]`; sized load/store at `[rdx+rcx*size]` |
| `FIELD p x r` / `STFLD v x p` | sized load/store at the address of p + x's offset |
| `IFxx a b L` | load a, b; `cmp rax, rcx`; `jl/jg/je/jge/jle/jne .L` |
| `GOTO L` / `LABEL L` | `jmp .L` / `.L:` |
| `PARAM a` … `CALL f n r` | each argument via rax into rdi, rsi, rdx, rcx, r8, r9; `call f_f`; store rax → r |
| `RET a` | load a → rax; `jmp .ret_<f>` |
| `FUNC` / `ENDFUNC` | `f_<name>:` with `push rbp; mov rbp, rsp; sub rsp, total` and the register arguments spilled to their slots / `.ret_<f>: leave; ret` |

**Not supported** (reported as a code generation error):
- arithmetic on `float` values
- functions with more than 6 parameters (only register arguments are used)

## 3.8 Optimizer 2 (implemented, Module 7)

A peephole optimizer on the assembly text. It only ever deletes or shortens instructions, and only where it can prove the result is the same.

| Structure | Definition | Purpose |
|---|---|---|
| Line array | `Line { char text[160]; int dead; }` | The whole `.asm`. Deleted lines are marked `dead` and skipped when `.oasm` is written. |
| Window | the current instruction and the next live non-comment line (`next_line()`) | What each rule looks at. A label is never skipped over, so no rule works across a place where another jump could arrive. |

The rules repeat until a full pass changes nothing:

| Rule | Before → after | Why it is safe |
|---|---|---|
| jumpnext | `jmp .X` directly before `.X:` → deleted | execution goes there anyway |
| movself | `mov R, R` → deleted | changes nothing |
| addzero | `add R, 0` / `sub R, 0` → deleted | R unchanged; the code generator never uses flags after an add/sub (every jump follows its own `cmp`) |
| storeload | `mov [rbp-N], rax` then `mov rax, [rbp-N]` → load deleted | rax already holds that value. Only full 64-bit moves (temporary slots), never a sized store followed by a widening load |
| immediate | `mov rcx, IMM` then `add/sub/cmp rax, rcx` → `add/sub/cmp rax, IMM` | when IMM fits in 32 bits and rcx is dead afterwards: not read before it is written again. A label, jump, `leave` or `ret` ends the search as dead (the code generator reloads every operand per TAC quad); a `call` keeps it (rcx may be an argument) |

**Results:** ex1 40 → 36 instructions, ex2 82 → 73, ex3 71 → 61, with the same exit codes. **Tests:** `tests/opt2/rules_apply.asm` makes each rule fire once. `tests/opt2/rules_keep.asm` holds look-alikes that must not change: a sized store and widening load, a label between store and load, rcx used again, a too-large constant, and a `call` after the `mov rcx`.

## 3.9 Create executable (implemented, Module 8)

Module 8 turns the optimized assembly into a machine-code object file and lists everything the linker needs.

1. **Assemble.** It runs `nasm -f elf64 -o prog.o prog.oasm` through `fork`/`execvp`, not a shell, so file names need no quoting. If NASM fails, its messages are shown, the module says so, and the pipeline stops.
2. **Find the runtime.** The runtime object is `runtime/citurt.o`, found relative to the `bin/` folder the module runs from. `make` builds it from `runtime/citurt.asm`.
3. **Write the manifest.** `prog.objs` lists the program object and the runtime object, and `link` is started with it.

**The Citu runtime** (`runtime/citurt.asm`). The operating system starts a program at the symbol `_start`, not at `main`, so every Citu program is linked with this small piece of code:

```
_start:
    xor rbp, rbp        ; mark the outermost stack frame
    and rsp, -16        ; the System V ABI wants rsp 16-byte aligned at a call
    call f_main         ; the code generator's name for main
    mov edi, eax        ; exit status = main's return value
    mov eax, 60         ; Linux system call: exit
    syscall
```

So a Citu program's result is its exit status: `./prog; echo $?` prints what `main` returned, mod 256.

## 3.10 Linker (implemented, Module 9)

The last module. It checks the program's symbols itself, then uses the system linker `ld` to lay out and join the machine code.

| Structure | Definition | Purpose |
|---|---|---|
| Object list | `Obj { char path[600]; char role[16]; }`, read from `.objs` | The objects to link: the program and the runtime. |
| Global symbol table | `GSym { char name[128]; int defined_in, defs, used_by; char type; }` | One entry per global symbol: which object defines it, how many objects define it, and one object that uses it. |
| Local data symbols | `LocalSym { char name[128]; int obj; }` | The program's `g_` globals (local to their object), so the map can say where they came from. |

**Steps**

1. Check that every object in `.objs` exists.
2. Run `nm` on each object. Global symbols (upper-case types such as `T` or `U`) go into the symbol table; local labels like `f_jama.L1` stay inside their object.
3. **Resolution check:** every symbol that is used (`U`) must be defined by some object, and no global symbol may be defined twice. Each problem is named, e.g. `'f_main' is used by citurt.o but defined by no object`, and the build stops.
4. Run `ld -o <dir>/<stem> <objects>` (fork/exec, no shell) to produce the executable.
5. Run `nm -n` on the executable and write the link map: where `_start` and every `f_` and `g_` symbol ended up.

**Tests.** The `link` suite gives the linker three bad object lists made from `ex1_sum`: no program object (so `f_main` is missing), the program listed twice (`f_jama` and `f_main` defined twice), and a missing object file. Each must be rejected with the expected message. The `run` suite runs the executable each program's full pipeline produced.

# 4. Intermediate File Formats

All files follow the shared conventions in §0.2. In the samples below, `→` stands for a TAB character.

## 4.1 Lexer output: `prog.tok` (implemented)

```
# CITU-TOKENS v1 source=examples/ex1_sum.citu
# LINE→COL→TOKEN→LEXEME
4→1→int32→int32
4→7→id→jama
4→11→(→(
4→12→int32→int32
4→18→id→n
4→19→)→)
5→1→shuro→shuro
...
# END tokens=66 errors=0
```

| Field | Meaning |
|---|---|
| LINE, COL | 1-based position of the first character of the lexeme |
| TOKEN | token type: a name from `SYM_NAME` (keyword, type name, `id`, `num`, or the operator itself), or `ERROR` for a lexical error |
| LEXEME | exact source text |

The `$` end marker is not written; the parser adds it. The parser refuses a file that contains an `ERROR` token.

## 4.2 Parser output: `prog.tree` (implemented)

This is the parse tree, written in **pre-order** with one node per line. It is the input of the semantic module.

```
# CITU-TREE v1 input=out/ex1_sum.tok
# DEPTH→N→NONTERMINAL→PROD
# DEPTH→T→TOKEN→LINE→COL→LEXEME
0→N→Program→1
1→N→TopList→2
2→N→TopDecl→4
3→N→Type→33
4→T→int32→4→1→int32
3→T→id→4→7→jama
3→N→TopTail→7
4→T→(→4→11→(
...
# END nodes=185
```

| Field | Meaning |
|---|---|
| DEPTH | 0 for the root. A node's parent is the nearest earlier line with DEPTH − 1. |
| N / T | non-terminal or terminal |
| PROD | (N rows) number of the production that expanded this node. Its length equals the number of children, and a production of length 0 is an ε node. |
| TOKEN, LINE, COL, LEXEME | (T rows) the matched token |

**Reading it back:** keep a stack of open nodes. For each line, pop until the top has depth DEPTH − 1, attach the new node as the next child of the top, then push it.

### Other parser outputs (for people, not read by any module)

- **`prog.ptree`**: the same tree drawn with `|--` and `` `-- `` connectors.
- **`prog.trace`**: one line per parsing step, with columns STEP, STACK (top on the left), INPUT and ACTION. The action is `n: A -> α`, `match 'x'`, `ACCEPT` or `ERROR`.

  ```
  STEP | STACK (top on left)        | INPUT                        | ACTION
  1    | Program $                  | int32 id ( int32 id ) ...    | 1: Program -> TopList
  ...
  5    | int32 id TopTail TopList $ | int32 id ( int32 id ) ...    | match 'int32'
  ```
- **`ll1_table.txt`**: the numbered grammar, FIRST/FOLLOW sets and the LL(1) table, regenerated on every run.

## 4.3 Semantic output: `prog.sym` (implemented)

A record-oriented symbol table. The first field says what kind of record each line is. This is the real output for `ex3_point.citu`:

```
# CITU-SYMTAB v1 input=examples/output/ex3_point.tree
# SCOPE→ID→PARENT→KIND→OWNER
SCOPE→0→-1→global→-
SCOPE→1→0→func→farq
SCOPE→2→1→block→farq
SCOPE→3→1→block→farq
SCOPE→4→0→func→main
SCOPE→5→4→block→main
SCOPE→6→5→block→main
# STRUCT→NAME→SIZE→NFIELDS
# FIELD→STRUCT→NAME→TYPE→OFFSET
STRUCT→Point→8→2
FIELD→Point→x→int32→0
FIELD→Point→y→int32→4
# FUNC→NAME→RETTYPE→NPARAMS→PARAMTYPES→FRAMESIZE
FUNC→farq→int32→2→int32,int32→8
FUNC→main→int32→0→-→20
# SYM→ID→NAME→KIND→TYPE→SCOPE→LINE→OFFSET→SIZE
SYM→0→farq→func→int32→0→12→-1→0
SYM→1→main→func→int32→0→24→-1→0
SYM→2→origin→var→struct Point→0→10→0→8
SYM→3→a→param→int32→1→12→0→4
SYM→4→b→param→int32→1→12→4→4
SYM→5→p→var→struct Point→4→26→0→8
SYM→6→speed→var→float→4→27→8→4
SYM→7→grade→var→char→4→28→12→1
SYM→8→steps→var→int32→4→29→16→4
# GLOBALS size=8
# 28:10: warning: variable 'grade' is declared but never used
# END scopes=7 symbols=9 errors=0 warnings=1
```

| Record | Fields |
|---|---|
| `SCOPE` | id, parent scope id (-1 for global), kind (`global`/`func`/`block`), owning function |
| `STRUCT` / `FIELD` | struct name, size in bytes, field count / struct, field name, type, byte offset inside the struct |
| `FUNC` | name, return type (`khali` for void), parameter count, comma-separated parameter types (`-` if none), frame size in bytes (parameters + all locals, rounded up to 4) |
| `SYM` | id (referenced by SYMID in `.atree`), name, kind (`var`/`param`/`func`), type, scope id, declaration line, byte offset (in the global data area for scope 0, otherwise in the function's frame; -1 for functions), size in bytes |
| `# GLOBALS size=n` | total size of the global data area |
| `# line:col: error/warning: …` | every diagnostic, as a comment |

TYPE is written as a base type (`int16 … char`, `khali`), `struct <Name>`, or `<base>[<len>]` for arrays (e.g. `int16[5]`).

## 4.4 Semantic output: `prog.atree` (implemented)

The same format as `.tree`, with two extra fields at the end of every row: **TYPE** (the type the node evaluates to, or `-`) and **SYMID** (the `SYM` id that an `id` token refers to, or `-`). Annotated nodes:

- **`id` tokens:** the declared type and SYMID. For a call, this is the return type. For a field after `.`, it is the field's type.
- **`num` tokens:** `int32` or `float`
- **`Type`, `Factor` and `Expr` nodes:** their type
- **`Cond` nodes:** `bool`

Diagnostics go to stderr as `line:col: error: message`, and `# END` reports the counts. The next module is started only if `errors=0`.

```
# CITU-ATREE v1 input=examples/output/ex1_sum.tree
# DEPTH→N→NONTERMINAL→PROD→TYPE→SYMID
# DEPTH→T→TOKEN→LINE→COL→LEXEME→TYPE→SYMID
...
3→T→id→4→7→jama→int32→0
6→T→id→4→18→n→int32→2
9→T→id→7→11→total→int32→4
11→N→Expr→56→int32→-
12→N→Factor→61→int32→-
12→N→Cond→52→bool→-
...
# END nodes=185 errors=0 warnings=0
```

## 4.5 Code generation 1 output: `prog.tac` (implemented)

Three-address code stored as quadruples, one per line. This is the real output for `ex1_sum.citu`:

```
# CITU-TAC v1 input=examples/output/ex1_sum.atree
# IDX→OP→ARG1→ARG2→RESULT
0→FUNC→jama→1→-
1→ASSIGN→1→-→i
2→ASSIGN→0→-→total
3→LABEL→-→-→L1
4→ADD→n→1→t1
5→IFGE→i→t1→L2
6→ADD→total→i→t2
7→ASSIGN→t2→-→total
8→ADD→i→1→t3
9→ASSIGN→t3→-→i
10→GOTO→-→-→L1
11→LABEL→-→-→L2
12→RET→total→-→-
13→ENDFUNC→jama→-→-
14→FUNC→main→0→-
15→PARAM→10→-→-
16→CALL→jama→1→t4
17→ASSIGN→t4→-→result
18→RET→0→-→-
19→ENDFUNC→main→-→-
# END quads=20 temps=4 labels=2
```

Operands are temporaries (`t1`), labels (`L1`), literals (`10`, `2.5`), variables (`total`, or `name@id` when the name is shared, see §3.5), struct field names (in `FIELD`/`STFLD`), function names and argument counts. Unused fields are `-`.

**Source-line notes.** Before the quads of each statement (and before each `FUNC`), the ICG writes a comment `# line N: <source text>`. These are ordinary `#` comment lines, so the data rows, the IDX numbering and every reader (including optimizer 1, which drops them from `.otac`) are unchanged. The ICG finds the source file only through the files themselves: it follows the headers `.atree` → `.tree` → `.tok`, whose `source=` names the `.citu`. The real `ex1_sum.tac` reads:

```
# line 4: int32 jama(int32 n)
0→FUNC→jama→1→-
# line 8: i meindalo 1;
1→ASSIGN→1→-→i
# line 9: total meindalo 0;
2→ASSIGN→0→-→total
# line 10: jabtak (i < n + 1)
3→LABEL→-→-→L1
4→ADD→n→1→t1
5→IFGE→i→t1→L2
# line 12: total meindalo total + i;
6→ADD→total→i→t2
7→ASSIGN→t2→-→total
```

`.ptac` shows the same notes as `; line N: …` lines. When several statements share one source line, the note is written only once.

| OP | Meaning |
|---|---|
| `ASSIGN a - r` | r = a |
| `ADD a b r`, `SUB a b r` | r = a + b, r = a − b |
| `INDEX a i r` / `STIDX v i a` | r = a[i] / a[i] = v |
| `FIELD p x r` / `STFLD v x p` | r = p.x / p.x = v |
| `IFLT a b L`, `IFGT`, `IFEQ`, `IFGE`, `IFLE`, `IFNE` | if (a op b) goto L. The negated forms are used for `jabtak`/`agar` exits. |
| `GOTO - - L`, `LABEL - - L` | jump / label |
| `PARAM a`, `CALL f n r` | pass an argument / r = f(n arguments) |
| `RET a`, `FUNC f nparams`, `ENDFUNC f` | return / function start and end |
| `GLOBAL name type` | a global variable |

### `prog.ptac` (for people, not read by any module)

The same quadruples written as ordinary statements, with the quad index on the left. For `ex2_marks.citu`:

```
global marks : int16[5]

func main (0 params):
  10    call bharo, 0
  11    t1 = marks[0]
  12    max = t1
  ...
L1:
  17    if i >= 5 goto L2
  18    t2 = marks[i]
  19    if t2 <= max goto L3
  ...
L2:
  36    return max
end main
```

## 4.6 Optimizer 1 output: `prog.otac`, `prog.potac`, `prog.optlog` (implemented)

`prog.otac` is exactly the `.tac` format, so the code generator reads either file. The header lists the passes that ran, and the footer gives the quad count and how many were removed. This is the real output for `ex1_sum.citu`:

```
# CITU-TAC v1 input=examples/output/ex1_sum.tac optimized=constfold,algebra,constprop,copyprop,cse,storefwd,coalesce,deadtemps,deadstore,unreachable,jumpthread,jumpnext,labels
# IDX→OP→ARG1→ARG2→RESULT
0→FUNC→jama→1→-
1→ASSIGN→1→-→i
2→ASSIGN→0→-→total
3→LABEL→-→-→L1
4→ADD→n→1→t1
5→IFGE→i→t1→L2
6→ADD→total→i→total
7→ADD→i→1→i
8→GOTO→-→-→L1
9→LABEL→-→-→L2
10→RET→total→-→-
11→ENDFUNC→jama→-→-
12→FUNC→main→0→-
13→PARAM→10→-→-
14→CALL→jama→1→-
15→RET→0→-→-
16→ENDFUNC→main→-→-
# END quads=17 removed=3
```

`prog.potac` is the readable view of `.otac`, in the same layout as `.ptac`. Before and after, for `main` in `ex3_point.citu`:

```
before (.ptac)                       after (.potac)
  p.x = 3                              p.x = 3
  p.y = 7                              p.y = 7
  steps = 0                            steps = 0
L3:                                  L3:
  if 1 != 1 goto L4                    t3 = p.x
  t3 = p.x                             t4 = t3 + 1
  t4 = t3 + 1                          p.x = t4
  p.x = t4                             steps = steps + 1
  t5 = steps + 1                       t7 = p.y
  steps = t5                           if t4 != t7 goto L3
  t6 = p.x                             t8 = p.x
  t7 = p.y                             t9 = origin.y
  if t6 != t7 goto L5                  param t8
  goto L4                              param t9
L5:                                    t10 = call farq, 2
  goto L3                              t11 = t10 + steps
L4:                                    return t11
  speed = 2.5
  t8 = p.x
  t9 = origin.y
  param t8
  param t9
  t10 = call farq, 2
  t11 = t10 + steps
  return t11
```

`prog.optlog` records which passes changed something, in which function and round, plus a summary per function. For `ex3_point.citu`:

```
# CITU-OPTLOG v1 input=examples/output/ex3_point.tac
# LOG→FUNC→ROUND→PASS→CHANGES
LOG→farq→1→unreachable→3
LOG→main→1→constfold→1
LOG→main→1→cse→1
LOG→main→1→coalesce→1
LOG→main→1→deadstore→1
LOG→main→1→jumpthread→1
LOG→main→1→labels→1
LOG→main→2→propagate→1
LOG→main→2→deadtemps→1
LOG→main→2→unreachable→1
LOG→main→2→jumpnext→1
LOG→main→2→labels→1
# SUMMARY→FUNC→QUADS_BEFORE→QUADS_AFTER→ROUNDS
SUMMARY→farq→11→8→2
SUMMARY→main→27→19→3
# END quads_before=39 quads_after=28
```

| Record | Fields |
|---|---|
| `LOG` | function, round (from 1), pass name, number of changes that pass made in that round. Rows with 0 changes are not written. |
| `SUMMARY` | function, quads before and after (including `FUNC`/`ENDFUNC`), rounds run. The last round is the one that changed nothing. |

## 4.7 Code generation 2 output: `prog.asm` (implemented)

NASM text for x86-64 Linux. The header `; CITU-ASM v1 input=…` and footer `; END lines=N errors=E` are comments, because NASM uses `;` for comments where the other Citu files use `#`. This is the start of the real `ex1_sum.asm`, the function `jama(n)`:

```
default rel
section .text

global f_jama
f_jama:
    push rbp
    mov rbp, rsp
    sub rsp, 32
    mov rax, rdi                     ; n arrives in rdi
    mov dword [rbp-16], eax          ; n's slot
    mov rax, 1
    mov dword [rbp-12], eax          ; i = 1
    mov rax, 0
    mov dword [rbp-8], eax           ; total = 0
.L1:
    movsxd rax, dword [rbp-16]
    mov rcx, 1
    add rax, rcx
    mov [rbp-24], rax                ; t1 = n + 1
    movsxd rax, dword [rbp-12]
    mov rcx, [rbp-24]
    cmp rax, rcx
    jge .L2                          ; leave the loop when i >= t1
    ...
.L2:
    movsxd rax, dword [rbp-8]
    jmp .ret_jama                    ; wapis total
.ret_jama:
    leave
    ret
```

(The `; …` notes are added here for reading; the generated file has none.)

## 4.8 Optimizer 2 output: `prog.oasm` (implemented)

The same format as `.asm`, after peephole optimization. The header `; CITU-ASM v1 input=prog.asm optimized=jumpnext,movself,addzero,storeload,immediate` lists the rules, and the footer `; END lines=N removed=M` gives the instruction count and how many were removed. Before and after for the loop in `ex3_point` (real files):

```
before (.asm)                         after (.oasm)
.L3:                                  .L3:
    movsxd rax, dword [rbp-24+0]          movsxd rax, dword [rbp-24+0]
    mov [rbp-32], rax                     mov [rbp-32], rax
    mov rax, [rbp-32]                     add rax, 1
    mov rcx, 1                            mov [rbp-40], rax
    add rax, rcx                          mov dword [rbp-24+0], eax
    mov [rbp-40], rax                     movsxd rax, dword [rbp-8]
    mov rax, [rbp-40]                     add rax, 1
    mov dword [rbp-24+0], eax             mov dword [rbp-8], eax
    movsxd rax, dword [rbp-8]
    mov rcx, 1
    add rax, rcx
    mov dword [rbp-8], eax
```

## 4.9 Create executable: `prog.o` and `prog.objs` (implemented)

- **`prog.o`:** a standard ELF64 relocatable object made by NASM from `.oasm`.
- **`prog.objs`:** the object manifest, in the usual Citu text form. Real file for `ex1_sum`:

```
# CITU-OBJS v1 input=examples/output/ex1_sum.oasm
# OBJ→PATH→ROLE
OBJ→examples/output/ex1_sum.o→program
OBJ→./bin/../runtime/citurt.o→runtime
# END objects=2
```

| Field | Meaning |
|---|---|
| PATH | an object file, as a path the linker can open from the folder the pipeline runs in |
| ROLE | `program` (this program's code) or `runtime` (the Citu runtime) |

## 4.10 Linker output: `prog` and `prog.map` (implemented)

- **`prog`:** the final ELF64 executable, statically linked, with no file extension. Run it with `./prog; echo $?`: the exit status is `main`'s return value, mod 256.
- **`prog.map`:** the link map, in the usual Citu text form, sorted by address. Real file for `ex1_sum`:

```
# CITU-MAP v1 output=examples/output/ex1_sum
# SYMBOL→OBJECT→SECTION→ADDRESS
f_jama→ex1_sum.o→.text→0x0000000000401000
f_main→ex1_sum.o→.text→0x0000000000401058
_start→citurt.o→.text→0x0000000000401080
# END symbols=3 unresolved=0
```

| Field | Meaning |
|---|---|
| SYMBOL | `_start`, a function `f_<name>`, or a global variable `g_<name>` |
| OBJECT | the object file the symbol came from |
| SECTION | `.text` (code), `.bss` (global variables) or `.data` |
| ADDRESS | where the symbol was placed in the executable |

# 5. Changes after the phase submissions

After Phases 1–5 were submitted, the earlier phases were improved in five commits made about two hours apart on 7 December 2026. Each commit was tested with `make test` before it was pushed.

| Commit | Time | Phase improved | What changed |
|---|---|---|---|
| `430c0c3` | 09:32 | tests | `make test` now also covers the lexer (token rows), parser (accept/reject and messages) and semantic analyzer (diagnostics), not only optimizer 1 |
| `9ea8518` | 11:36 | lexer | `/* … */` block comments (may span lines; an unclosed one is one error); every lexical error shows the source line with a `^` under the column |
| `e869c4d` | 13:37 | parser | error recovery: one run reports every syntax error (missing `;` repaired by insertion, otherwise panic mode that skips whole `shuro … khatam` blocks); clearer messages such as `missing ';' after line 5` |
| `17a0673` | 15:36 | semantic | "does not return a value on every path" error, unreachable-statement warning after `wapis`/`nikal`, diagnostics sorted by line |
| `d881c4f` | 17:37 | ICG + docs | `# line N: <source>` notes in `.tac`/`.ptac`; this section |

Further small changes on 9 December 2026:

| Commit | Time | Phase improved | What changed |
|---|---|---|---|
| `04cb8f3` | 14:06 | optimizer 1 | comparisons of a variable with itself are decided at compile time |
| `b32a36b` | 14:06 | ICG | a source-line note is written once when several statements share a line |
| `036c37f` | 14:07 | semantic | warning when a local variable is read before it is given a value |
| `2f2aebc` | 14:07 | lexer | one clear error per non-ASCII or control character; CRLF test |
| this commit | 14:08 | build + docs | `make run FILE=…`, `make help`; this table |

On 13 December 2026 the remaining four modules were built and documented in 17 commits about 30 minutes apart, each tested before it was pushed, followed by a final review commit:

| Commit | Time | Phase | What changed |
|---|---|---|---|
| `26e8e14` | 13:59 | 6 | code generator skeleton: readers, frames, parameters, ASSIGN/RET |
| `349dfce` | 14:30 | 6 | addition and subtraction |
| `91a2ee4` | 15:01 | 6 | labels, jumps and conditional jumps |
| `36d8d97` | 15:30 | 6 | function calls and arguments |
| `c8e4d13` | 16:00 | 6 | array elements |
| `f9732df` | 16:30 | 6 | struct fields |
| `f43a6f9` | 17:01 | 6 | run tests that execute the generated code |
| `0e1b793` | 17:31 | 6 | documentation for code generation 2 |
| `defb087` | 18:01 | 7 | optimizer 2 skeleton, jump and no-op rules |
| `73bdc81` | 18:31 | 7 | store-load and immediate-operand rules |
| `41e490a` | 19:01 | 7 | optimizer 2 tests, outputs and docs |
| `3e64085` | 19:30 | 8 | Citu runtime |
| `fee065a` | 20:01 | 8 | assemble module and object manifest |
| `221cb67` | 20:31 | 8 | documentation for create executable |
| `97ebae6` | 21:01 | 9 | linker symbol table and resolution check |
| `451fa53` | 21:31 | 9 | link with ld and write the link map |
| `70a9554` | 22:01 | 9 | documentation for the linker |
| this commit | 22:30 | all | final review of the document, README and outputs |

## Known limitations

- **Floats:** the code generator does not do `float` arithmetic. A program that computes with a `float` value is reported as unsupported at code generation; declaring a `float` that optimization removes, as in ex3, is fine.
- **Parameters:** a function can take at most 6 parameters, because only register arguments (System V) are used.
- **Output:** a Citu program's only output is its exit status, `main`'s return value mod 256. The language has no input/output statements.

# 6. Git Repository

| | |
|---|---|
| **Student ID** | BSCS23198 |
| **Student** | Mishaal Mustazhar |
| **Repository URL** | https://github.com/mishaalmustazhae/citu-compiler |
| **Visibility** | Private |
| **Access given to** | umarsuleman@gmail.com (instructor), mscs24052@itu.edu.pk (TA), as collaborators |

## 6.1 Commit plan

Each phase is submitted as its own commit:

| Phase | Commit contents |
|---|---|
| Phase 1: Docs and design | `doc/` (this document), `examples/*.citu`, `README.md` |
| Phase 2: Lexer + Parser | `src/common/citu.h`, `src/lexer/lexer.c`, `src/parser/parser.c`, `Makefile`, `examples/output/` |
| Phase 3: Semantic analysis | `src/semantic/semantic.c`, `examples/errors/sem_errors.citu`, `.sym`/`.atree` outputs, this document updated |
| Phase 4: Code generation 1 | `src/icg/icg.c` in 7 commits (skeleton and readers → quads and frames → expressions → arrays/structs → control flow → calls/returns → readable view, hand-off, outputs and docs) |
| Phase 5: Optimizer 1 | `src/opt1/opt1.c` and `tests/` in 7 commits: control-flow cleanup → folding, propagation, coalescing, dead temps → regression tests → algebraic simplification → local CSE and store forwarding → dead stores → optimization log and docs |
| Phase 6: Code generation 2 | `src/codegen/codegen.c` in 8 commits on 13 Dec: skeleton → add/sub → jumps → calls → arrays → struct fields → run tests → docs |
| Phase 7: Optimizer 2 | `src/opt2/opt2.c` in 3 commits: skeleton and jump/no-op rules → store-load and immediate rules → tests and docs |
| Phase 8: Create executable | `runtime/citurt.asm`, `src/assemble/assemble.c` in 3 commits: runtime → assemble module and manifest → docs |
| Phase 9: Linker | `src/link/link.c` in 3 commits: symbol table and resolution check → ld and link map → docs |

## 6.2 Repository layout

```
citu-compiler/
├── README.md
├── Makefile
├── doc/
│   ├── Citu_Compiler_Design.md     this document
│   └── Citu_Compiler_Design.pdf    the same document as PDF
├── examples/
│   ├── ex1_sum.citu  ex2_marks.citu  ex3_point.citu
│   ├── errors/        programs that must be rejected
│   └── output/        every intermediate file: .tok .tree .ptree .trace .sym .atree
│                      .tac .ptac .otac .potac .optlog .asm .oasm .objs .map + ll1_table.txt
│                      (the .o files and executables made there are not committed)
├── runtime/
│   └── citurt.asm     the Citu runtime: _start calls main and exits with its value
├── tests/
│   ├── run_tests.sh   make test: every suite below
│   ├── lexer/ parser/ semantic/ opt1/ opt2/ link/ run/   test inputs + expected/ outputs
└── src/
    ├── common/citu.h        symbols, Token, file helpers, run_next_module()
    ├── lexer/lexer.c        Module 2a
    ├── parser/parser.c      Module 2b
    ├── semantic/semantic.c  Module 3
    ├── icg/icg.c            Module 4
    ├── opt1/opt1.c          Module 5
    ├── codegen/codegen.c    Module 6
    ├── opt2/opt2.c          Module 7
    ├── assemble/assemble.c  Module 8
    └── link/link.c          Module 9
```

## 6.3 Build and run

Needs `gcc`, `nasm` and `ld` (binutils) on x86-64 Linux.

```
make                                     # builds bin/ (all nine modules) and runtime/citurt.o
make run FILE=examples/ex2_marks.citu    # .citu -> lexer -> ... -> link -> out/ex2_marks
./out/ex2_marks; echo $?                 # runs the program: prints 91
make examples                            # every example into examples/output/
make test                                # all regression tests (39)
make help                                # list the targets
```

`./bin/lexer prog.citu outdir` starts the same chain by hand. Each module starts the next, and the last one, the linker, leaves the executable `outdir/prog` and its map `outdir/prog.map`.

The examples' results: `ex1_sum` exits with 0 (its `main` returns 0 after computing `jama(10)` = 55), `ex2_marks` with 91, `ex3_point` with 11.
