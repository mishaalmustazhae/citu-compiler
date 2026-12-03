/*
 * icg.c - Module 4: intermediate code generation (three-address code)
 *
 * Usage:   icg <prog.atree>
 * Reads:   prog.atree   annotated parse tree (written by the semantic module)
 *          prog.sym     symbol table (same folder, same stem)
 * Writes:  prog.tac     quadruples: IDX OP ARG1 ARG2 RESULT
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../common/citu.h"

/* ======================= 1. ANNOTATED TREE (read from .atree) ======================= */

typedef struct Node {
    Sym  sym;
    int  is_t;
    int  prod;
    char lex[MAX_LEXEME];
    int  line, col;
    char type[48];
    int  symid;
    int  nkids;
    struct Node *kid[MAX_RHS];
} Node;

static int nnodes;

static Sym sym_by_name(const char *name, int terminal)
{
    int lo = terminal ? 0 : NUM_T, hi = terminal ? NUM_T : NUM_SYM;
    for (int s = lo; s < hi; s++) if (strcmp(SYM_NAME[s], name) == 0) return (Sym)s;
    return NUM_SYM;
}

/* N rows: DEPTH N NONTERMINAL PROD TYPE SYMID
   T rows: DEPTH T TOKEN LINE COL LEXEME TYPE SYMID */
static Node *read_atree(const char *path)
{
    FILE *in = fopen(path, "r");
    if (!in) { perror(path); return NULL; }
    Node *stack[512] = {0}, *root = NULL;
    char buf[512];
    int lineno = 0;
    while (fgets(buf, sizeof buf, in)) {
        lineno++;
        if (buf[0] == '#' || buf[0] == '\n') continue;
        buf[strcspn(buf, "\n")] = '\0';
        char *f[10]; int nf = 0;
        for (char *p = strtok(buf, "\t"); p && nf < 10; p = strtok(NULL, "\t")) f[nf++] = p;
        int is_t = nf > 1 && f[1][0] == 'T';
        if (nf != (is_t ? 8 : 6)) { fprintf(stderr, "%s:%d: malformed line\n", path, lineno); fclose(in); return NULL; }

        Node *n = calloc(1, sizeof(Node));
        int depth = atoi(f[0]);
        n->is_t = is_t;
        n->sym = sym_by_name(f[2], is_t);
        if (n->sym == NUM_SYM) { fprintf(stderr, "%s:%d: unknown symbol '%s'\n", path, lineno, f[2]); fclose(in); return NULL; }
        if (is_t) {
            n->line = atoi(f[3]); n->col = atoi(f[4]);
            snprintf(n->lex, sizeof n->lex, "%s", f[5]);
            snprintf(n->type, sizeof n->type, "%s", f[6]);
            n->symid = strcmp(f[7], "-") ? atoi(f[7]) : -1;
        } else {
            n->prod = atoi(f[3]);
            snprintf(n->type, sizeof n->type, "%s", f[4]);
            n->symid = strcmp(f[5], "-") ? atoi(f[5]) : -1;
        }
        nnodes++;
        if (depth == 0) root = n;
        else {
            Node *parent = stack[depth - 1];
            if (!parent || parent->nkids >= MAX_RHS) { fprintf(stderr, "%s:%d: bad tree shape\n", path, lineno); fclose(in); return NULL; }
            parent->kid[parent->nkids++] = n;
        }
        stack[depth] = n;
    }
    fclose(in);
    return root;
}

/* ======================= 2. SYMBOL TABLE (read from .sym) ======================= */

typedef struct {
    int  id;
    char name[32];
    char kind[8];                /* var | param | func */
    char type[48];
    int  scope;
} SymRec;

typedef struct {
    char name[32];
    char ret[48];
    int  nparams;
} FuncRec;

static SymRec  syms[2048];  static int nsyms;
static FuncRec funcs[128];  static int nfuncs;

static int read_sym(const char *path)
{
    FILE *in = fopen(path, "r");
    if (!in) { perror(path); return 0; }
    char buf[512];
    while (fgets(buf, sizeof buf, in)) {
        if (buf[0] == '#') {
            int e = 0;
            if (sscanf(buf, "# END scopes=%*d symbols=%*d errors=%d", &e) == 1 && e) {
                fprintf(stderr, "%s reports %d semantic error(s); refusing to generate code\n", path, e);
                fclose(in); return 0;
            }
            continue;
        }
        buf[strcspn(buf, "\n")] = '\0';
        char *f[10]; int nf = 0;
        for (char *p = strtok(buf, "\t"); p && nf < 10; p = strtok(NULL, "\t")) f[nf++] = p;
        if (nf == 9 && strcmp(f[0], "SYM") == 0) {
            SymRec *s = &syms[nsyms++];
            s->id = atoi(f[1]);
            snprintf(s->name, sizeof s->name, "%s", f[2]);
            snprintf(s->kind, sizeof s->kind, "%s", f[3]);
            snprintf(s->type, sizeof s->type, "%s", f[4]);
            s->scope = atoi(f[5]);
        } else if (nf == 6 && strcmp(f[0], "FUNC") == 0) {
            FuncRec *fr = &funcs[nfuncs++];
            snprintf(fr->name, sizeof fr->name, "%s", f[1]);
            snprintf(fr->ret, sizeof fr->ret, "%s", f[2]);
            fr->nparams = atoi(f[3]);
        }
    }
    fclose(in);
    return 1;
}

/* ======================= main ======================= */

int main(int argc, char **argv)
{
    if (argc < 2) { fprintf(stderr, "usage: %s <prog.atree>\n", argv[0]); return 2; }
    const char *atree_path = argv[1];
    char dir[512], stem[256], p_sym[800], p_tac[800];
    path_dir(atree_path, dir, sizeof dir);
    path_stem(atree_path, stem, sizeof stem);
    snprintf(p_sym, sizeof p_sym, "%s/%s.sym", dir, stem);
    snprintf(p_tac, sizeof p_tac, "%s/%s.tac", dir, stem);

    Node *root = read_atree(atree_path);
    if (!root || root->sym != N_PROGRAM) { fprintf(stderr, "[icg] cannot read an annotated tree from %s\n", atree_path); return 1; }
    if (!read_sym(p_sym)) return 1;

    FILE *o = fopen(p_tac, "w");
    if (!o) { perror(p_tac); return 1; }
    fprintf(o, "# CITU-TAC v1 input=%s\n# IDX\tOP\tARG1\tARG2\tRESULT\n", atree_path);
    fprintf(o, "# END quads=0 temps=0 labels=0\n");
    fclose(o);

    printf("[icg] %s + %s -> %s (%d nodes, %d symbols, %d functions)\n",
           atree_path, p_sym, p_tac, nnodes, nsyms, nfuncs);
    return 0;
}
