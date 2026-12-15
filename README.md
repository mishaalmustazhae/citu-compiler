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
| 4 | Code generation 1 (intermediate code) | done |
| 5 | Optimizer 1 (on the intermediate code) | done |
| 6 | Code generation 2 (x86-64 assembly) | done |
| 7 | Optimizer 2 (peephole on the assembly) | done |
| 8 | Create executable (nasm + Citu runtime) | done |
| 9 | Linker | done |

Phases are numbered in pipeline order, as in the commit messages and the design document.

**Example results** (exit status = `main`'s return value): `ex1_sum` 0, `ex2_marks` 91, `ex3_point` 11.

**Limitations:** no `float` arithmetic in the generated code, at most 6 parameters per function, and a program's only output is its exit status.

## Since the phase submissions

The earlier phases keep improving: full-suite `make test`, lexer block comments and caret errors, parser error recovery, return-path checks in the semantic analyzer, and source-line notes in the intermediate code. See section 5 of the design document.

## Mid evaluation: phases 2-4 only

These targets build just the lexer, parser, semantic analyzer and ICG (into `bin-mid/`), so the chain stops cleanly after `.tac` is written. Only `gcc` is needed.

```
make mid                                     # build phases 2-4
make mid-run FILE=examples/ex1_sum.citu      # one program -> out-mid/ (.tok .tree .trace .sym .atree .tac ...)
make mid-demo                                # every example, then the three programs that must be rejected
```

## Build and run

Needs `gcc`, `nasm` and `ld` on x86-64 Linux.

```
make                                   # all nine modules (bin/) and the runtime
make run FILE=prog.citu                # prog.citu -> out/prog (a runnable program)
./out/prog; echo $?                    # run it
make examples                          # all examples -> examples/output/
make test                              # regression tests for every phase
```
