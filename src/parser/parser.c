/*
 * parser.c - Module 2: table-driven LL(1) parser for Citu
 *
 * Usage:   parser <prog.tok>
 * Reads:   prog.tok                      (written by the lexer)
 * Writes:  prog.tree    parse tree, machine-readable (input of semantic module)
 *          prog.ptree   same tree drawn for humans
 *          prog.trace   STACK | INPUT | ACTION for every step
 *          ll1_table.txt  grammar, FIRST/FOLLOW sets and the LL(1) table
 * Then:    triggers the semantic module with prog.tree.
 *
 * On a syntax error the parser reports it and keeps going, so one run lists
 * every error: a missing ';' is repaired by acting as if it were there;
 * anything else recovers in panic mode (skip to ';', 'khatam', a statement
 * keyword or end of file, then pop the stack to a symbol that can go on).
 * Any error means REJECTED.
 *
 * The grammar is stored as text below. At start-up the parser turns it into
 * productions, computes FIRST and FOLLOW, and fills the table. If any cell
 * would hold two productions it reports the conflict and refuses to run.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../common/citu.h"

/* ======================= 1. GRAMMAR ======================= */

static const char *const GRAMMAR[] = {
    "Program    -> TopList",
    "TopList    -> TopDecl TopList | eps",
    "TopDecl    -> Type id TopTail | khali id ( Params ) Block | dhancha id StructTail",
    "TopTail    -> ( Params ) Block | DeclTail",
    "StructTail -> shuro FieldList khatam ; | id ;",
    "FieldList  -> Type id DeclTail FieldList | eps",
    "Params     -> Param ParamList | eps",
    "ParamList  -> , Param ParamList | eps",
    "Param      -> Type id",
    "Block      -> shuro StmtList khatam",
    "StmtList   -> Stmt StmtList | eps",
    "Stmt       -> Decl | While | If | Break | Return | IdStmt | Block",
    "Decl       -> Type id DeclTail | dhancha id id ;",
    "DeclTail   -> [ num ] ; | ;",
    "Type       -> int16 | int32 | uint16 | uint32 | float | char",
    "While      -> jabtak ( Cond ) Block",
    "If         -> agar ( Cond ) Block Else",
    "Else       -> magar Block | eps",
    "Break      -> nikal ;",
    "Return     -> wapis RetVal ;",
    "RetVal     -> Expr | eps",
    "IdStmt     -> id IdTail ;",
    "IdTail     -> ( Args ) | Access meindalo Expr",
    "Access     -> [ Expr ] | . id | eps",
    "Cond       -> Expr Rel Expr",
    "Rel        -> < | > | =",
    "Expr       -> Factor ExprT",
    "ExprT      -> + Factor ExprT | - Factor ExprT | eps",
    "Factor     -> id FactorTail | num | ( Expr )",
    "FactorTail -> ( Args ) | [ Expr ] | . id | eps",
    "Args       -> Expr ArgList | eps",
    "ArgList    -> , Expr ArgList | eps",
};
#define NUM_RULES ((int)(sizeof(GRAMMAR) / sizeof(GRAMMAR[0])))

typedef struct { Sym lhs; int len; Sym rhs[MAX_RHS]; } Prod;

#define MAX_PROD 128
static Prod G[MAX_PROD];
static int  nprod;

static Sym any_sym(const char *name)
{
    for (int s = 0; s < NUM_SYM; s++) if (strcmp(SYM_NAME[s], name) == 0) return (Sym)s;
    fprintf(stderr, "grammar: unknown symbol '%s'\n", name);
    exit(3);
}

/* "A -> x y | z | eps"  ->  one Prod per alternative */
static void load_grammar(void)
{
    for (int r = 0; r < NUM_RULES; r++) {
        char buf[256];
        snprintf(buf, sizeof buf, "%s", GRAMMAR[r]);
        char *save, *w = strtok_r(buf, " ", &save);
        Sym lhs = any_sym(w);
        strtok_r(NULL, " ", &save);                         /* skip "->" */
        Prod cur = { lhs, 0, { 0 } };
        while ((w = strtok_r(NULL, " ", &save))) {
            if (strcmp(w, "|") == 0) { G[nprod++] = cur; cur.len = 0; continue; }
            if (strcmp(w, "eps") == 0) continue;
            cur.rhs[cur.len++] = any_sym(w);
        }
        G[nprod++] = cur;
    }
}

/* ======================= 2. FIRST / FOLLOW / TABLE ======================= */

static unsigned char first[NUM_SYM][NUM_T];   /* first[X][t]  = t in FIRST(X)   */
static unsigned char nullable[NUM_SYM];       /* X can derive eps               */
static unsigned char follow[NUM_NT][NUM_T];   /* follow[A][t] = t in FOLLOW(A)  */
static short         table[NUM_NT][NUM_T];    /* production index, -1 = error   */

/* FIRST of rhs[from..len-1] into out[]; returns 1 if the suffix is nullable */
static int first_of_seq(const Sym *rhs, int from, int len, unsigned char *out)
{
    for (int i = from; i < len; i++) {
        Sym s = rhs[i];
        if (IS_T(s)) { out[s] = 1; return 0; }
        for (int t = 0; t < NUM_T; t++) if (first[s][t]) out[t] = 1;
        if (!nullable[s]) return 0;
    }
    return 1;
}

static void compute_first(void)
{
    for (int t = 0; t < NUM_T; t++) first[t][t] = 1;
    for (int changed = 1; changed; ) {
        changed = 0;
        for (int p = 0; p < nprod; p++) {
            unsigned char f[NUM_T] = {0};
            int nul = first_of_seq(G[p].rhs, 0, G[p].len, f);
            for (int t = 0; t < NUM_T; t++)
                if (f[t] && !first[G[p].lhs][t]) { first[G[p].lhs][t] = 1; changed = 1; }
            if (nul && !nullable[G[p].lhs]) { nullable[G[p].lhs] = 1; changed = 1; }
        }
    }
}

static void compute_follow(void)
{
    follow[NT(N_PROGRAM)][T_END] = 1;
    for (int changed = 1; changed; ) {
        changed = 0;
        for (int p = 0; p < nprod; p++)
            for (int i = 0; i < G[p].len; i++) {
                Sym x = G[p].rhs[i];
                if (IS_T(x)) continue;
                unsigned char f[NUM_T] = {0};
                int nul = first_of_seq(G[p].rhs, i + 1, G[p].len, f);
                for (int t = 0; t < NUM_T; t++)
                    if ((f[t] || (nul && follow[NT(G[p].lhs)][t])) && !follow[NT(x)][t]) {
                        follow[NT(x)][t] = 1; changed = 1;
                    }
            }
    }
}

static int build_table(void)
{
    int conflicts = 0;
    for (int A = 0; A < NUM_NT; A++) for (int t = 0; t < NUM_T; t++) table[A][t] = -1;
    for (int p = 0; p < nprod; p++) {
        unsigned char f[NUM_T] = {0};
        int nul = first_of_seq(G[p].rhs, 0, G[p].len, f);
        int A = NT(G[p].lhs);
        for (int t = 0; t < NUM_T; t++) {
            if (!(f[t] || (nul && follow[A][t]))) continue;
            if (table[A][t] >= 0) {
                fprintf(stderr, "LL(1) CONFLICT at [%s, %s]: productions %d and %d\n",
                        SYM_NAME[G[p].lhs], SYM_NAME[t], table[A][t] + 1, p + 1);
                conflicts++;
            } else table[A][t] = (short)p;
        }
    }
    return conflicts;
}

static void fprint_prod(FILE *o, int p)
{
    fprintf(o, "%s ->", SYM_NAME[G[p].lhs]);
    if (G[p].len == 0) fprintf(o, " eps");
    for (int i = 0; i < G[p].len; i++) fprintf(o, " %s", SYM_NAME[G[p].rhs[i]]);
}

static void write_table_file(const char *path, int conflicts)
{
    FILE *o = fopen(path, "w");
    if (!o) { perror(path); return; }
    fprintf(o, "CITU GRAMMAR (numbered productions)\n===================================\n");
    for (int p = 0; p < nprod; p++) { fprintf(o, "%3d. ", p + 1); fprint_prod(o, p); fprintf(o, "\n"); }

    fprintf(o, "\nFIRST / FOLLOW SETS\n===================\n");
    for (int A = NUM_T; A < NUM_SYM; A++) {
        fprintf(o, "%-11s FIRST  = {", SYM_NAME[A]);
        for (int t = 0; t < NUM_T; t++) if (first[A][t]) fprintf(o, " %s", SYM_NAME[t]);
        if (nullable[A]) fprintf(o, " eps");
        fprintf(o, " }\n%-11s FOLLOW = {", "");
        for (int t = 0; t < NUM_T; t++) if (follow[NT(A)][t]) fprintf(o, " %s", SYM_NAME[t]);
        fprintf(o, " }\n");
    }

    /* the full table is 32 x 31; list the filled cells row by row */
    fprintf(o, "\nLL(1) PARSING TABLE  (M[NonTerminal, lookahead] = production #; any other cell = error)\n");
    fprintf(o, "=====================================================================================\n");
    for (int A = 0; A < NUM_NT; A++) {
        fprintf(o, "%-11s:", SYM_NAME[A + NUM_T]);
        for (int t = 0; t < NUM_T; t++)
            if (table[A][t] >= 0) fprintf(o, "  %s=%d", SYM_NAME[t], table[A][t] + 1);
        fprintf(o, "\n");
    }
    fprintf(o, "\n%s\n", conflicts ? "CONFLICTS FOUND: grammar is NOT LL(1)"
                                   : "No conflicts: every cell holds at most one production.");
    fclose(o);
}

/* ======================= 3. READ THE .tok FILE ======================= */

static Token *toks;
static int    ntoks;

static int read_tokens(const char *path)
{
    FILE *in = fopen(path, "r");
    if (!in) { perror(path); return 0; }
    int cap = 256;
    toks = malloc((size_t)cap * sizeof(Token));
    char buf[512], name[32], lex[MAX_LEXEME];
    int line, col;
    while (fgets(buf, sizeof buf, in)) {
        if (buf[0] == '#' || buf[0] == '\n') continue;
        if (sscanf(buf, "%d\t%d\t%31[^\t]\t%63[^\n]", &line, &col, name, lex) != 4) {
            fprintf(stderr, "%s: malformed line: %s", path, buf);
            fclose(in); return 0;
        }
        Sym s = sym_from_name(name);
        if (s == NUM_T) { fprintf(stderr, "%s: unknown token '%s'\n", path, name); fclose(in); return 0; }
        if (ntoks + 1 >= cap) { cap *= 2; toks = realloc(toks, (size_t)cap * sizeof(Token)); }
        toks[ntoks].sym = s; toks[ntoks].line = line; toks[ntoks].col = col;
        strcpy(toks[ntoks].lex, lex);
        ntoks++;
    }
    fclose(in);
    /* append end marker $ */
    toks[ntoks].sym  = T_END;
    toks[ntoks].line = ntoks ? toks[ntoks - 1].line : 1;
    toks[ntoks].col  = 0;
    strcpy(toks[ntoks].lex, "$");
    ntoks++;
    return 1;
}

/* ======================= 4. PARSE TREE ======================= */

typedef struct Node {
    Sym  sym;
    int  prod;                       /* production used (non-terminals)  */
    char lex[MAX_LEXEME];            /* lexeme (terminals)               */
    int  line, col;
    int  nkids;
    struct Node *kid[MAX_RHS];
} Node;

static int nnodes;

static Node *new_node(Sym s)
{
    Node *n = calloc(1, sizeof(Node));
    n->sym = s;
    n->prod = -1;
    nnodes++;
    return n;
}

static void free_tree(Node *n)
{
    if (!n) return;
    for (int i = 0; i < n->nkids; i++) free_tree(n->kid[i]);
    free(n);
}

/* machine-readable, pre-order, one node per line */
static void write_tree(FILE *o, Node *n, int depth)
{
    if (IS_T(n->sym))
        fprintf(o, "%d\tT\t%s\t%d\t%d\t%s\n", depth, SYM_NAME[n->sym], n->line, n->col, n->lex);
    else
        fprintf(o, "%d\tN\t%s\t%d\n", depth, SYM_NAME[n->sym], n->prod + 1);
    for (int i = 0; i < n->nkids; i++) write_tree(o, n->kid[i], depth + 1);
}

/* human-readable drawing */
static void draw_tree(FILE *o, Node *n, char *prefix, int last, int root)
{
    fprintf(o, "%s%s", prefix, root ? "" : (last ? "`-- " : "|-- "));
    if (IS_T(n->sym))       fprintf(o, "%s  '%s'\n", SYM_NAME[n->sym], n->lex);
    else if (n->nkids == 0) fprintf(o, "%s -> eps\n", SYM_NAME[n->sym]);
    else                    fprintf(o, "%s\n", SYM_NAME[n->sym]);
    size_t len = strlen(prefix);
    if (!root) strcat(prefix, last ? "    " : "|   ");
    for (int i = 0; i < n->nkids; i++) draw_tree(o, n->kid[i], prefix, i == n->nkids - 1, 0);
    prefix[len] = '\0';
}

/* ======================= 5. LL(1) DRIVER ======================= */

#define COL_W 44

static void clip(char *dst, const char *src)
{
    size_t n = strlen(src);
    if (n <= COL_W) { strcpy(dst, src); return; }
    memcpy(dst, src, COL_W - 3);
    strcpy(dst + COL_W - 3, "...");
}

/* ---- syntax errors: clearer messages + panic-mode recovery ---- */

#define MAX_SYNTAX_ERRORS 20
static int nsyntax;

static int starts_stmt(Sym t)            /* can token t begin a statement? */
{
    return table[NT(N_STMT)][t] >= 0;
}

/* where a ';' that is missing would have gone: just after the previous token */
static void prev_pos(int ip, int *line, int *col)
{
    if (ip == 0) { *line = 1; *col = 1; return; }
    *line = toks[ip - 1].line;
    *col  = toks[ip - 1].col + (int)strlen(toks[ip - 1].lex);
}

/* returns 1 when the error is a missing ';' (the caller then repairs it) */
static int syntax_error(int ip, Sym X)
{
    Token *a = &toks[ip];
    char msg[400];
    int line = a->line, col = a->col;

    /* which terminals would have been fine here? */
    Sym ok[NUM_T]; int nok = 0;
    if (IS_T(X)) ok[nok++] = X;
    else for (int t = 0; t < NUM_T; t++) if (table[NT(X)][t] >= 0) ok[nok++] = (Sym)t;

    int in_expr_tail = (X == N_EXPRT || X == N_FACTORTAIL || X == N_IDTAIL || X == N_RETVAL || X == N_ACCESS);
    int missing_semi = (X == T_SEMI || in_expr_tail) && (starts_stmt(a->sym) || a->sym == T_KHATAM);

    if (missing_semi) {
        prev_pos(ip, &line, &col);
        snprintf(msg, sizeof msg, "missing ';' after line %d", line);
    } else if (nok == 1 && ok[0] == T_SHURO) {
        snprintf(msg, sizeof msg, "expected 'shuro' but found '%s' (Citu requires shuro ... khatam around every block)", a->lex);
    } else if (X == N_FACTOR || X == N_EXPR || X == N_COND) {
        snprintf(msg, sizeof msg, "expected a value (a name, a number or '(') but found '%s'", a->lex);
    } else if (a->sym == T_MAGAR) {
        snprintf(msg, sizeof msg, "'magar' must come straight after the khatam of an 'agar' block");
    } else if (nok == 1) {
        snprintf(msg, sizeof msg, "expected '%s' but found '%s'", SYM_NAME[ok[0]], a->lex);
    } else if (a->sym == T_END) {
        snprintf(msg, sizeof msg, "unexpected end of file (a 'khatam' may be missing)");
    } else {
        int k = snprintf(msg, sizeof msg, "unexpected '%s' in %s; expected one of:", a->lex, SYM_NAME[X]);
        for (int i = 0; i < nok && k < (int)sizeof msg - 16; i++)
            k += snprintf(msg + k, sizeof msg - (size_t)k, " %s", SYM_NAME[ok[i]]);
    }
    fprintf(stderr, "Syntax error (line %d, col %d): %s\n", line, col, msg);
    nsyntax++;
    return missing_semi;
}

/* statement keywords where skipping can safely stop and parsing restart */
static int is_sync_keyword(Sym t)
{
    switch (t) {
    case T_JABTAK: case T_AGAR: case T_NIKAL: case T_WAPIS: case T_DHANCHA:
    case T_INT16: case T_INT32: case T_UINT16: case T_UINT32: case T_FLOAT: case T_CHAR:
        return 1;
    default:
        return 0;
    }
}

/* Repair for a missing ';': act as if it were there. Pop the stack down to
   the ';' the parser was heading for and drop it, without reading input. */
static int insert_semicolon(Sym *sst, int *top)
{
    for (int i = *top - 1; i > 0; i--)
        if (sst[i] == T_SEMI) { *top = i; return 1; }
    return 0;
}

/* Panic mode: skip input up to a synchronising token: ';' (consumed),
   'khatam', a statement keyword, or $. A whole shuro ... khatam block met
   while skipping is skipped as one piece, so its khatam isn't mistaken for
   the end of the enclosing block. Then pop the stack until its top can go
   on with the current token: a terminal equal to it, a non-terminal with a
   table entry for it (normally StmtList), or the bottom $. */
static void recover(Sym *sst, int *top, int *ip)
{
    int depth = 0;
    for (;;) {
        Sym t = toks[*ip].sym;
        if (t == T_END) break;
        if (depth == 0 && (t == T_SEMI || t == T_KHATAM || is_sync_keyword(t))) break;
        if (t == T_SHURO) depth++;
        else if (t == T_KHATAM) depth--;
        (*ip)++;
    }
    if (toks[*ip].sym == T_SEMI) (*ip)++;
    Sym a = toks[*ip].sym;
    while (*top > 1) {
        Sym X = sst[*top - 1];
        if (IS_T(X) ? X == a : table[NT(X)][a] >= 0) break;
        (*top)--;
    }
}

static Node *parse(FILE *tr)
{
    int cap = 1024, top = 0;
    Sym   *sst = malloc((size_t)cap * sizeof(Sym));      /* symbol stack          */
    Node **nst = malloc((size_t)cap * sizeof(Node *));   /* node each symbol fills */
    Node *root = new_node(N_PROGRAM);
    sst[top] = T_END;     nst[top++] = NULL;
    sst[top] = N_PROGRAM; nst[top++] = root;

    fprintf(tr, "%-5s| %-*s | %-*s | %s\n", "STEP", COL_W, "STACK (top on left)", COL_W, "INPUT", "ACTION");
    for (int i = 0; i < 6 + COL_W + 3 + COL_W + 3 + 40; i++) fputc('-', tr);
    fputc('\n', tr);

    char sbuf[2048], ibuf[2048], c1[COL_W + 1], c2[COL_W + 1], act[160];
    int ip = 0, step = 1, done = 0, last_err_ip = -1;

    for (;;) {
        Sym X = sst[top - 1];
        Token *a = &toks[ip];

        sbuf[0] = ibuf[0] = '\0';
        for (int i = top - 1; i >= 0 && strlen(sbuf) < 200; i--) { strcat(sbuf, SYM_NAME[sst[i]]); strcat(sbuf, " "); }
        for (int i = ip; i < ntoks && strlen(ibuf) < 200; i++)   { strcat(ibuf, SYM_NAME[toks[i].sym]); strcat(ibuf, " "); }
        clip(c1, sbuf); clip(c2, ibuf);

        if (X == T_END && a->sym == T_END) {
            fprintf(tr, "%-5d| %-*s | %-*s | %s\n", step, COL_W, c1, COL_W, c2, nsyntax ? "END (with errors)" : "ACCEPT");
            done = 1;
            break;
        }
        int bad = IS_T(X) ? (X != a->sym) : (table[NT(X)][a->sym] < 0);
        if (bad) {
            if (ip == last_err_ip) {                      /* no progress since the last error: */
                if (a->sym == T_END) { top = 1; continue; }       /* nothing left to read */
                ip++; continue;                                    /* drop one token      */
            }
            fprintf(tr, "%-5d| %-*s | %-*s | ERROR: %s %s, recovering\n", step, COL_W, c1, COL_W, c2,
                    IS_T(X) ? "expected" : "no rule for", SYM_NAME[X]);
            int semi = syntax_error(ip, X);
            if (nsyntax >= MAX_SYNTAX_ERRORS) { fprintf(stderr, "too many syntax errors, stopping\n"); break; }
            if (!(semi && insert_semicolon(sst, &top))) recover(sst, &top, &ip);
            last_err_ip = ip;
            step++;
            continue;
        }
        if (IS_T(X)) {
            snprintf(act, sizeof act, "match '%s'", a->lex);
            Node *n = nst[top - 1];
            strcpy(n->lex, a->lex);
            n->line = a->line; n->col = a->col;
            top--; ip++;
        } else {
            int p = table[NT(X)][a->sym];
            int k = snprintf(act, sizeof act, "%d: %s ->", p + 1, SYM_NAME[X]);
            if (G[p].len == 0) snprintf(act + k, sizeof act - (size_t)k, " eps");
            for (int i = 0; i < G[p].len; i++)
                k += snprintf(act + k, sizeof act - (size_t)k, " %s", SYM_NAME[G[p].rhs[i]]);

            Node *parent = nst[top - 1];
            top--;
            parent->prod  = p;
            parent->nkids = G[p].len;
            for (int i = 0; i < G[p].len; i++) parent->kid[i] = new_node(G[p].rhs[i]);
            if (top + G[p].len >= cap) {
                cap *= 2;
                sst = realloc(sst, (size_t)cap * sizeof(Sym));
                nst = realloc(nst, (size_t)cap * sizeof(Node *));
            }
            for (int i = G[p].len - 1; i >= 0; i--) { sst[top] = G[p].rhs[i]; nst[top++] = parent->kid[i]; }
        }
        fprintf(tr, "%-5d| %-*s | %-*s | %s\n", step, COL_W, c1, COL_W, c2, act);
        step++;
    }
    int ok = done && nsyntax == 0;
    fprintf(tr, "\n%s after %d steps", ok ? "ACCEPTED" : "REJECTED", step);
    if (nsyntax) fprintf(tr, " (%d syntax error%s)", nsyntax, nsyntax == 1 ? "" : "s");
    fprintf(tr, "\n");
    free(sst); free(nst);
    if (!ok) { free_tree(root); return NULL; }
    return root;
}

/* ======================= main ======================= */

int main(int argc, char **argv)
{
    if (argc < 2) { fprintf(stderr, "usage: %s <prog.tok>\n", argv[0]); return 2; }
    const char *tok_path = argv[1];

    char dir[512], stem[256], p_table[800], p_trace[800], p_tree[800], p_ptree[800];
    path_dir(tok_path, dir, sizeof dir);
    path_stem(tok_path, stem, sizeof stem);
    snprintf(p_table, sizeof p_table, "%s/ll1_table.txt", dir);
    snprintf(p_trace, sizeof p_trace, "%s/%s.trace", dir, stem);
    snprintf(p_tree,  sizeof p_tree,  "%s/%s.tree",  dir, stem);
    snprintf(p_ptree, sizeof p_ptree, "%s/%s.ptree", dir, stem);

    load_grammar();
    compute_first();
    compute_follow();
    int conflicts = build_table();
    write_table_file(p_table, conflicts);
    if (conflicts) return 1;

    if (!read_tokens(tok_path)) return 1;

    FILE *tr = fopen(p_trace, "w");
    if (!tr) { perror(p_trace); return 1; }
    fprintf(tr, "# CITU-TRACE v1 input=%s\n", tok_path);
    Node *root = parse(tr);
    fclose(tr);
    if (!root) { fprintf(stderr, "[parser] REJECTED with %d syntax error(s), see %s\n", nsyntax, p_trace); return 1; }

    FILE *o = fopen(p_tree, "w");
    if (!o) { perror(p_tree); return 1; }
    fprintf(o, "# CITU-TREE v1 input=%s\n", tok_path);
    fprintf(o, "# DEPTH\tN\tNONTERMINAL\tPROD\n# DEPTH\tT\tTOKEN\tLINE\tCOL\tLEXEME\n");
    write_tree(o, root, 0);
    fprintf(o, "# END nodes=%d\n", nnodes);
    fclose(o);

    o = fopen(p_ptree, "w");
    if (o) {
        char prefix[4096] = "";
        draw_tree(o, root, prefix, 1, 1);
        fclose(o);
    }

    printf("[parser] %s ACCEPTED -> %s (%d nodes), %s, %s\n", tok_path, p_tree, nnodes, p_ptree, p_trace);
    free_tree(root);
    free(toks);
    return run_next_module(argv[0], "semantic", p_tree);
}
