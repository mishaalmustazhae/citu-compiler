/*
 * citu.h - definitions shared by every Citu compiler module.
 *
 * Modules never pass data to each other in memory. Each module is its own
 * program: it reads its input file, writes its output file, and only then
 * launches the next module (see run_next_module()).
 *
 *   prog.citu --[lexer]--> prog.tok --[parser]--> prog.tree --[semantic]--> ...
 */
#ifndef CITU_H
#define CITU_H

#include <stdio.h>
#include <string.h>
#include <unistd.h>

#define MAX_LEXEME 64          /* longest lexeme stored            */
#define MAX_IDENT  31          /* longest identifier allowed       */
#define MAX_RHS     8          /* longest right-hand side          */

/* ---------------- grammar symbols ----------------
 * Terminals (token types) come first, then non-terminals, so a symbol s
 * is a terminal exactly when s < NUM_T. */
typedef enum {
    /* keywords */
    T_JABTAK, T_AGAR, T_MAGAR, T_NIKAL, T_WAPIS, T_DHANCHA, T_KHALI,
    T_SHURO, T_KHATAM, T_MEINDALO,
    /* data types */
    T_INT16, T_INT32, T_UINT16, T_UINT32, T_FLOAT, T_CHAR,
    /* identifiers and literals */
    T_ID, T_NUM,
    /* punctuation */
    T_LP, T_RP, T_LB, T_RB, T_SEMI, T_COMMA, T_DOT,
    /* operators */
    T_PLUS, T_MINUS, T_LT, T_GT, T_EQ,
    T_END,                                  /* $ end of input */
    NUM_T,

    N_PROGRAM = NUM_T, N_TOPLIST, N_TOPDECL, N_TOPTAIL, N_STRUCTTAIL,
    N_FIELDLIST, N_PARAMS, N_PARAMLIST, N_PARAM, N_BLOCK, N_STMTLIST,
    N_STMT, N_DECL, N_DECLTAIL, N_TYPE, N_WHILE, N_IF, N_ELSE, N_BREAK,
    N_RETURN, N_RETVAL, N_IDSTMT, N_IDTAIL, N_ACCESS, N_COND, N_REL,
    N_EXPR, N_EXPRT, N_FACTOR, N_FACTORTAIL, N_ARGS, N_ARGLIST,
    NUM_SYM
} Sym;

#define NUM_NT  (NUM_SYM - NUM_T)
#define IS_T(s) ((s) < NUM_T)
#define NT(s)   ((s) - NUM_T)

/* Printable name of every symbol. For terminals this is also the TOKEN
 * column written to / read from the .tok file. */
static const char *const SYM_NAME[NUM_SYM] = {
    "jabtak", "agar", "magar", "nikal", "wapis", "dhancha", "khali",
    "shuro", "khatam", "meindalo",
    "int16", "int32", "uint16", "uint32", "float", "char",
    "id", "num",
    "(", ")", "[", "]", ";", ",", ".",
    "+", "-", "<", ">", "=",
    "$",
    "Program", "TopList", "TopDecl", "TopTail", "StructTail",
    "FieldList", "Params", "ParamList", "Param", "Block", "StmtList",
    "Stmt", "Decl", "DeclTail", "Type", "While", "If", "Else", "Break",
    "Return", "RetVal", "IdStmt", "IdTail", "Access", "Cond", "Rel",
    "Expr", "ExprT", "Factor", "FactorTail", "Args", "ArgList"
};

/* One token: what the lexer writes and the parser reads back */
typedef struct {
    Sym  sym;                    /* token type                */
    char lex[MAX_LEXEME];        /* exact source text         */
    int  line, col;              /* position in source        */
} Token;

/* Look a terminal up by its printed name; returns NUM_T if unknown */
static inline Sym sym_from_name(const char *name)
{
    for (int s = 0; s < NUM_T; s++)
        if (strcmp(SYM_NAME[s], name) == 0) return (Sym)s;
    return NUM_T;
}

/* Strip directory and extension: "out/ex1.tok" -> "ex1" */
static inline void path_stem(const char *path, char *stem, size_t n)
{
    const char *b = strrchr(path, '/');
    b = b ? b + 1 : path;
    snprintf(stem, n, "%s", b);
    char *dot = strrchr(stem, '.');
    if (dot) *dot = '\0';
}

/* Directory part of a path: "out/ex1.tok" -> "out", "ex1.tok" -> "." */
static inline void path_dir(const char *path, char *dir, size_t n)
{
    const char *b = strrchr(path, '/');
    if (!b) { snprintf(dir, n, "."); return; }
    snprintf(dir, n, "%.*s", (int)(b - path), path);
}

/* Hand over to the next module: it is a separate executable that lives in
 * the same folder as the current one. Its only input is the file we just
 * wrote. If it is not built yet, say so and stop cleanly. */
static inline int run_next_module(const char *argv0, const char *next,
                                  const char *input_file)
{
    char dir[512], exe[600];
    path_dir(argv0, dir, sizeof dir);
    snprintf(exe, sizeof exe, "%s/%s", dir, next);
    if (access(exe, X_OK) != 0) {
        printf("[pipeline] next module '%s' not built yet; stopping after this phase.\n", next);
        return 0;
    }
    printf("[pipeline] triggering %s %s\n", exe, input_file);
    fflush(stdout);
    execl(exe, exe, input_file, (char *)NULL);
    perror("execl");
    return 1;
}

/* Like run_next_module(), but tries several candidates in order and starts
 * the first one that is built. Used where a later module is optional. */
static inline int run_first_available(const char *argv0, const char *const *names,
                                      int n, const char *input_file)
{
    char dir[512], exe[600];
    path_dir(argv0, dir, sizeof dir);
    for (int i = 0; i < n; i++) {
        snprintf(exe, sizeof exe, "%s/%s", dir, names[i]);
        if (access(exe, X_OK) == 0) return run_next_module(argv0, names[i], input_file);
    }
    printf("[pipeline] next module '%s' not built yet; stopping after this phase.\n", names[0]);
    return 0;
}

#endif
