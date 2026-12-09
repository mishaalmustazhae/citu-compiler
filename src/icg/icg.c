/*
 * icg.c - Module 4: intermediate code generation (three-address code)
 *
 * Usage:   icg <prog.atree>
 * Reads:   prog.atree   annotated parse tree (written by the semantic module)
 *          prog.sym     symbol table (same folder, same stem)
 * Writes:  prog.tac     quadruples: IDX OP ARG1 ARG2 RESULT
 *          prog.ptac    the same code written as readable statements
 *          Both carry "line N: <source>" notes before each statement's code;
 *          the source path is found by following the file headers
 *          .atree -> .tree -> .tok -> .citu (comments only, quads unchanged).
 * Then:    triggers opt1 with prog.tac, or codegen if opt1 is not built yet.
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

/* ======================= 3. QUADRUPLES ======================= */

typedef enum {
    OP_ASSIGN, OP_ADD, OP_SUB,
    OP_INDEX, OP_STIDX, OP_FIELD, OP_STFLD,
    OP_IFLT, OP_IFGT, OP_IFEQ, OP_IFGE, OP_IFLE, OP_IFNE,
    OP_GOTO, OP_LABEL,
    OP_PARAM, OP_CALL, OP_RET,
    OP_FUNC, OP_ENDFUNC, OP_GLOBAL,
    NUM_OPS
} TacOp;

static const char *OP_NAME[NUM_OPS] = {
    "ASSIGN", "ADD", "SUB",
    "INDEX", "STIDX", "FIELD", "STFLD",
    "IFLT", "IFGT", "IFEQ", "IFGE", "IFLE", "IFNE",
    "GOTO", "LABEL",
    "PARAM", "CALL", "RET",
    "FUNC", "ENDFUNC", "GLOBAL"
};

typedef struct {
    TacOp op;
    char  arg1[48], arg2[48], result[48];
} Quad;

static Quad *code;
static int   nquads, capquads;
static int   ntemp, nlabel;

static void emit(TacOp op, const char *a1, const char *a2, const char *r)
{
    if (nquads == capquads) {
        capquads = capquads ? capquads * 2 : 256;
        code = realloc(code, (size_t)capquads * sizeof(Quad));
    }
    Quad *q = &code[nquads++];
    q->op = op;
    snprintf(q->arg1,   sizeof q->arg1,   "%s", a1 ? a1 : "-");
    snprintf(q->arg2,   sizeof q->arg2,   "%s", a2 ? a2 : "-");
    snprintf(q->result, sizeof q->result, "%s", r  ? r  : "-");
}

/* operands are short strings: temps t1.., labels L1.., literals, variable names */
typedef char Place[48];

static void new_temp(Place p)  { snprintf(p, sizeof(Place), "t%d", ++ntemp); }
static void new_label(Place p) { snprintf(p, sizeof(Place), "L%d", ++nlabel); }

static SymRec *sym_by_id(int id)
{
    for (int i = 0; i < nsyms; i++) if (syms[i].id == id) return &syms[i];
    return NULL;
}

/* A variable is written by its name. If another variable or parameter in the
   program has the same name (shadowing, or the same local name in two
   functions), it is written name@id so later modules can't mix them up. */
static void var_name(int symid, Place out)
{
    SymRec *s = sym_by_id(symid);
    if (!s) { snprintf(out, sizeof(Place), "?%d", symid); return; }
    int same = 0;
    for (int i = 0; i < nsyms; i++)
        if (strcmp(syms[i].kind, "func") && strcmp(syms[i].name, s->name) == 0) same++;
    if (same > 1 && strcmp(s->kind, "func")) snprintf(out, sizeof(Place), "%s@%d", s->name, s->id);
    else snprintf(out, sizeof(Place), "%s", s->name);
}

/* ======================= 4. GENERATION ======================= */

static void gen_expr(Node *expr, Place out);

/* f(a, b) : every argument is evaluated first, then PARAM a ; PARAM b ;
   CALL f 2 t.  out == NULL means the result is not used (call statement). */
static void gen_call(Node *idn, Node *args, char *out)
{
    Place vals[64];
    int n = 0;
    if (args->nkids) {
        gen_expr(args->kid[0], vals[n++]);
        for (Node *al = args->kid[1]; al->nkids && n < 64; al = al->kid[2]) gen_expr(al->kid[1], vals[n++]);
    }
    for (int i = 0; i < n; i++) emit(OP_PARAM, vals[i], NULL, NULL);
    char cnt[16];
    snprintf(cnt, sizeof cnt, "%d", n);
    if (out) new_temp(out);
    emit(OP_CALL, idn->lex, cnt, out);
}

/* Factor -> id FactorTail | num | ( Expr ) */
static void gen_factor(Node *f, Place out)
{
    Node *k = f->kid[0];
    if (k->sym == T_NUM) { snprintf(out, sizeof(Place), "%.47s", k->lex); return; }
    if (k->sym == T_LP)  { gen_expr(f->kid[1], out); return; }
    Node *tail = f->kid[1];
    if (tail->nkids == 0) { var_name(k->symid, out); return; }
    Sym first = tail->kid[0]->sym;
    if (first == T_LB) {                                 /* a[i]  ->  INDEX a i t */
        Place arr, idx;
        var_name(k->symid, arr);
        gen_expr(tail->kid[1], idx);
        new_temp(out);
        emit(OP_INDEX, arr, idx, out);
        return;
    }
    if (first == T_DOT) {                                /* p.x   ->  FIELD p x t */
        Place rec;
        var_name(k->symid, rec);
        new_temp(out);
        emit(OP_FIELD, rec, tail->kid[1]->lex, out);
        return;
    }
    gen_call(k, tail->kid[1], out);                      /* f(args) -> CALL f n t */
}

/* Expr -> Factor ExprT : a + b - c becomes t1 = a + b ; t2 = t1 - c */
static void gen_expr(Node *expr, Place out)
{
    Place left;
    gen_factor(expr->kid[0], left);
    for (Node *et = expr->kid[1]; et->nkids; et = et->kid[2]) {
        Place right, t;
        gen_factor(et->kid[1], right);
        new_temp(t);
        emit(et->kid[0]->sym == T_PLUS ? OP_ADD : OP_SUB, left, right, t);
        snprintf(left, sizeof left, "%s", t);
    }
    snprintf(out, sizeof(Place), "%s", left);
}

static void gen_stmtlist(Node *sl);

/* IdStmt -> id IdTail ;   IdTail -> Access meindalo Expr */
static void gen_idstmt(Node *s)
{
    Node *idn = s->kid[0], *tail = s->kid[1];
    if (tail->kid[0]->sym == T_LP) { gen_call(idn, tail->kid[1], NULL); return; }   /* f(args); */
    Node *access = tail->kid[0];
    Place val, var, idx;
    var_name(idn->symid, var);
    if (access->nkids && access->kid[0]->sym == T_LB)   /* index is evaluated before the value */
        gen_expr(access->kid[1], idx);
    gen_expr(tail->kid[2], val);
    if (access->nkids == 0)                                   /* x meindalo e     */
        emit(OP_ASSIGN, val, NULL, var);
    else if (access->kid[0]->sym == T_LB)                     /* a[i] meindalo e  */
        emit(OP_STIDX, val, idx, var);
    else                                                      /* p.x meindalo e   */
        emit(OP_STFLD, val, access->kid[1]->lex, var);
}

/* exit labels of the enclosing jabtak loops; nikal jumps to the top one */
static Place exit_label[64];
static int   loop_depth;

/* Cond -> Expr Rel Expr.  Emit a jump to 'target' when the condition is
   FALSE, so the code for the true case simply follows (fall-through). */
static void gen_cond_false(Node *cond, const char *target)
{
    Place a, b;
    gen_expr(cond->kid[0], a);
    gen_expr(cond->kid[2], b);
    TacOp op;
    switch (cond->kid[1]->kid[0]->sym) {
    case T_LT: op = OP_IFGE; break;            /* not (a < b)  is  a >= b */
    case T_GT: op = OP_IFLE; break;            /* not (a > b)  is  a <= b */
    default:   op = OP_IFNE; break;            /* not (a = b)  is  a != b */
    }
    emit(op, a, b, target);
}

/* jabtak ( C ) Block
 *     LABEL Ltop ; if not C goto Lend ; body ; GOTO Ltop ; LABEL Lend */
static void gen_while(Node *w)
{
    Place top, end;
    new_label(top); new_label(end);
    emit(OP_LABEL, NULL, NULL, top);
    gen_cond_false(w->kid[2], end);
    snprintf(exit_label[loop_depth++], sizeof(Place), "%s", end);
    gen_stmtlist(w->kid[4]->kid[1]);
    loop_depth--;
    emit(OP_GOTO, NULL, NULL, top);
    emit(OP_LABEL, NULL, NULL, end);
}

/* agar ( C ) Block [ magar Block ]
 *   no magar:  if not C goto Lend ; then ; LABEL Lend
 *   magar:     if not C goto Lelse ; then ; GOTO Lend ; LABEL Lelse ; else ; LABEL Lend */
static void gen_if(Node *n)
{
    Place lelse, lend;
    Node *els = n->kid[5];
    new_label(lelse);
    gen_cond_false(n->kid[2], lelse);
    gen_stmtlist(n->kid[4]->kid[1]);
    if (els->nkids == 0) { emit(OP_LABEL, NULL, NULL, lelse); return; }
    new_label(lend);
    emit(OP_GOTO, NULL, NULL, lend);
    emit(OP_LABEL, NULL, NULL, lelse);
    gen_stmtlist(els->kid[1]->kid[1]);
    emit(OP_LABEL, NULL, NULL, lend);
}

/* ---- source-line notes: "# line N: <source>" before a statement's quads ---- */

static char **src_lines;      /* the original .citu, one entry per line (NULL if unknown) */
static int    nsrc_lines;
typedef struct { int quad, line; } LineMark;
static LineMark marks[4096];
static int      nmarks;

/* first line of a file: "# CITU-xxx v1 input=PATH" or "... source=PATH" -> PATH */
static int header_path(const char *file, const char *key, char *out, size_t n)
{
    FILE *f = fopen(file, "r");
    if (!f) return 0;
    char buf[1024];
    int ok = 0;
    if (fgets(buf, sizeof buf, f)) {
        char *p = strstr(buf, key);
        if (p) {
            p += strlen(key);
            p[strcspn(p, " \t\r\n")] = '\0';
            snprintf(out, n, "%s", p);
            ok = 1;
        }
    }
    fclose(f);
    return ok;
}

/* follow the file headers back to the source: .atree -> .tree -> .tok -> .citu */
static void load_source(const char *atree_path)
{
    char tree[1024], tok[1024], src[1024];
    if (!header_path(atree_path, "input=", tree, sizeof tree) ||
        !header_path(tree, "input=", tok, sizeof tok) ||
        !header_path(tok, "source=", src, sizeof src)) return;
    FILE *f = fopen(src, "r");
    if (!f) return;
    char buf[1024];
    int cap = 0;
    while (fgets(buf, sizeof buf, f)) {
        if (nsrc_lines == cap) { cap = cap ? cap * 2 : 256; src_lines = realloc(src_lines, (size_t)cap * sizeof(char *)); }
        char *t = buf;
        while (*t == ' ' || *t == '\t') t++;          /* trim */
        size_t len = strcspn(t, "\r\n");
        while (len && (t[len - 1] == ' ' || t[len - 1] == '\t')) len--;
        src_lines[nsrc_lines] = malloc(len + 1);
        memcpy(src_lines[nsrc_lines], t, len);
        src_lines[nsrc_lines][len] = '\0';
        nsrc_lines++;
    }
    fclose(f);
}

static void mark_line(int line)
{
    if (!src_lines || line < 1 || line > nsrc_lines || nmarks == 4096) return;
    if (nmarks && marks[nmarks - 1].line == line) return;     /* same source line: one note is enough */
    if (nmarks && marks[nmarks - 1].quad == nquads) marks[nmarks - 1].line = line;   /* nothing emitted since: replace */
    else { marks[nmarks].quad = nquads; marks[nmarks].line = line; nmarks++; }
}

static int first_line(Node *n)
{
    while (n && !n->is_t) n = n->nkids ? n->kid[0] : NULL;
    return n ? n->line : 0;
}

/* print every note attached just before quad i */
static void print_marks(FILE *o, int i, const char *prefix)
{
    for (int k = 0; k < nmarks; k++)
        if (marks[k].quad == i) fprintf(o, "%sline %d: %s\n", prefix, marks[k].line, src_lines[marks[k].line - 1]);
}

static void gen_stmt(Node *stmt)
{
    Node *s = stmt->kid[0];
    if (s->sym != N_DECL && s->sym != N_BLOCK) mark_line(first_line(s));
    switch (s->sym) {
    case N_DECL:   break;                        /* storage comes from .sym, no code */
    case N_IDSTMT: gen_idstmt(s); break;
    case N_BLOCK:  gen_stmtlist(s->kid[1]); break;
    case N_WHILE:  gen_while(s); break;
    case N_IF:     gen_if(s); break;
    case N_BREAK:  emit(OP_GOTO, NULL, NULL, exit_label[loop_depth - 1]); break;  /* semantic guaranteed depth > 0 */
    case N_RETURN:                                /* wapis e ;  ->  RET e    wapis ;  ->  RET */
        if (s->kid[1]->nkids) { Place v; gen_expr(s->kid[1]->kid[0], v); emit(OP_RET, v, NULL, NULL); }
        else emit(OP_RET, NULL, NULL, NULL);
        break;
    default:
        fprintf(stderr, "[icg] line %d: '%s' statements not supported yet\n", s->kid[0]->line, s->kid[0]->lex);
    }
}

static void gen_stmtlist(Node *sl)
{
    for (; sl->nkids; sl = sl->kid[1]) gen_stmt(sl->kid[0]);
}

static void gen_block(Node *block)
{
    gen_stmtlist(block->kid[1]);
}

static void gen_function(Node *idn, int nparams, Node *block)
{
    char np[16];
    snprintf(np, sizeof np, "%d", nparams);
    mark_line(idn->line);
    emit(OP_FUNC, idn->lex, np, NULL);
    gen_block(block);
    if (nquads == 0 || code[nquads - 1].op != OP_RET) emit(OP_RET, NULL, NULL, NULL);  /* fall off the end */
    emit(OP_ENDFUNC, idn->lex, NULL, NULL);
}

static int nparams_of(const char *fname)
{
    for (int i = 0; i < nfuncs; i++) if (strcmp(funcs[i].name, fname) == 0) return funcs[i].nparams;
    return 0;
}

static void gen_program(Node *program)
{
    /* global data first, straight from the symbol table */
    for (int i = 0; i < nsyms; i++)
        if (syms[i].scope == 0 && strcmp(syms[i].kind, "var") == 0) {
            Place v; var_name(syms[i].id, v);
            emit(OP_GLOBAL, v, syms[i].type, NULL);
        }
    /* then every function, in source order */
    for (Node *tl = program->kid[0]; tl->nkids; tl = tl->kid[1]) {
        Node *td = tl->kid[0];
        Sym k = td->kid[0]->sym;
        if (k == T_KHALI)
            gen_function(td->kid[1], nparams_of(td->kid[1]->lex), td->kid[5]);
        else if (k == N_TYPE && td->kid[2]->kid[0]->sym == T_LP)
            gen_function(td->kid[1], nparams_of(td->kid[1]->lex), td->kid[2]->kid[3]);
    }
}

static int write_tac(const char *path, const char *input)
{
    FILE *o = fopen(path, "w");
    if (!o) { perror(path); return 0; }
    fprintf(o, "# CITU-TAC v1 input=%s\n# IDX\tOP\tARG1\tARG2\tRESULT\n", input);
    for (int i = 0; i < nquads; i++) {
        print_marks(o, i, "# ");
        fprintf(o, "%d\t%s\t%s\t%s\t%s\n", i, OP_NAME[code[i].op], code[i].arg1, code[i].arg2, code[i].result);
    }
    fprintf(o, "# END quads=%d temps=%d labels=%d\n", nquads, ntemp, nlabel);
    fclose(o);
    return 1;
}

/* prog.ptac: the same code as ordinary-looking statements, for people */
static void write_ptac(const char *path)
{
    FILE *o = fopen(path, "w");
    if (!o) { perror(path); return; }
    fprintf(o, "# readable view of the .tac file (not read by any module)\n");
    for (int i = 0; i < nquads; i++) {
        Quad *q = &code[i];
        const char *a = q->arg1, *b = q->arg2, *r = q->result;
        if (q->op == OP_FUNC) { fputc('\n', o); print_marks(o, i, "; "); }
        else                  print_marks(o, i, "        ; ");
        switch (q->op) {
        case OP_GLOBAL:  fprintf(o, "global %s : %s\n", a, b); break;
        case OP_FUNC:    fprintf(o, "func %s (%s params):\n", a, b); break;
        case OP_ENDFUNC: fprintf(o, "end %s\n", a); break;
        case OP_LABEL:   fprintf(o, "%s:\n", r); break;
        case OP_ASSIGN:  fprintf(o, "%4d    %s = %s\n", i, r, a); break;
        case OP_ADD:     fprintf(o, "%4d    %s = %s + %s\n", i, r, a, b); break;
        case OP_SUB:     fprintf(o, "%4d    %s = %s - %s\n", i, r, a, b); break;
        case OP_INDEX:   fprintf(o, "%4d    %s = %s[%s]\n", i, r, a, b); break;
        case OP_STIDX:   fprintf(o, "%4d    %s[%s] = %s\n", i, r, b, a); break;
        case OP_FIELD:   fprintf(o, "%4d    %s = %s.%s\n", i, r, a, b); break;
        case OP_STFLD:   fprintf(o, "%4d    %s.%s = %s\n", i, r, b, a); break;
        case OP_IFLT: case OP_IFGT: case OP_IFEQ: case OP_IFGE: case OP_IFLE: case OP_IFNE: {
            static const char *rel[] = { "<", ">", "==", ">=", "<=", "!=" };
            fprintf(o, "%4d    if %s %s %s goto %s\n", i, a, rel[q->op - OP_IFLT], b, r);
            break;
        }
        case OP_GOTO:    fprintf(o, "%4d    goto %s\n", i, r); break;
        case OP_PARAM:   fprintf(o, "%4d    param %s\n", i, a); break;
        case OP_CALL:
            if (strcmp(r, "-")) fprintf(o, "%4d    %s = call %s, %s\n", i, r, a, b);
            else                fprintf(o, "%4d    call %s, %s\n", i, a, b);
            break;
        case OP_RET:
            if (strcmp(a, "-")) fprintf(o, "%4d    return %s\n", i, a);
            else                fprintf(o, "%4d    return\n", i);
            break;
        default: break;
        }
    }
    fclose(o);
}

/* ======================= main ======================= */

int main(int argc, char **argv)
{
    if (argc < 2) { fprintf(stderr, "usage: %s <prog.atree>\n", argv[0]); return 2; }
    const char *atree_path = argv[1];
    char dir[512], stem[256], p_sym[800], p_tac[800], p_ptac[800];
    path_dir(atree_path, dir, sizeof dir);
    path_stem(atree_path, stem, sizeof stem);
    snprintf(p_sym, sizeof p_sym, "%s/%s.sym", dir, stem);
    snprintf(p_tac, sizeof p_tac, "%s/%s.tac", dir, stem);
    snprintf(p_ptac, sizeof p_ptac, "%s/%s.ptac", dir, stem);

    Node *root = read_atree(atree_path);
    load_source(atree_path);
    if (!root || root->sym != N_PROGRAM) { fprintf(stderr, "[icg] cannot read an annotated tree from %s\n", atree_path); return 1; }
    if (!read_sym(p_sym)) return 1;

    gen_program(root);
    if (!write_tac(p_tac, atree_path)) return 1;
    write_ptac(p_ptac);

    printf("[icg] %s + %s -> %s, %s (%d quads, %d temps, %d labels)\n",
           atree_path, p_sym, p_tac, p_ptac, nquads, ntemp, nlabel);
    fflush(stdout);
    /* the optimizer is built after the code generator in this course, and
       .otac has the same format as .tac, so either may come next */
    static const char *const next[] = { "opt1", "codegen" };
    return run_first_available(argv[0], next, 2, p_tac);
}
