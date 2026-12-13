# Citu Compiler

A compiler for **Citu (C2)**, a small C-like language with Urdu keywords, written in C for the Compiler Construction course at ITU Lahore.

- **Student:** Mishaal Mustazhar, BSCS23198
- **Design document:** [`doc/Citu_Compiler_Design.md`](doc/Citu_Compiler_Design.md) ([PDF](doc/Citu_Compiler_Design.pdf))

```
// Citu at a glance
int32 main()
shuro
    int32 i;
    i meindalo 0;
    jabtak (i < 10)
    shuro
        agar (i = 5) shuro nikal; khatam
        magar shuro i meindalo i + 1; khatam
    khatam
    wapis i;
khatam
```

| Citu | C |
|---|---|
| `jabtak` | `while` |
| `agar` / `magar` | `if` / `else` |
| `nikal` | `break` |
| `wapis` | `return` |
| `dhancha` | `struct` |
| `khali` | `void` |
| `shuro` / `khatam` | `{` / `}` (mandatory) |
| `meindalo` | `=` (assignment) |

## Quick start

```
make                                     # build all nine modules and the runtime
make run FILE=examples/ex2_marks.citu    # compile: .citu -> ... -> out/ex2_marks
./out/ex2_marks; echo $?                 # run it: prints 91, the highest mark
make test                                # all regression tests
```

A Citu program's result is its exit status: `main`'s return value, mod 256.

## Modules

Each module is a separate program. It reads a file, writes a file, then starts the next module.

| Phase | Module | Status |
|---|---|---|
| 1 | Docs and design | done |
| 2 | Lexer + Parser | done |
| 3 | Semantic analysis | done |
| 4 | Code generation 1 (intermediate) | done |
| 5 | Code generation 2 | done |
| 6 | Optimizer 1 | done |
| 7 | Optimizer 2 | done |
| 8 | Create executable | done |
| 9 | Linker | done |

## Since the phase submissions

The earlier phases keep improving: full-suite `make test`, lexer block comments and caret errors, parser error recovery, return-path checks in the semantic analyzer, and source-line notes in the intermediate code. See section 5 of the design document.

## Build and run

```
make                                   # bin/lexer, bin/parser, bin/semantic, bin/icg, bin/opt1
make test                              # regression tests for every phase
make run FILE=prog.citu                # one program through the pipeline, outputs in out/
./bin/lexer examples/ex1_sum.citu out  # .citu -> lexer -> .tok -> parser -> .tree -> semantic -> .sym + .atree -> icg -> .tac -> opt1 -> .otac
make examples                          # all examples -> examples/output/
```
