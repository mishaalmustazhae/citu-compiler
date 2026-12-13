/*
 * codegen.c - Module 6: code generation 2 (x86-64 assembly, NASM syntax)
 *
 * Usage:   codegen <prog.otac>      (a plain prog.tac works too)
 * Reads:   prog.otac                three-address code (CITU-TAC format)
 *          prog.sym                 symbol table (same folder, same stem)
 * Writes:  prog.asm                 x86-64 assembly for Linux, System V ABI
 * Then:    triggers opt2 with prog.asm (or assemble if opt2 is not built).
 *
 * Simple, predictable code: every TAC operand lives in memory (a variable's
 * slot from .sym, or an 8-byte slot per temporary) and is loaded into rax /
 * rcx for each instruction, with the result stored straight back. Values are
 * widened to 64 bits on load (movsx / movzx by type) and narrowed on store.
 *
 * Stack frame of a function (rbp-based):
 *     [rbp - L, rbp)            parameters and locals, laid out by .sym offsets
 *                               (L = FRAMESIZE rounded up to 8)
 *     [rbp - L - 8k, ...)       one 8-byte slot per temporary used
 * Every function label is f_<name>; globals are g_<name> in .bss.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include "../common/citu.h"

/* ======================= 1. INPUT ======================= */

typedef struct { char op[12], a1[48], a2[48], r[48]; } Quad;
static Quad *q;  static int nq;

typedef struct { int id; char name[32], kind[8], type[48]; int scope, offset, size; } SymRec;
typedef struct { int id, parent; char kind[8], owner[32]; } ScopeRec;
typedef struct { char name[32], ret[48]; int nparams, framesize; } FuncRec;
typedef struct { char strct[32], name[32], type[48]; int offset; } FieldRec;

static SymRec   syms[2048];   static int nsyms;
static ScopeRec scopes[512];  static int nscopes;
static FuncRec  funcs[128];   static int nfuncs;
static FieldRec fields[512];  static int nfields;

static int split(char *line, char **f, int max)
{
    int n = 0;
    line[strcspn(line, "\r\n")] = '\0';
    for (char *p = strtok(line, "\t"); p && n < max; p = strtok(NULL, "\t")) f[n++] = p;
    return n;
}

static int read_tac(const char *path)
{
    FILE *in = fopen(path, "r");
    if (!in) { perror(path); return 0; }
    char buf[512]; int cap = 0;
    while (fgets(buf, sizeof buf, in)) {
        if (buf[0] == '#' || buf[0] == '\n') continue;
        char *f[6];
        if (split(buf, f, 6) != 5) { fprintf(stderr, "%s: malformed quad\n", path); fclose(in); return 0; }
        if (nq == cap) { cap = cap ? cap * 2 : 256; q = realloc(q, (size_t)cap * sizeof(Quad)); }
        snprintf(q[nq].op, sizeof q[nq].op, "%s", f[1]);
        snprintf(q[nq].a1, 48, "%s", f[2]);
        snprintf(q[nq].a2, 48, "%s", f[3]);
        snprintf(q[nq].r,  48, "%s", f[4]);
        nq++;
    }
    fclose(in);
    return 1;
}

static int read_sym(const char *path)
{
    FILE *in = fopen(path, "r");
    if (!in) { perror(path); return 0; }
    char buf[512];
    while (fgets(buf, sizeof buf, in)) {
        if (buf[0] == '#') continue;
        char *f[10]; int n = split(buf, f, 10);
        if (n == 9 && !strcmp(f[0], "SYM")) {
            SymRec *s = &syms[nsyms++];
            s->id = atoi(f[1]);
            snprintf(s->name, sizeof s->name, "%s", f[2]);
            snprintf(s->kind, sizeof s->kind, "%s", f[3]);
            snprintf(s->type, sizeof s->type, "%s", f[4]);
            s->scope = atoi(f[5]); s->offset = atoi(f[7]); s->size = atoi(f[8]);
        } else if (n == 5 && !strcmp(f[0], "SCOPE")) {
            ScopeRec *s = &scopes[nscopes++];
            s->id = atoi(f[1]); s->parent = atoi(f[2]);
            snprintf(s->kind, sizeof s->kind, "%s", f[3]);
            snprintf(s->owner, sizeof s->owner, "%s", f[4]);
        } else if (n == 6 && !strcmp(f[0], "FUNC")) {
            FuncRec *fr = &funcs[nfuncs++];
            snprintf(fr->name, sizeof fr->name, "%s", f[1]);
            snprintf(fr->ret, sizeof fr->ret, "%s", f[2]);
            fr->nparams = atoi(f[3]); fr->framesize = atoi(f[5]);
        } else if (n == 5 && !strcmp(f[0], "FIELD")) {
            FieldRec *fr = &fields[nfields++];
            snprintf(fr->strct, sizeof fr->strct, "%s", f[1]);
            snprintf(fr->name, sizeof fr->name, "%s", f[2]);
            snprintf(fr->type, sizeof fr->type, "%s", f[3]);
            fr->offset = atoi(f[4]);
        }
    }
    fclose(in);
    return 1;
}

/* ======================= 2. OUTPUT HELPERS ======================= */

static FILE *out;
static int   nerrors, nlines;

static void emit(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void emit(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    fputs("    ", out);
    vfprintf(out, fmt, ap);
    fputc('\n', out);
    va_end(ap);
    nlines++;
}

static void cg_error(const char *fmt, const char *arg)
{
    fprintf(stderr, "[codegen] error: ");
    fprintf(stderr, fmt, arg);
    fputc('\n', stderr);
    nerrors++;
}

/* ======================= 3. NAMES, TYPES, ADDRESSES ======================= */

static const char *cur_func;           /* function being generated */
static int L;                          /* size of the param/local area, multiple of 8 */
static char temp_name[512][16];        /* temporaries of this function -> slot index */
static int  ntemps;

static int is_lit(const char *s)
{
    if (*s == '-') s++;
    if (!*s) return 0;
    for (; *s; s++) if ((*s < '0' || *s > '9') && *s != '.') return 0;
    return 1;
}
static int is_temp(const char *s)
{
    if (s[0] != 't' || !s[1]) return 0;
    for (s++; *s; s++) if (*s < '0' || *s > '9') return 0;
    return 1;
}

static const char *owner_of(int scope)
{
    for (int i = 0; i < nscopes; i++) if (scopes[i].id == scope) return scopes[i].owner;
    return "-";
}

/* variable operand -> its symbol: name@id directly; a plain name prefers a
   variable of the current function, then a global */
static SymRec *find_var(const char *operand)
{
    const char *at = strchr(operand, '@');
    if (at) {
        int id = atoi(at + 1);
        for (int i = 0; i < nsyms; i++) if (syms[i].id == id) return &syms[i];
        return NULL;
    }
    SymRec *global = NULL;
    for (int i = 0; i < nsyms; i++) {
        SymRec *s = &syms[i];
        if (strcmp(s->name, operand) || !strcmp(s->kind, "func")) continue;
        if (s->scope == 0) global = s;
        else if (!strcmp(owner_of(s->scope), cur_func)) return s;
    }
    return global;
}

static int temp_slot(const char *t)
{
    for (int i = 0; i < ntemps; i++) if (!strcmp(temp_name[i], t)) return i;
    if (ntemps == 512) { cg_error("too many temporaries in function %s", cur_func); return 0; }
    snprintf(temp_name[ntemps], sizeof temp_name[0], "%s", t);
    return ntemps++;
}

/* base type of a variable's type text: "int16[5]" -> "int16" */
static void base_type(const char *type, char *out_t, size_t n)
{
    snprintf(out_t, n, "%s", type);
    char *b = strchr(out_t, '[');
    if (b) *b = '\0';
}

static int type_bytes(const char *t)
{
    if (!strcmp(t, "char")) return 1;
    if (!strcmp(t, "int16") || !strcmp(t, "uint16")) return 2;
    return 4;                          /* int32, uint32, float */
}

/* assembly address of a symbol's first byte, e.g. "rbp-24" or "rel g_marks" */
static void sym_addr(const SymRec *s, char *buf, size_t n)
{
    if (s->scope == 0) {
        if (strchr(s->name, '@')) snprintf(buf, n, "rel g_%s_%d", s->name, s->id);
        else snprintf(buf, n, "rel g_%s", s->name);
    } else
        snprintf(buf, n, "rbp-%d", L - s->offset);
}

/* load a scalar of type t from [addr] into 64-bit register reg (rax/rcx/rdx) */
static void load_sized(const char *reg, const char *t, const char *addr)
{
    static const char *r32[] = { "rax", "eax", "rcx", "ecx", "rdx", "edx" };
    const char *reg32 = reg;
    for (int i = 0; i < 6; i += 2) if (!strcmp(reg, r32[i])) reg32 = r32[i + 1];
    if      (!strcmp(t, "int16"))  emit("movsx %s, word [%s]", reg, addr);
    else if (!strcmp(t, "uint16")) emit("movzx %s, word [%s]", reg32, addr);
    else if (!strcmp(t, "char"))   emit("movzx %s, byte [%s]", reg32, addr);
    else if (!strcmp(t, "uint32")) emit("mov %s, dword [%s]", reg32, addr);
    else if (!strcmp(t, "int32"))  emit("movsxd %s, dword [%s]", reg, addr);
    else cg_error("type '%s' is not supported by the code generator", t);
}

/* store the low bytes of rax (as type t) to [addr] */
static void store_sized(const char *t, const char *addr)
{
    switch (type_bytes(t)) {
    case 1: emit("mov byte [%s], al", addr); break;
    case 2: emit("mov word [%s], ax", addr); break;
    default:
        if (!strcmp(t, "float")) cg_error("type '%s' is not supported by the code generator", t);
        emit("mov dword [%s], eax", addr);
    }
}

/* operand (literal, temporary or scalar variable) -> register */
static void load(const char *reg, const char *opnd)
{
    if (is_lit(opnd)) {
        if (strchr(opnd, '.')) { cg_error("float value %s is not supported by the code generator", opnd); return; }
        emit("mov %s, %s", reg, opnd);
        return;
    }
    if (is_temp(opnd)) { emit("mov %s, [rbp-%d]", reg, L + 8 * (temp_slot(opnd) + 1)); return; }
    SymRec *s = find_var(opnd);
    if (!s) { cg_error("unknown operand '%s'", opnd); return; }
    char addr[64], t[48];
    sym_addr(s, addr, sizeof addr);
    base_type(s->type, t, sizeof t);
    load_sized(reg, t, addr);
}

/* rax -> destination (temporary or scalar variable) */
static void store(const char *dst)
{
    if (is_temp(dst)) { emit("mov [rbp-%d], rax", L + 8 * (temp_slot(dst) + 1)); return; }
    SymRec *s = find_var(dst);
    if (!s) { cg_error("unknown destination '%s'", dst); return; }
    char addr[64], t[48];
    sym_addr(s, addr, sizeof addr);
    base_type(s->type, t, sizeof t);
    store_sized(t, addr);
}

/* ======================= 4. FUNCTIONS ======================= */

static const char *ARG_REG[] = { "rdi", "rsi", "rdx", "rcx", "r8", "r9" };   /* System V order */

static FuncRec *func_rec(const char *name)
{
    for (int i = 0; i < nfuncs; i++) if (!strcmp(funcs[i].name, name)) return &funcs[i];
    return NULL;
}

/* parameters of function f in declaration order = SYM records of kind param
   whose scope is owned by f, in id order */
static int params_of(const char *f, SymRec **list, int max)
{
    int n = 0;
    for (int i = 0; i < nsyms && n < max; i++)
        if (!strcmp(syms[i].kind, "param") && !strcmp(owner_of(syms[i].scope), f)) list[n++] = &syms[i];
    return n;
}

static void count_temps(int from, int to)
{
    ntemps = 0;
    for (int i = from; i <= to; i++) {
        if (is_temp(q[i].a1)) temp_slot(q[i].a1);
        if (is_temp(q[i].a2)) temp_slot(q[i].a2);
        if (is_temp(q[i].r))  temp_slot(q[i].r);
    }
}

/* PARAM operands waiting for the next CALL */
static char pending[16][48];
static int  npending;

static void gen_quad(const Quad *x)
{
    if (!strcmp(x->op, "PARAM")) {
        if (npending == 6) { cg_error("call with more than 6 arguments in %s (only register arguments are supported)", cur_func); return; }
        snprintf(pending[npending++], 48, "%s", x->a1);
        return;
    }
    if (!strcmp(x->op, "CALL")) {                    /* CALL f n r */
        /* each argument goes through rax into its register, so loading one
           argument can never overwrite a register already filled */
        for (int i = 0; i < npending; i++) {
            load("rax", pending[i]);
            emit("mov %s, rax", ARG_REG[i]);
        }
        npending = 0;
        emit("call f_%s", x->a1);
        if (strcmp(x->r, "-")) store(x->r);          /* the result comes back in rax */
        return;
    }

    if (!strcmp(x->op, "ASSIGN")) { load("rax", x->a1); store(x->r); }
    else if (!strcmp(x->op, "ADD") || !strcmp(x->op, "SUB")) {      /* r = a1 +/- a2 */
        load("rax", x->a1);
        load("rcx", x->a2);
        emit("%s rax, rcx", !strcmp(x->op, "ADD") ? "add" : "sub");
        store(x->r);
    }
    else if (!strcmp(x->op, "INDEX") || !strcmp(x->op, "STIDX")) {
        /* INDEX a i r : r = a[i]        STIDX v i a : a[i] = v */
        int load_op = !strcmp(x->op, "INDEX");
        const char *arr = load_op ? x->a1 : x->r;
        SymRec *s = find_var(arr);
        if (!s) { cg_error("unknown array '%s'", arr); return; }
        char base[64], t[48], elem[96];
        sym_addr(s, base, sizeof base);
        base_type(s->type, t, sizeof t);
        if (!load_op) load("rax", x->a1);            /* value first, then the index */
        load("rcx", x->a2);
        emit("lea rdx, [%s]", base);
        snprintf(elem, sizeof elem, "rdx+rcx*%d", type_bytes(t));
        if (load_op) { load_sized("rax", t, elem); store(x->r); }
        else store_sized(t, elem);
    }
    else if (!strcmp(x->op, "FIELD") || !strcmp(x->op, "STFLD")) {
        /* FIELD p x r : r = p.x        STFLD v x p : p.x = v */
        int load_op = !strcmp(x->op, "FIELD");
        const char *var = load_op ? x->a1 : x->r;
        SymRec *s = find_var(var);
        if (!s || strncmp(s->type, "struct ", 7)) { cg_error("'%s' is not a struct variable", var); return; }
        const FieldRec *f = NULL;
        for (int i = 0; i < nfields; i++)
            if (!strcmp(fields[i].strct, s->type + 7) && !strcmp(fields[i].name, x->a2)) f = &fields[i];
        if (!f) { cg_error("unknown field '%s'", x->a2); return; }
        char base[64], addr[96];
        sym_addr(s, base, sizeof base);
        snprintf(addr, sizeof addr, "%s+%d", base, f->offset);   /* field = variable + offset */
        if (load_op) { load_sized("rax", f->type, addr); store(x->r); }
        else { load("rax", x->a1); store_sized(f->type, addr); }
    }
    else if (!strcmp(x->op, "LABEL")) fprintf(out, ".%s:\n", x->r);     /* labels are unique in the program */
    else if (!strcmp(x->op, "GOTO"))  emit("jmp .%s", x->r);
    else if (x->op[0] == 'I' && x->op[1] == 'F') {                        /* IFxx a b L */
        static const char *ops[][2] = { {"IFLT", "jl"}, {"IFGT", "jg"}, {"IFEQ", "je"},
                                        {"IFGE", "jge"}, {"IFLE", "jle"}, {"IFNE", "jne"} };
        const char *j = NULL;
        for (int k = 0; k < 6; k++) if (!strcmp(x->op, ops[k][0])) j = ops[k][1];
        if (!j) { cg_error("unknown jump '%s'", x->op); return; }
        load("rax", x->a1);           /* both widened to 64 bits by type, so a  */
        load("rcx", x->a2);           /* signed 64-bit compare is right for all */
        emit("cmp rax, rcx");
        emit("%s .%s", j, x->r);
    }
    else if (!strcmp(x->op, "RET")) {
        if (strcmp(x->a1, "-")) load("rax", x->a1);
        emit("jmp .ret_%s", cur_func);
    }
    else cg_error("TAC operation '%s' is not supported yet", x->op);
}

static void gen_function(int fs, int fe)
{
    cur_func = q[fs].a1;
    FuncRec *fr = func_rec(cur_func);
    if (!fr) { cg_error("function '%s' is not in the symbol table", cur_func); return; }
    L = (fr->framesize + 7) / 8 * 8;
    count_temps(fs + 1, fe - 1);
    int total = (L + 8 * ntemps + 15) / 16 * 16;

    fprintf(out, "\nglobal f_%s\nf_%s:\n", cur_func, cur_func);
    emit("push rbp");
    emit("mov rbp, rsp");
    if (total) emit("sub rsp, %d", total);

    SymRec *ps[16];
    int np = params_of(cur_func, ps, 16);
    if (np > 6) cg_error("function '%s' has more than 6 parameters (only register arguments are supported)", cur_func);
    for (int i = 0; i < np && i < 6; i++) {          /* spill register arguments into their slots */
        char addr[64], t[48];
        sym_addr(ps[i], addr, sizeof addr);
        base_type(ps[i]->type, t, sizeof t);
        emit("mov rax, %s", ARG_REG[i]);
        store_sized(t, addr);
    }

    for (int i = fs + 1; i < fe; i++) gen_quad(&q[i]);

    fprintf(out, ".ret_%s:\n", cur_func);
    emit("leave");
    emit("ret");
}

/* ======================= 5. GLOBAL DATA ======================= */

static void gen_globals(void)
{
    int any = 0;
    for (int i = 0; i < nsyms; i++) {
        SymRec *s = &syms[i];
        if (s->scope != 0 || strcmp(s->kind, "var")) continue;
        if (!any) { fprintf(out, "\nsection .bss\n"); any = 1; }
        char addr[64];
        sym_addr(s, addr, sizeof addr);
        emit("alignb 8");
        fprintf(out, "%s:  resb %d        ; %s\n", addr + 4, s->size > 0 ? s->size : 1, s->type);
    }
}

/* ======================= main ======================= */

int main(int argc, char **argv)
{
    if (argc < 2) { fprintf(stderr, "usage: %s <prog.otac>\n", argv[0]); return 2; }
    const char *in = argv[1];
    char dir[512], stem[256], p_sym[800], p_asm[800];
    path_dir(in, dir, sizeof dir);
    path_stem(in, stem, sizeof stem);
    snprintf(p_sym, sizeof p_sym, "%s/%s.sym", dir, stem);
    snprintf(p_asm, sizeof p_asm, "%s/%s.asm", dir, stem);

    if (!read_tac(in) || !read_sym(p_sym)) return 1;
    out = fopen(p_asm, "w");
    if (!out) { perror(p_asm); return 1; }
    fprintf(out, "; CITU-ASM v1 input=%s\n", in);
    fprintf(out, "default rel\nsection .text\n");

    for (int i = 0; i < nq; i++) {
        if (strcmp(q[i].op, "FUNC")) continue;
        int e = i + 1;
        while (e < nq && strcmp(q[e].op, "ENDFUNC")) e++;
        gen_function(i, e);
        i = e;
    }
    gen_globals();
    fprintf(out, "; END lines=%d errors=%d\n", nlines, nerrors);
    fclose(out);

    printf("[codegen] %s + %s -> %s (%d instructions, %d errors)\n", in, p_sym, p_asm, nlines, nerrors);
    fflush(stdout);
    if (nerrors) { fprintf(stderr, "[codegen] stopping: unsupported constructs\n"); return 1; }
    static const char *const next[] = { "opt2", "assemble" };
    return run_first_available(argv[0], next, 2, p_asm);
}
