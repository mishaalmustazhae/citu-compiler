/*
 * semantic.c - Module 3: semantic analysis for Citu
 *
 * Usage:   semantic <prog.tree>
 * Reads:   prog.tree    (parse tree written by the parser)
 * Writes:  prog.sym     scopes, structs, functions and symbols
 *          prog.atree   the parse tree annotated with TYPE and SYMID
 * Then:    triggers the icg module with prog.atree (only if 0 errors).
 *
 * Two passes over the tree:
 *   pass 1  collects every struct definition and function signature, so a
 *           function can be called before (or from inside) its own body;
 *   pass 2  walks globals and function bodies in source order with a stack
 *           of scopes, checking declarations, uses and types.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include "../common/citu.h"

/* ======================= 1. TREE (read from .tree) ======================= */

typedef struct Node {
    Sym  sym;
    int  is_t;                       /* 1 = terminal                    */
    int  prod;                       /* production number (non-terms)   */
    char lex[MAX_LEXEME];            /* lexeme (terminals)              */
    int  line, col;
    int  nkids;
    struct Node *kid[MAX_RHS];
    char type[48];                   /* annotation: type, or "-"        */
    int  symid;                      /* annotation: symbol id, or -1    */
} Node;

static int nnodes;

static Sym sym_by_name(const char *name, int terminal)
{
    int lo = terminal ? 0 : NUM_T, hi = terminal ? NUM_T : NUM_SYM;
    for (int s = lo; s < hi; s++) if (strcmp(SYM_NAME[s], name) == 0) return (Sym)s;
    return NUM_SYM;
}

static Node *read_tree(const char *path)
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
        char *f[8]; int nf = 0;
        for (char *p = strtok(buf, "\t"); p && nf < 8; p = strtok(NULL, "\t")) f[nf++] = p;
        if (nf < 4) { fprintf(stderr, "%s:%d: malformed line\n", path, lineno); fclose(in); return NULL; }

        Node *n = calloc(1, sizeof(Node));
        int depth = atoi(f[0]);
        n->is_t = (f[1][0] == 'T');
        n->sym = sym_by_name(f[2], n->is_t);
        n->symid = -1;
        strcpy(n->type, "-");
        if (n->sym == NUM_SYM) { fprintf(stderr, "%s:%d: unknown symbol '%s'\n", path, lineno, f[2]); fclose(in); return NULL; }
        if (n->is_t) {
            if (nf < 6) { fprintf(stderr, "%s:%d: malformed T line\n", path, lineno); fclose(in); return NULL; }
            n->line = atoi(f[3]); n->col = atoi(f[4]);
            snprintf(n->lex, sizeof n->lex, "%s", f[5]);
        } else n->prod = atoi(f[3]);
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

/* ======================= 2. TYPES ======================= */

typedef enum { B_ERR, B_CHAR, B_INT16, B_UINT16, B_INT32, B_UINT32, B_FLOAT,
               B_VOID, B_STRUCT, B_INTLIT, B_FLOATLIT } Base;

typedef struct { Base base; int array_len; int struct_id; } Type;

static const char *BASE_NAME[] = { "error", "char", "int16", "uint16", "int32", "uint32",
                                   "float", "khali", "struct", "int32", "float" };

static Type mk(Base b) { Type t = { b, 0, -1 }; return t; }
static int  is_int(Base b)   { return b == B_CHAR || b == B_INT16 || b == B_UINT16 || b == B_INT32 || b == B_UINT32 || b == B_INTLIT; }
static int  is_float(Base b) { return b == B_FLOAT || b == B_FLOATLIT; }

/* ======================= 3. SYMBOL TABLE ======================= */

typedef enum { K_VAR, K_PARAM, K_FUNC } Kind;
static const char *KIND_NAME[] = { "var", "param", "func" };

typedef struct Symbol {
    int  id;
    char name[32];
    Kind kind;
    Type type;                       /* for functions: return type   */
    int  scope;
    int  line, col;
    int  offset, size;
    int  uses;
    int  assigned, warned_uninit;   /* scalar locals: given a value yet? */
    int  func;                       /* index into funcs[] (K_FUNC)  */
    struct Symbol *next;             /* hash-bucket chain            */
} Symbol;

#define NBUCKET 211
typedef struct {
    int  id, parent, level;
    char kind[8];                    /* global | func | block        */
    char owner[32];                  /* enclosing function name      */
    Symbol *bucket[NBUCKET];
} Scope;

typedef struct {
    char    name[32];
    int     nfields;
    Symbol *field[32];
    int     size, align, line;
} StructDef;

typedef struct {
    char name[32];
    Type ret;
    int  nparams;
    Type param[16];
    int  symid, framesize, line;
} FuncSig;

static Symbol   *syms[2048];   static int nsyms;
static Scope     scopes[512];  static int nscopes;
static int       sstack[64];   static int stop;
static StructDef structs[64];  static int nstructs;
static FuncSig   funcs[128];   static int nfuncs;

static int   g_off, f_off;          /* next free offset: globals / current frame */
static int   loop_depth;
static int   cur_func = -1;

/* diagnostics are kept so they can also be written into prog.sym */
typedef struct { int line, col, is_err, seq; char text[200]; } Diag;
static Diag  diag[512];  static int ndiag;
static int   nerrors, nwarnings;

static void report(int is_err, int line, int col, const char *fmt, ...)
{
    char msg[160];
    va_list ap; va_start(ap, fmt); vsnprintf(msg, sizeof msg, fmt, ap); va_end(ap);
    if (ndiag < 512) {
        Diag *d = &diag[ndiag];
        d->line = line; d->col = col; d->is_err = is_err; d->seq = ndiag;
        snprintf(d->text, sizeof d->text, "%d:%d: %s: %s", line, col, is_err ? "error" : "warning", msg);
        ndiag++;
    }
    if (is_err) nerrors++; else nwarnings++;
}

/* diagnostics are collected while checking, then sorted by position
   (ties keep the order they were found in) and printed once */
static int diag_cmp(const void *a, const void *b)
{
    const Diag *x = a, *y = b;
    if (x->line != y->line) return x->line - y->line;
    if (x->col  != y->col)  return x->col  - y->col;
    return x->seq - y->seq;
}
static void emit_diagnostics(void)
{
    qsort(diag, (size_t)ndiag, sizeof diag[0], diag_cmp);
    for (int i = 0; i < ndiag; i++) fprintf(stderr, "%s\n", diag[i].text);
}
#define ERR(n, ...)  report(1, (n)->line, (n)->col, __VA_ARGS__)
#define WARN(n, ...) report(0, (n)->line, (n)->col, __VA_ARGS__)

static void type_str(Type t, char *out, size_t n)
{
    if (t.base == B_STRUCT) snprintf(out, n, "struct %s", t.struct_id >= 0 ? structs[t.struct_id].name : "?");
    else snprintf(out, n, "%s", BASE_NAME[t.base]);
    if (t.array_len) { size_t l = strlen(out); snprintf(out + l, n - l, "[%d]", t.array_len); }
}

static int base_size(Type t)
{
    switch (t.base) {
    case B_CHAR: return 1;
    case B_INT16: case B_UINT16: return 2;
    case B_INT32: case B_UINT32: case B_FLOAT: return 4;
    case B_STRUCT: return t.struct_id >= 0 ? structs[t.struct_id].size : 0;
    default: return 0;
    }
}
static int type_align(Type t)
{
    if (t.base == B_STRUCT) return t.struct_id >= 0 ? structs[t.struct_id].align : 1;
    int s = base_size(t);
    return s < 1 ? 1 : (s > 4 ? 4 : s);
}
static int type_size(Type t) { return base_size(t) * (t.array_len ? t.array_len : 1); }
static int align_up(int x, int a) { return (x + a - 1) / a * a; }

static unsigned hash(const char *s) { unsigned h = 5381; while (*s) h = h * 33 + (unsigned char)*s++; return h % NBUCKET; }

static void push_scope(const char *kind, const char *owner)
{
    Scope *s = &scopes[nscopes];
    memset(s, 0, sizeof *s);
    s->id = nscopes;
    s->parent = stop ? sstack[stop - 1] : -1;
    s->level = stop;
    snprintf(s->kind, sizeof s->kind, "%s", kind);
    snprintf(s->owner, sizeof s->owner, "%s", owner);
    sstack[stop++] = nscopes++;
}

static void warn_unused(int scope_id);
static void pop_scope(void) { warn_unused(sstack[stop - 1]); stop--; }

static Symbol *lookup_in(int scope_id, const char *name)
{
    for (Symbol *s = scopes[scope_id].bucket[hash(name)]; s; s = s->next)
        if (strcmp(s->name, name) == 0) return s;
    return NULL;
}
static Symbol *lookup(const char *name)
{
    for (int i = stop - 1; i >= 0; i--) { Symbol *s = lookup_in(sstack[i], name); if (s) return s; }
    return NULL;
}

/* declare a name in the innermost scope; reports redeclaration */
static Symbol *declare(Node *idn, Kind kind, Type t)
{
    int sc = sstack[stop - 1];
    Symbol *old = lookup_in(sc, idn->lex);
    if (old) {
        ERR(idn, "'%s' is already declared in this scope (line %d)", idn->lex, old->line);
        return NULL;
    }
    Symbol *s = calloc(1, sizeof(Symbol));
    s->id = nsyms;
    snprintf(s->name, sizeof s->name, "%.31s", idn->lex);
    s->kind = kind; s->type = t; s->scope = sc;
    s->line = idn->line; s->col = idn->col;
    s->func = -1;
    if (kind != K_FUNC) {
        s->size = type_size(t);
        int *off = (sc == 0) ? &g_off : &f_off;
        *off = align_up(*off, type_align(t));
        s->offset = *off;
        *off += s->size;
    }
    unsigned h = hash(s->name);
    s->next = scopes[sc].bucket[h];
    scopes[sc].bucket[h] = s;
    syms[nsyms++] = s;
    idn->symid = s->id;
    type_str(t, idn->type, sizeof idn->type);
    return s;
}

static void warn_unused(int scope_id)
{
    for (int i = 0; i < nsyms; i++) {
        Symbol *s = syms[i];
        if (s->scope == scope_id && s->kind == K_VAR && s->uses == 0) {
            Node fake = { .line = s->line, .col = s->col };
            WARN(&fake, "variable '%s' is declared but never used", s->name);
        }
    }
}

/* ======================= 4. DECLARATIONS ======================= */

static Base base_of_type_node(Node *type)
{
    switch (type->kid[0]->sym) {
    case T_INT16:  return B_INT16;   case T_INT32:  return B_INT32;
    case T_UINT16: return B_UINT16;  case T_UINT32: return B_UINT32;
    case T_FLOAT:  return B_FLOAT;   case T_CHAR:   return B_CHAR;
    default:       return B_ERR;
    }
}

/* Type node + DeclTail node -> full Type (checks the array size) */
static Type decl_type(Node *type, Node *decltail)
{
    Type t = mk(base_of_type_node(type));
    strcpy(type->type, BASE_NAME[t.base]);
    if (decltail && decltail->kid[0]->sym == T_LB) {
        Node *num = decltail->kid[1];
        if (strchr(num->lex, '.')) { ERR(num, "array size must be a whole number, not '%s'", num->lex); t.array_len = 1; }
        else {
            long n = strtol(num->lex, NULL, 10);
            if (n <= 0 || n > 65535) { ERR(num, "array size %ld is out of range (1..65535)", n); n = 1; }
            t.array_len = (int)n;
        }
    }
    return t;
}

static int find_struct(const char *name)
{
    for (int i = 0; i < nstructs; i++) if (strcmp(structs[i].name, name) == 0) return i;
    return -1;
}

/* struct type used by a variable: must exist and be defined earlier */
static Type struct_type(Node *name)
{
    int id = find_struct(name->lex);
    if (id < 0) { ERR(name, "unknown struct type '%s'", name->lex); return mk(B_ERR); }
    if (structs[id].line > name->line) ERR(name, "struct '%s' is used before it is defined (line %d)", name->lex, structs[id].line);
    Type t = mk(B_STRUCT); t.struct_id = id;
    snprintf(name->type, sizeof name->type, "struct %.31s", name->lex);
    return t;
}

/* pass 1: dhancha id shuro FieldList khatam ; */
static void define_struct(Node *idn, Node *fieldlist)
{
    if (find_struct(idn->lex) >= 0) { ERR(idn, "struct '%s' is defined twice", idn->lex); return; }
    StructDef *sd = &structs[nstructs];
    memset(sd, 0, sizeof *sd);
    snprintf(sd->name, sizeof sd->name, "%.31s", idn->lex);
    sd->line = idn->line; sd->align = 1;
    int off = 0;
    for (Node *fl = fieldlist; fl->nkids; fl = fl->kid[3]) {
        Node *fid = fl->kid[1];
        Type t = decl_type(fl->kid[0], fl->kid[2]);
        int dup = 0;
        for (int i = 0; i < sd->nfields; i++) if (strcmp(sd->field[i]->name, fid->lex) == 0) dup = 1;
        if (dup) { ERR(fid, "struct '%s' has two fields named '%s'", sd->name, fid->lex); continue; }
        if (sd->nfields == 32) { ERR(fid, "struct '%s' has more than 32 fields", sd->name); break; }
        Symbol *f = calloc(1, sizeof(Symbol));
        snprintf(f->name, sizeof f->name, "%.31s", fid->lex);
        f->type = t; f->line = fid->line; f->col = fid->col; f->size = type_size(t);
        off = align_up(off, type_align(t));
        f->offset = off;
        off += f->size;
        if (type_align(t) > sd->align) sd->align = type_align(t);
        sd->field[sd->nfields++] = f;
        type_str(t, fid->type, sizeof fid->type);
    }
    if (sd->nfields == 0) ERR(idn, "struct '%s' has no fields", sd->name);
    sd->size = align_up(off, sd->align);
    nstructs++;
}

/* pass 1: record a function's signature and declare it globally */
static void declare_function(Node *idn, Type ret, Node *params)
{
    Symbol *s = declare(idn, K_FUNC, ret);
    if (!s) return;
    FuncSig *f = &funcs[nfuncs];
    memset(f, 0, sizeof *f);
    snprintf(f->name, sizeof f->name, "%.31s", idn->lex);
    f->ret = ret; f->symid = s->id; f->line = idn->line;
    if (params->nkids) {
        Node *p = params->kid[0], *rest = params->kid[1];
        for (;;) {
            if (f->nparams == 16) { ERR(idn, "function '%s' has more than 16 parameters", f->name); break; }
            f->param[f->nparams++] = mk(base_of_type_node(p->kid[0]));
            if (!rest->nkids) break;
            p = rest->kid[1]; rest = rest->kid[2];
        }
    }
    s->func = nfuncs++;
}

/* ======================= 5. EXPRESSIONS ======================= */

static int rank(Base b)
{
    switch (b) {
    case B_CHAR: return 1; case B_INT16: return 2; case B_UINT16: return 3;
    case B_INT32: return 4; case B_UINT32: return 5; case B_FLOAT: return 6;
    default: return 0;
    }
}

/* result type of a + b / a - b */
static Type arith(Type a, Type b)
{
    if (a.base == B_ERR || b.base == B_ERR) return mk(B_ERR);
    if ((a.base == B_INTLIT || a.base == B_FLOATLIT) && (b.base == B_INTLIT || b.base == B_FLOATLIT))
        return mk(is_float(a.base) || is_float(b.base) ? B_FLOATLIT : B_INTLIT);
    if (a.base == B_INTLIT) return b;
    if (b.base == B_INTLIT) return a;
    if (a.base == B_FLOATLIT || b.base == B_FLOATLIT) return mk(B_FLOAT);
    return rank(a.base) >= rank(b.base) ? a : b;
}

/* the literal text when an Expr is exactly one number, else NULL */
static const char *lone_literal(Node *expr)
{
    Node *f = expr->kid[0], *et = expr->kid[1];
    if (et->nkids == 0 && f->kid[0]->sym == T_NUM) return f->kid[0]->lex;
    return NULL;
}

/* value of type v is stored into something of type t (assignment, argument, return) */
static void check_store(Type t, Type v, Node *expr, Node *at, const char *ctx)
{
    if (t.base == B_ERR || v.base == B_ERR) return;
    char ts[48], vs[48];
    type_str(t, ts, sizeof ts); type_str(v, vs, sizeof vs);
    if (is_int(t.base) && is_float(v.base)) {
        WARN(at, "%s: float value converted to %s, the fraction is lost", ctx, ts);
        return;
    }
    if (v.base == B_INTLIT) {
        const char *lit = expr ? lone_literal(expr) : NULL;
        if (!lit) return;
        long x = strtol(lit, NULL, 10), lo = 0, hi = 0;
        switch (t.base) {
        case B_CHAR:   lo = 0;      hi = 255;        break;
        case B_INT16:  lo = -32768; hi = 32767;      break;
        case B_UINT16: lo = 0;      hi = 65535;      break;
        case B_INT32:  lo = -2147483647L - 1; hi = 2147483647L; break;
        case B_UINT32: lo = 0;      hi = 4294967295L; break;
        default: return;
        }
        if (x < lo || x > hi) WARN(at, "%s: %ld does not fit in %s", ctx, x, ts);
        return;
    }
    if (is_int(t.base) && is_int(v.base) && rank(v.base) > rank(t.base))
        WARN(at, "%s: %s value stored in %s may lose data", ctx, vs, ts);
}

static Type check_expr(Node *expr);

/* f(args): checks the callee, argument count and argument types */
static Type check_call(Node *idn, Node *args, int in_expr)
{
    Symbol *s = lookup(idn->lex);
    if (!s) { ERR(idn, "call to undeclared function '%s'", idn->lex); return mk(B_ERR); }
    if (s->kind != K_FUNC) { ERR(idn, "'%s' is not a function", idn->lex); return mk(B_ERR); }
    s->uses++;
    idn->symid = s->id;
    FuncSig *f = &funcs[s->func];
    type_str(f->ret, idn->type, sizeof idn->type);

    Node *list[64]; int n = 0;
    if (args->nkids) {
        list[n++] = args->kid[0];
        for (Node *al = args->kid[1]; al->nkids && n < 64; al = al->kid[2]) list[n++] = al->kid[1];
    }
    Type at[64];
    for (int i = 0; i < n; i++) at[i] = check_expr(list[i]);
    if (n != f->nparams)
        ERR(idn, "function '%s' takes %d argument(s) but %d given", f->name, f->nparams, n);
    else
        for (int i = 0; i < n; i++) {
            char ctx[64]; snprintf(ctx, sizeof ctx, "argument %d of '%s'", i + 1, f->name);
            check_store(f->param[i], at[i], list[i], idn, ctx);
        }
    if (in_expr && f->ret.base == B_VOID) {
        ERR(idn, "khali function '%s' has no value and cannot be used in an expression", f->name);
        return mk(B_ERR);
    }
    return f->ret;
}

/* id followed by a tail: Access (lvalue) or FactorTail (rvalue).
   First child of the tail decides: ( call, [ index, . member, none plain. */
static Type check_id_use(Node *idn, Node *tail, int lvalue)
{
    Sym first = tail->nkids ? tail->kid[0]->sym : T_END;
    if (first == T_LP) return check_call(idn, tail->kid[1], 1);

    Symbol *s = lookup(idn->lex);
    if (!s) { ERR(idn, "'%s' is not declared", idn->lex); return mk(B_ERR); }
    idn->symid = s->id;
    type_str(s->type, idn->type, sizeof idn->type);
    if (s->kind == K_FUNC) { ERR(idn, "function '%s' used as a variable (missing ( ) ?)", s->name); return mk(B_ERR); }
    s->uses++;
    Type t = s->type;

    /* reading a local scalar variable that nothing has assigned yet (in
       source order); globals start at 0 and parameters come from the caller */
    if (!lvalue && first == T_END && s->kind == K_VAR && s->scope != 0 &&
        !t.array_len && t.base != B_STRUCT && !s->assigned && !s->warned_uninit) {
        WARN(idn, "'%s' is read before it is given a value", s->name);
        s->warned_uninit = 1;
    }

    if (first == T_LB) {                                   /* a[i] */
        Type it = check_expr(tail->kid[1]);
        if (!t.array_len) { ERR(idn, "'%s' is not an array and cannot be indexed", s->name); return mk(B_ERR); }
        if (is_float(it.base)) ERR(tail->kid[0], "array index must be a whole number, not float");
        t.array_len = 0;
        return t;
    }
    if (first == T_DOT) {                                  /* p.x */
        Node *fid = tail->kid[1];
        if (t.base != B_STRUCT || t.array_len) { ERR(idn, "'%s' is not a struct variable, so '.%s' is invalid", s->name, fid->lex); return mk(B_ERR); }
        StructDef *sd = &structs[t.struct_id];
        for (int i = 0; i < sd->nfields; i++)
            if (strcmp(sd->field[i]->name, fid->lex) == 0) {
                type_str(sd->field[i]->type, fid->type, sizeof fid->type);
                if (sd->field[i]->type.array_len) { ERR(fid, "array field '%s' cannot be used as a whole value", fid->lex); return mk(B_ERR); }
                return sd->field[i]->type;
            }
        ERR(fid, "struct '%s' has no field named '%s'", sd->name, fid->lex);
        return mk(B_ERR);
    }
    /* plain name */
    if (t.array_len) { ERR(idn, "array '%s' used without an index", s->name); return mk(B_ERR); }
    if (t.base == B_STRUCT) {
        ERR(idn, "struct variable '%s' cannot be %s as a whole; use a field like %s.x",
            s->name, lvalue ? "assigned" : "used in arithmetic", s->name);
        return mk(B_ERR);
    }
    return t;
}

static Type check_factor(Node *f)
{
    Node *k = f->kid[0];
    Type t;
    if (k->sym == T_ID) t = check_id_use(k, f->kid[1], 0);
    else if (k->sym == T_NUM) {
        t = mk(strchr(k->lex, '.') ? B_FLOATLIT : B_INTLIT);
        strcpy(k->type, BASE_NAME[t.base]);
    }
    else t = check_expr(f->kid[1]);                         /* ( Expr ) */
    type_str(t, f->type, sizeof f->type);
    return t;
}

static Type check_expr(Node *expr)
{
    Type t = check_factor(expr->kid[0]);
    for (Node *et = expr->kid[1]; et->nkids; et = et->kid[2])
        t = arith(t, check_factor(et->kid[1]));
    type_str(t, expr->type, sizeof expr->type);
    return t;
}

static void check_cond(Node *cond)
{
    Type a = check_expr(cond->kid[0]);
    Type b = check_expr(cond->kid[2]);
    if (a.base != B_ERR && b.base != B_ERR) strcpy(cond->type, "bool");
}

/* ======================= 6. STATEMENTS ======================= */

static void check_stmtlist(Node *sl);

static void check_block(Node *block, int new_scope)
{
    if (new_scope) push_scope("block", cur_func >= 0 ? funcs[cur_func].name : "-");
    check_stmtlist(block->kid[1]);
    if (new_scope) pop_scope();
}

static void check_stmt(Node *stmt)
{
    Node *s = stmt->kid[0];
    switch (s->sym) {
    case N_DECL:
        if (s->kid[0]->sym == N_TYPE) declare(s->kid[1], K_VAR, decl_type(s->kid[0], s->kid[2]));
        else {                                              /* dhancha Name var ; */
            Type t = struct_type(s->kid[1]);
            declare(s->kid[2], K_VAR, t);
        }
        break;
    case N_WHILE:
        check_cond(s->kid[2]);
        loop_depth++;
        check_block(s->kid[4], 1);
        loop_depth--;
        break;
    case N_IF:
        check_cond(s->kid[2]);
        check_block(s->kid[4], 1);
        if (s->kid[5]->nkids) check_block(s->kid[5]->kid[1], 1);
        break;
    case N_BREAK:
        if (loop_depth == 0) ERR(s->kid[0], "'nikal' (break) is only allowed inside 'jabtak'");
        break;
    case N_RETURN: {
        FuncSig *f = &funcs[cur_func];
        Node *rv = s->kid[1];
        if (rv->nkids) {
            Type v = check_expr(rv->kid[0]);
            if (f->ret.base == B_VOID) ERR(s->kid[0], "khali function '%s' cannot return a value", f->name);
            else check_store(f->ret, v, rv->kid[0], s->kid[0], "return value");
        } else if (f->ret.base != B_VOID)
            ERR(s->kid[0], "function '%s' must return a value of type %s", f->name, BASE_NAME[f->ret.base]);
        break;
    }
    case N_IDSTMT: {
        Node *idn = s->kid[0], *tail = s->kid[1];
        if (tail->kid[0]->sym == T_LP) { check_call(idn, tail->kid[1], 0); break; }
        Type lhs = check_id_use(idn, tail->kid[0], 1);     /* Access */
        Node *expr = tail->kid[2];
        Type rhs = check_expr(expr);
        check_store(lhs, rhs, expr, tail->kid[1], "assignment");
        if (idn->symid >= 0 && idn->symid < nsyms) syms[idn->symid]->assigned = 1;   /* after the right side */
        break;
    }
    case N_BLOCK:
        check_block(s, 1);
        break;
    default:
        break;
    }
}

/* first token of a subtree, for positions */
static Node *first_token(Node *n)
{
    while (n && !n->is_t) n = n->nkids ? n->kid[0] : NULL;
    return n;
}

/* checks each statement; the first statement right after a wapis or nikal
   in the same list can never run, so it gets a warning */
static void check_stmtlist(Node *sl)
{
    const char *after = NULL;
    for (; sl->nkids; sl = sl->kid[1]) {
        Node *stmt = sl->kid[0];
        if (after) {
            Node *t = first_token(stmt);
            if (t) WARN(t, "unreachable statement after '%s'", after);
            after = NULL;
        }
        check_stmt(stmt);
        Sym k = stmt->kid[0]->sym;
        if (k == N_RETURN) after = "wapis";
        else if (k == N_BREAK) after = "nikal";
    }
}

/* ---- does a statement list always end in wapis? ---- */
static int list_returns(Node *sl);

static int stmt_returns(Node *stmt)
{
    Node *s = stmt->kid[0];
    switch (s->sym) {
    case N_RETURN: return 1;
    case N_BLOCK:  return list_returns(s->kid[1]);
    case N_IF:     /* only with magar, and both branches must return */
        return s->kid[5]->nkids && list_returns(s->kid[4]->kid[1]) && list_returns(s->kid[5]->kid[1]->kid[1]);
    default:       return 0;   /* jabtak may run zero times; others never return */
    }
}

static int list_returns(Node *sl)
{
    for (; sl->nkids; sl = sl->kid[1]) if (stmt_returns(sl->kid[0])) return 1;
    return 0;
}

/* ======================= 7. TOP LEVEL ======================= */

/* pass 1: structs and function signatures */
static void pass1(Node *program)
{
    for (Node *tl = program->kid[0]; tl->nkids; tl = tl->kid[1]) {
        Node *td = tl->kid[0];
        Sym k = td->kid[0]->sym;
        if (k == T_DHANCHA && td->kid[2]->kid[0]->sym == T_SHURO)
            define_struct(td->kid[1], td->kid[2]->kid[1]);
        else if (k == T_KHALI)
            declare_function(td->kid[1], mk(B_VOID), td->kid[3]);
        else if (k == N_TYPE && td->kid[2]->kid[0]->sym == T_LP) {
            Type r = mk(base_of_type_node(td->kid[0]));
            strcpy(td->kid[0]->type, BASE_NAME[r.base]);
            declare_function(td->kid[1], r, td->kid[2]->kid[1]);
        }
    }
}

static void check_function(Node *idn, Node *params, Node *block)
{
    Symbol *s = lookup_in(0, idn->lex);
    if (!s || s->kind != K_FUNC || s->line != idn->line) return;  /* duplicate: already reported */
    cur_func = s->func;
    FuncSig *f = &funcs[cur_func];
    f_off = 0;
    push_scope("func", f->name);
    if (params->nkids) {
        Node *p = params->kid[0], *rest = params->kid[1];
        for (;;) {
            Symbol *ps = declare(p->kid[1], K_PARAM, mk(base_of_type_node(p->kid[0])));
            strcpy(p->kid[0]->type, p->kid[1]->type);
            if (ps) ps->uses = 1;                               /* params are never "unused" */
            if (!rest->nkids) break;
            p = rest->kid[1]; rest = rest->kid[2];
        }
    }
    loop_depth = 0;
    check_block(block, 0);                                     /* body shares the func scope */
    pop_scope();
    f->framesize = align_up(f_off, 4);
    if (f->ret.base != B_VOID && !list_returns(block->kid[1]))
        ERR(idn, "function '%s' does not return a value on every path", f->name);
    cur_func = -1;
}

static void pass2(Node *program)
{
    for (Node *tl = program->kid[0]; tl->nkids; tl = tl->kid[1]) {
        Node *td = tl->kid[0];
        Sym k = td->kid[0]->sym;
        if (k == T_DHANCHA) {
            Node *st = td->kid[2];
            if (st->kid[0]->sym == T_ID) declare(st->kid[0], K_VAR, struct_type(td->kid[1]));
        } else if (k == T_KHALI)
            check_function(td->kid[1], td->kid[3], td->kid[5]);
        else {
            Node *tt = td->kid[2];
            if (tt->kid[0]->sym == T_LP) check_function(td->kid[1], tt->kid[1], tt->kid[3]);
            else declare(td->kid[1], K_VAR, decl_type(td->kid[0], tt->kid[0]));
        }
    }
    Symbol *m = lookup_in(0, "main");
    Node top = { .line = 1, .col = 1 };
    if (!m || m->kind != K_FUNC) ERR(&top, "program has no 'main' function");
    else if (funcs[m->func].nparams) {
        Node at = { .line = m->line, .col = m->col };
        WARN(&at, "'main' should not take parameters");
    }
}

/* ======================= 8. WRITERS ======================= */

static void write_sym(const char *path, const char *input)
{
    FILE *o = fopen(path, "w");
    if (!o) { perror(path); return; }
    char ts[48];
    fprintf(o, "# CITU-SYMTAB v1 input=%s\n", input);

    fprintf(o, "# SCOPE\tID\tPARENT\tKIND\tOWNER\n");
    for (int i = 0; i < nscopes; i++)
        fprintf(o, "SCOPE\t%d\t%d\t%s\t%s\n", scopes[i].id, scopes[i].parent, scopes[i].kind,
                scopes[i].owner[0] ? scopes[i].owner : "-");

    fprintf(o, "# STRUCT\tNAME\tSIZE\tNFIELDS\n# FIELD\tSTRUCT\tNAME\tTYPE\tOFFSET\n");
    for (int i = 0; i < nstructs; i++) {
        fprintf(o, "STRUCT\t%s\t%d\t%d\n", structs[i].name, structs[i].size, structs[i].nfields);
        for (int j = 0; j < structs[i].nfields; j++) {
            type_str(structs[i].field[j]->type, ts, sizeof ts);
            fprintf(o, "FIELD\t%s\t%s\t%s\t%d\n", structs[i].name, structs[i].field[j]->name, ts, structs[i].field[j]->offset);
        }
    }

    fprintf(o, "# FUNC\tNAME\tRETTYPE\tNPARAMS\tPARAMTYPES\tFRAMESIZE\n");
    for (int i = 0; i < nfuncs; i++) {
        char pl[256] = "";
        for (int j = 0; j < funcs[i].nparams; j++) {
            type_str(funcs[i].param[j], ts, sizeof ts);
            if (j) strcat(pl, ",");
            strcat(pl, ts);
        }
        type_str(funcs[i].ret, ts, sizeof ts);
        fprintf(o, "FUNC\t%s\t%s\t%d\t%s\t%d\n", funcs[i].name, ts, funcs[i].nparams, pl[0] ? pl : "-", funcs[i].framesize);
    }

    fprintf(o, "# SYM\tID\tNAME\tKIND\tTYPE\tSCOPE\tLINE\tOFFSET\tSIZE\n");
    for (int i = 0; i < nsyms; i++) {
        Symbol *s = syms[i];
        type_str(s->type, ts, sizeof ts);
        fprintf(o, "SYM\t%d\t%s\t%s\t%s\t%d\t%d\t%d\t%d\n", s->id, s->name, KIND_NAME[s->kind], ts,
                s->scope, s->line, s->kind == K_FUNC ? -1 : s->offset, s->size);
    }
    fprintf(o, "# GLOBALS size=%d\n", align_up(g_off, 4));
    for (int i = 0; i < ndiag; i++) fprintf(o, "# %s\n", diag[i].text);
    fprintf(o, "# END scopes=%d symbols=%d errors=%d warnings=%d\n", nscopes, nsyms, nerrors, nwarnings);
    fclose(o);
}

static void write_node(FILE *o, Node *n, int depth)
{
    char id[16];
    if (n->symid >= 0) snprintf(id, sizeof id, "%d", n->symid); else strcpy(id, "-");
    if (n->is_t)
        fprintf(o, "%d\tT\t%s\t%d\t%d\t%s\t%s\t%s\n", depth, SYM_NAME[n->sym], n->line, n->col, n->lex, n->type, id);
    else
        fprintf(o, "%d\tN\t%s\t%d\t%s\t%s\n", depth, SYM_NAME[n->sym], n->prod, n->type, id);
    for (int i = 0; i < n->nkids; i++) write_node(o, n->kid[i], depth + 1);
}

static void write_atree(const char *path, const char *input, Node *root)
{
    FILE *o = fopen(path, "w");
    if (!o) { perror(path); return; }
    fprintf(o, "# CITU-ATREE v1 input=%s\n", input);
    fprintf(o, "# DEPTH\tN\tNONTERMINAL\tPROD\tTYPE\tSYMID\n");
    fprintf(o, "# DEPTH\tT\tTOKEN\tLINE\tCOL\tLEXEME\tTYPE\tSYMID\n");
    write_node(o, root, 0);
    fprintf(o, "# END nodes=%d errors=%d warnings=%d\n", nnodes, nerrors, nwarnings);
    fclose(o);
}

/* ======================= main ======================= */

int main(int argc, char **argv)
{
    if (argc < 2) { fprintf(stderr, "usage: %s <prog.tree>\n", argv[0]); return 2; }
    const char *tree_path = argv[1];
    char dir[512], stem[256], p_sym[800], p_atree[800];
    path_dir(tree_path, dir, sizeof dir);
    path_stem(tree_path, stem, sizeof stem);
    snprintf(p_sym,   sizeof p_sym,   "%s/%s.sym",   dir, stem);
    snprintf(p_atree, sizeof p_atree, "%s/%s.atree", dir, stem);

    Node *root = read_tree(tree_path);
    if (!root || root->sym != N_PROGRAM) { fprintf(stderr, "[semantic] cannot read a Citu tree from %s\n", tree_path); return 1; }

    push_scope("global", "-");
    pass1(root);
    pass2(root);
    pop_scope();

    emit_diagnostics();
    write_sym(p_sym, tree_path);
    write_atree(p_atree, tree_path, root);

    printf("[semantic] %s -> %s, %s (%d symbols, %d errors, %d warnings)\n",
           tree_path, p_sym, p_atree, nsyms, nerrors, nwarnings);
    fflush(stdout);
    if (nerrors) { fprintf(stderr, "[semantic] stopping: fix semantic errors first\n"); return 1; }
    return run_next_module(argv[0], "icg", p_atree);
}
