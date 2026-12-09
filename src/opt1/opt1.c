/*
 * opt1.c - Module 5: machine-independent optimizer (works on three-address code)
 *
 * Usage:   opt1 <prog.tac>
 * Reads:   prog.tac     (written by the icg module)
 * Writes:  prog.otac    same CITU-TAC format, fewer / simpler quads
 *          prog.potac   the optimized code as readable statements
 *          prog.optlog  what each pass changed, per function and round
 * Then:    triggers codegen with prog.otac.
 *
 * Every pass works one function at a time and passes repeat until nothing
 * changes. Removed quads are only marked dead and squeezed out at the end.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../common/citu.h"

/* ======================= 1. QUADS (read from .tac) ======================= */

typedef struct {
    char op[12];
    char a1[48], a2[48], r[48];
    int  dead;
} Quad;

static Quad *q;
static int   nq, capq, nq_in;

static int is(const Quad *x, const char *op) { return strcmp(x->op, op) == 0; }
static int is_cond(const Quad *x) { return x->op[0] == 'I' && x->op[1] == 'F'; }       /* IFLT ... IFNE */
static int is_jump(const Quad *x) { return is_cond(x) || is(x, "GOTO"); }

static int read_tac(const char *path, char *input_note, size_t n)
{
    FILE *in = fopen(path, "r");
    if (!in) { perror(path); return 0; }
    char buf[512];
    int lineno = 0;
    while (fgets(buf, sizeof buf, in)) {
        lineno++;
        if (lineno == 1 && strncmp(buf, "# CITU-TAC", 10) != 0) {
            fprintf(stderr, "%s: not a CITU-TAC file\n", path); fclose(in); return 0;
        }
        if (buf[0] == '#' || buf[0] == '\n') continue;
        buf[strcspn(buf, "\n")] = '\0';
        char *f[6]; int nf = 0;
        for (char *p = strtok(buf, "\t"); p && nf < 6; p = strtok(NULL, "\t")) f[nf++] = p;
        if (nf != 5) { fprintf(stderr, "%s:%d: expected 5 fields\n", path, lineno); fclose(in); return 0; }
        if (nq == capq) { capq = capq ? capq * 2 : 256; q = realloc(q, (size_t)capq * sizeof(Quad)); }
        Quad *x = &q[nq++];
        snprintf(x->op, sizeof x->op, "%s", f[1]);
        snprintf(x->a1, sizeof x->a1, "%s", f[2]);
        snprintf(x->a2, sizeof x->a2, "%s", f[3]);
        snprintf(x->r,  sizeof x->r,  "%s", f[4]);
        x->dead = 0;
    }
    fclose(in);
    snprintf(input_note, n, "%s", path);
    nq_in = nq;
    return 1;
}

/* ======================= 2. BASIC BLOCKS AND CFG ======================= */

typedef struct {
    int first, last;          /* quad range [first, last]            */
    int succ[2], nsucc;       /* successor block numbers             */
    int reach;                /* reachable from the function entry   */
} Block;

static Block blk[4096];
static int   nblk;

/* next live quad after i, or -1 */
static int next_live(int i, int end)
{
    for (int j = i + 1; j <= end; j++) if (!q[j].dead) return j;
    return -1;
}

static int block_of_label(const char *label)
{
    for (int b = 0; b < nblk; b++)
        if (is(&q[blk[b].first], "LABEL") && strcmp(q[blk[b].first].r, label) == 0) return b;
    return -1;
}

/* Split the live quads strictly between FUNC (fs) and ENDFUNC (fe) into
   basic blocks. A block starts at the first quad, at every LABEL, and right
   after every jump or RET. */
static void build_blocks(int fs, int fe)
{
    nblk = 0;
    int start = -1;
    for (int i = fs + 1; i < fe; i++) {
        if (q[i].dead) continue;
        if (start < 0) start = i;
        else if (is(&q[i], "LABEL")) {               /* a label opens a new block */
            int prev = i - 1;
            while (q[prev].dead) prev--;
            blk[nblk++] = (Block){ start, prev, {0, 0}, 0, 0 };
            start = i;
        }
        if (is_jump(&q[i]) || is(&q[i], "RET")) {    /* a jump or return closes one */
            blk[nblk++] = (Block){ start, i, {0, 0}, 0, 0 };
            start = -1;
        }
    }
    if (start >= 0) {
        int last = fe - 1;
        while (q[last].dead) last--;
        blk[nblk++] = (Block){ start, last, {0, 0}, 0, 0 };
    }
    /* edges */
    for (int b = 0; b < nblk; b++) {
        Quad *end = &q[blk[b].last];
        Block *B = &blk[b];
        if (is(end, "RET")) continue;
        if (is(end, "GOTO")) { B->succ[B->nsucc++] = block_of_label(end->r); continue; }
        if (is_cond(end)) B->succ[B->nsucc++] = block_of_label(end->r);
        if (b + 1 < nblk) B->succ[B->nsucc++] = b + 1;   /* fall through */
    }
}

/* ======================= 3. CONTROL-FLOW PASSES ======================= */

static int removed_unreachable, removed_jumps, removed_labels, threaded;

/* blocks that can't be reached from the entry block are deleted */
static int pass_unreachable(int fs, int fe)
{
    build_blocks(fs, fe);
    if (nblk == 0) return 0;
    int stack[4096], top = 0, changed = 0;
    blk[0].reach = 1;
    stack[top++] = 0;
    while (top) {
        Block *B = &blk[stack[--top]];
        for (int k = 0; k < B->nsucc; k++) {
            int s = B->succ[k];
            if (s >= 0 && !blk[s].reach) { blk[s].reach = 1; stack[top++] = s; }
        }
    }
    for (int b = 0; b < nblk; b++)
        if (!blk[b].reach)
            for (int i = blk[b].first; i <= blk[b].last; i++)
                if (!q[i].dead) { q[i].dead = 1; removed_unreachable++; changed = 1; }
    return changed;
}

/* GOTO L / IFxx a b L where the next live quad is LABEL L: the jump goes
   where execution would go anyway, so it is deleted (conditions have no
   side effects in TAC, their operands were computed earlier). */
static int pass_jump_to_next(int fs, int fe)
{
    int changed = 0;
    for (int i = fs + 1; i < fe; i++) {
        if (q[i].dead || !is_jump(&q[i])) continue;
        int n = next_live(i, fe);
        if (n >= 0 && is(&q[n], "LABEL") && strcmp(q[n].r, q[i].r) == 0) {
            q[i].dead = 1; removed_jumps++; changed = 1;
        }
    }
    return changed;
}

/* GOTO L1 where L1: GOTO L2  ->  GOTO L2  (jump threading) */
static int pass_thread_jumps(int fs, int fe)
{
    int changed = 0;
    for (int i = fs + 1; i < fe; i++) {
        if (q[i].dead || !is_jump(&q[i])) continue;
        for (int hops = 0; hops < 16; hops++) {
            int target = -1;
            for (int j = fs + 1; j < fe; j++)
                if (!q[j].dead && is(&q[j], "LABEL") && strcmp(q[j].r, q[i].r) == 0) { target = j; break; }
            if (target < 0) break;
            int n = next_live(target, fe);
            if (n < 0 || !is(&q[n], "GOTO") || strcmp(q[n].r, q[i].r) == 0) break;
            snprintf(q[i].r, sizeof q[i].r, "%s", q[n].r);
            threaded++; changed = 1;
        }
    }
    return changed;
}

/* labels nobody jumps to are deleted */
static int pass_unused_labels(int fs, int fe)
{
    int changed = 0;
    for (int i = fs + 1; i < fe; i++) {
        if (q[i].dead || !is(&q[i], "LABEL")) continue;
        int used = 0;
        for (int j = fs + 1; j < fe && !used; j++)
            if (!q[j].dead && is_jump(&q[j]) && strcmp(q[j].r, q[i].r) == 0) used = 1;
        if (!used) { q[i].dead = 1; removed_labels++; changed = 1; }
    }
    return changed;
}

/* ======================= 4. DATA-FLOW PASSES ======================= */

static int folded, propagated, removed_temps, coalesced, simplified, cse_hits, forwarded, dead_stores;

static int is_lit(const char *s)
{
    if (*s == '-') s++;
    if (!*s) return 0;
    int dot = 0;
    for (; *s; s++) {
        if (*s == '.') { if (dot++) return 0; }
        else if (*s < '0' || *s > '9') return 0;
    }
    return 1;
}
static int is_temp(const char *s)
{
    if (s[0] != 't' || !s[1]) return 0;
    for (s++; *s; s++) if (*s < '0' || *s > '9') return 0;
    return 1;
}
static int is_name(const char *s) { return strcmp(s, "-") && !is_lit(s); }

/* ops whose RESULT field is a scalar destination */
static int defines(const Quad *x)
{
    return is(x, "ASSIGN") || is(x, "ADD") || is(x, "SUB") || is(x, "INDEX") || is(x, "FIELD") ||
           (is(x, "CALL") && strcmp(x->r, "-"));
}

static void fmt_num(char *out, size_t n, double v, int as_float)
{
    if (as_float) snprintf(out, n, "%g", v);
    else snprintf(out, n, "%ld", (long)v);
}

/* ADD/SUB of two literals -> ASSIGN result; IFxx of two literals -> GOTO or nothing */
static int pass_fold(int fs, int fe)
{
    int changed = 0;
    for (int i = fs + 1; i < fe; i++) {
        Quad *x = &q[i];
        if (x->dead || !is_lit(x->a1) || !is_lit(x->a2)) continue;
        double a = atof(x->a1), b = atof(x->a2);
        int fl = strchr(x->a1, '.') || strchr(x->a2, '.');
        if (is(x, "ADD") || is(x, "SUB")) {
            char v[48];
            fmt_num(v, sizeof v, is(x, "ADD") ? a + b : a - b, fl);
            snprintf(x->op, sizeof x->op, "ASSIGN");
            snprintf(x->a1, sizeof x->a1, "%s", v);
            snprintf(x->a2, sizeof x->a2, "-");
            folded++; changed = 1;
        } else if (is_cond(x)) {
            int t = is(x, "IFLT") ? a < b : is(x, "IFGT") ? a > b : is(x, "IFEQ") ? a == b :
                    is(x, "IFGE") ? a >= b : is(x, "IFLE") ? a <= b : a != b;
            if (t) { snprintf(x->op, sizeof x->op, "GOTO"); strcpy(x->a1, "-"); strcpy(x->a2, "-"); }
            else x->dead = 1;
            folded++; changed = 1;
        }
    }
    return changed;
}

/* Algebraic identities on names (literal-only cases are folded above):
     x + 0, 0 + x, x - 0  ->  ASSIGN x
     x - x                ->  ASSIGN 0                                    */
static int pass_algebra(int fs, int fe)
{
    int changed = 0;
    for (int i = fs + 1; i < fe; i++) {
        Quad *x = &q[i];
        if (x->dead) continue;
        /* a variable compared with itself: x = x, x <= x, x >= x are always
           true (-> GOTO); x != x, x < x, x > x are always false (deleted) */
        if (is_cond(x) && is_name(x->a1) && strcmp(x->a1, x->a2) == 0) {
            if (is(x, "IFEQ") || is(x, "IFLE") || is(x, "IFGE")) {
                snprintf(x->op, sizeof x->op, "GOTO");
                strcpy(x->a1, "-"); strcpy(x->a2, "-");
            } else x->dead = 1;
            simplified++; changed = 1;
            continue;
        }
        if (!(is(x, "ADD") || is(x, "SUB"))) continue;
        int z1 = is_lit(x->a1) && atof(x->a1) == 0.0;
        int z2 = is_lit(x->a2) && atof(x->a2) == 0.0;
        char keep[48];
        if (z2)                          snprintf(keep, sizeof keep, "%s", x->a1);   /* x + 0, x - 0 */
        else if (z1 && is(x, "ADD"))     snprintf(keep, sizeof keep, "%s", x->a2);   /* 0 + x        */
        else if (is(x, "SUB") && is_name(x->a1) && strcmp(x->a1, x->a2) == 0)
                                         snprintf(keep, sizeof keep, "0");          /* x - x        */
        else continue;
        snprintf(x->op, sizeof x->op, "ASSIGN");
        memcpy(x->a1, keep, sizeof keep);
        snprintf(x->a2, sizeof x->a2, "-");
        simplified++; changed = 1;
    }
    return changed;
}

/* Constant and copy propagation inside one basic block.
   After  ASSIGN v - x  (v a literal or a name), later reads of x in the same
   block use v instead, until x or v is written again. Array/struct names in
   INDEX/FIELD/STIDX/STFLD are never replaced, only scalar operands. A CALL
   may change globals, so it forgets everything. */
#define MAXCOPY 128
static char cp_dst[MAXCOPY][48], cp_src[MAXCOPY][48];
static int  ncp;

static void cp_kill(const char *name)
{
    for (int k = 0; k < ncp; k++)
        if (strcmp(cp_dst[k], name) == 0 || strcmp(cp_src[k], name) == 0) {
            ncp--;
            if (k != ncp) { memcpy(cp_dst[k], cp_dst[ncp], 48); memcpy(cp_src[k], cp_src[ncp], 48); }
            k--;
        }
}
static int cp_use(char *operand)
{
    if (!is_name(operand)) return 0;
    for (int k = 0; k < ncp; k++)
        if (strcmp(cp_dst[k], operand) == 0) { snprintf(operand, 48, "%s", cp_src[k]); return 1; }
    return 0;
}

static int pass_propagate(int fs, int fe)
{
    int changed = 0;
    ncp = 0;
    for (int i = fs + 1; i < fe; i++) {
        Quad *x = &q[i];
        if (x->dead) continue;
        if (is(x, "LABEL")) { ncp = 0; continue; }          /* new block */

        /* rewrite the scalar operands this quad reads */
        int c = 0;
        if (is(x, "ASSIGN") || is(x, "PARAM") || is(x, "RET")) c += cp_use(x->a1);
        else if (is(x, "ADD") || is(x, "SUB") || is_cond(x)) { c += cp_use(x->a1); c += cp_use(x->a2); }
        else if (is(x, "INDEX")) c += cp_use(x->a2);                       /* the index */
        else if (is(x, "STIDX")) { c += cp_use(x->a1); c += cp_use(x->a2); } /* value, index */
        else if (is(x, "STFLD")) c += cp_use(x->a1);                       /* value */
        if (c) { propagated += c; changed = 1; }

        /* update what is known */
        if (is(x, "CALL")) ncp = 0;
        if (defines(x)) {
            cp_kill(x->r);
            if (is(x, "ASSIGN") && strcmp(x->a1, x->r) && ncp < MAXCOPY) {
                snprintf(cp_dst[ncp], 48, "%s", x->r);
                snprintf(cp_src[ncp], 48, "%s", x->a1);
                ncp++;
            }
        }
        if (is_jump(x) || is(x, "RET")) ncp = 0;           /* block ends */
    }
    return changed;
}

/* Local common-subexpression elimination + store-to-load forwarding.
   Inside one basic block we remember "holder already contains op(a1, a2)".
   A later quad computing the same thing becomes ASSIGN holder. After
   STFLD v x p we also know "FIELD p x" is v (and the same for STIDX/INDEX).
   A fact is forgotten when a1, a2 or holder is written, when the array or
   struct it reads is stored into, at a CALL, and at every block boundary. */
#define MAXAV 128
typedef struct { char op[12], a1[48], a2[48], holder[48]; int fwd; } Avail;
static Avail av[MAXAV];
static int   nav;

static void av_drop(int k) { av[k] = av[--nav]; }

static void av_kill_name(const char *name)
{
    for (int k = 0; k < nav; k++)
        if (!strcmp(av[k].a1, name) || !strcmp(av[k].a2, name) || !strcmp(av[k].holder, name)) av_drop(k--);
}

static void av_kill_object(const char *op, const char *obj)       /* all INDEX a * or FIELD p * */
{
    for (int k = 0; k < nav; k++)
        if (!strcmp(av[k].op, op) && !strcmp(av[k].a1, obj)) av_drop(k--);
}

static void av_add(const char *op, const char *a1, const char *a2, const char *holder, int fwd)
{
    if (nav == MAXAV) return;
    snprintf(av[nav].op, sizeof av[nav].op, "%s", op);
    snprintf(av[nav].a1, 48, "%s", a1);
    snprintf(av[nav].a2, 48, "%s", a2);
    snprintf(av[nav].holder, 48, "%s", holder);
    av[nav].fwd = fwd;
    nav++;
}

static int av_find(const Quad *x)
{
    for (int k = 0; k < nav; k++) {
        if (strcmp(av[k].op, x->op)) continue;
        if (!strcmp(av[k].a1, x->a1) && !strcmp(av[k].a2, x->a2)) return k;
        if (is(x, "ADD") && !strcmp(av[k].a1, x->a2) && !strcmp(av[k].a2, x->a1)) return k;   /* a+b = b+a */
    }
    return -1;
}

static int pass_cse(int fs, int fe)
{
    int changed = 0;
    nav = 0;
    for (int i = fs + 1; i < fe; i++) {
        Quad *x = &q[i];
        if (x->dead) continue;
        if (is(x, "LABEL")) { nav = 0; continue; }
        int expr = is(x, "ADD") || is(x, "SUB") || is(x, "INDEX") || is(x, "FIELD");

        if (expr) {
            int k = av_find(x);
            if (k >= 0 && strcmp(av[k].holder, x->r)) {
                if (av[k].fwd) forwarded++; else cse_hits++;
                char h[48];
                memcpy(h, av[k].holder, sizeof h);
                snprintf(x->op, sizeof x->op, "ASSIGN");
                memcpy(x->a1, h, sizeof h);
                snprintf(x->a2, sizeof x->a2, "-");
                changed = 1;
                expr = 0;
            }
        }
        if (is(x, "STIDX")) {                         /* a[i] = v */
            av_kill_object("INDEX", x->r);
            av_add("INDEX", x->r, x->a2, x->a1, 1);
        } else if (is(x, "STFLD")) {                  /* p.x = v */
            av_kill_object("FIELD", x->r);
            av_add("FIELD", x->r, x->a2, x->a1, 1);
        } else if (defines(x)) {
            av_kill_name(x->r);
            if (expr && strcmp(x->r, x->a1) && strcmp(x->r, x->a2)) av_add(x->op, x->a1, x->a2, x->r, 0);
        }
        if (is(x, "CALL") || is_jump(x) || is(x, "RET")) nav = 0;
    }
    return changed;
}

/* how many times operand 'name' is read in the function */
static int reads(int fs, int fe, const char *name)
{
    int n = 0;
    for (int i = fs + 1; i < fe; i++) {
        Quad *x = &q[i];
        if (x->dead) continue;
        if (strcmp(x->a1, name) == 0 && !is(x, "CALL") && !is(x, "LABEL")) n++;
        if (strcmp(x->a2, name) == 0 && !is(x, "FIELD") && !is(x, "STFLD") && !is(x, "CALL")) n++;
        if ((is(x, "STIDX") || is(x, "STFLD")) && strcmp(x->r, name) == 0) n++;
    }
    return n;
}

/* t = a + b ; x = t   (t read nowhere else)   ->   x = a + b */
static int pass_coalesce(int fs, int fe)
{
    int changed = 0;
    for (int i = fs + 1; i < fe; i++) {
        Quad *x = &q[i];
        if (x->dead || !defines(x) || !is_temp(x->r)) continue;
        int n = next_live(i, fe);
        if (n < 0 || !is(&q[n], "ASSIGN") || strcmp(q[n].a1, x->r)) continue;
        if (reads(fs, fe, x->r) != 1) continue;
        char dst[48];
        memcpy(dst, q[n].r, sizeof dst);
        memcpy(x->r, dst, sizeof dst);
        q[n].dead = 1;
        coalesced++; changed = 1;
    }
    return changed;
}

/* a temporary that is written but never read is deleted;
   for a CALL only the result is dropped, the call stays */
static int pass_dead_temps(int fs, int fe)
{
    int changed = 0;
    for (int i = fs + 1; i < fe; i++) {
        Quad *x = &q[i];
        if (x->dead || !defines(x) || !is_temp(x->r) || reads(fs, fe, x->r)) continue;
        if (is(x, "CALL")) strcpy(x->r, "-");
        else x->dead = 1;
        removed_temps++; changed = 1;
    }
    return changed;
}

/* names declared by GLOBAL quads: stores to them are always kept, because
   another function (or the next call of this one) may read them */
static int is_global(const char *name)
{
    for (int i = 0; i < nq; i++)
        if (is(&q[i], "GLOBAL") && strcmp(q[i].a1, name) == 0) return 1;
    return 0;
}

/* arrays and structs are only ever changed through STIDX/STFLD, which this
   pass never deletes; skip any name used that way */
static int is_aggregate(int fs, int fe, const char *name)
{
    for (int i = fs + 1; i < fe; i++) {
        Quad *x = &q[i];
        if (x->dead) continue;
        if ((is(x, "INDEX") || is(x, "FIELD")) && strcmp(x->a1, name) == 0) return 1;
        if ((is(x, "STIDX") || is(x, "STFLD")) && strcmp(x->r, name) == 0) return 1;
    }
    return 0;
}

/* Dead stores: a local scalar variable that is never read anywhere in the
   function has every assignment to it deleted. A CALL that assigns it keeps
   the call (it may have side effects) and only drops the result. */
static int pass_dead_stores(int fs, int fe)
{
    int changed = 0;
    for (int i = fs + 1; i < fe; i++) {
        Quad *x = &q[i];
        if (x->dead || !defines(x) || is_temp(x->r)) continue;
        if (reads(fs, fe, x->r) || is_global(x->r) || is_aggregate(fs, fe, x->r)) continue;
        if (is(x, "CALL")) strcpy(x->r, "-");
        else x->dead = 1;
        dead_stores++; changed = 1;
    }
    return changed;
}

/* ---- optimization log: what each pass changed, per function and round ---- */
typedef struct { char func[48]; int round; const char *pass; int changes; } LogRow;
typedef struct { char func[48]; int before, after, rounds; } LogSum;
static LogRow logrow[4096]; static int nlog;
static LogSum logsum[128];  static int nsum;

static int live_quads(int fs, int fe)
{
    int n = 0;
    for (int i = fs; i <= fe; i++) n += !q[i].dead;
    return n;
}

typedef int (*PassFn)(int, int);
typedef struct { const char *name; PassFn fn; int *counter, *counter2; } Pass;

static void optimize_function(int fs, int fe)
{
    const Pass passes[] = {
        { "constfold",   pass_fold,          &folded,              NULL },
        { "algebra",     pass_algebra,       &simplified,          NULL },
        { "propagate",   pass_propagate,     &propagated,          NULL },
        { "cse",         pass_cse,           &cse_hits,            &forwarded },
        { "coalesce",    pass_coalesce,      &coalesced,           NULL },
        { "deadtemps",   pass_dead_temps,    &removed_temps,       NULL },
        { "deadstore",   pass_dead_stores,   &dead_stores,         NULL },
        { "unreachable", pass_unreachable,   &removed_unreachable, NULL },
        { "jumpthread",  pass_thread_jumps,  &threaded,            NULL },
        { "jumpnext",    pass_jump_to_next,  &removed_jumps,       NULL },
        { "labels",      pass_unused_labels, &removed_labels,      NULL },
    };
    const int npass = (int)(sizeof passes / sizeof passes[0]);
    LogSum *sum = nsum < 128 ? &logsum[nsum++] : NULL;
    if (sum) { snprintf(sum->func, sizeof sum->func, "%s", q[fs].a1); sum->before = live_quads(fs, fe); }

    int round;
    for (round = 1; round <= 50; round++) {
        int c = 0;
        for (int k = 0; k < npass; k++) {
            int before = *passes[k].counter + (passes[k].counter2 ? *passes[k].counter2 : 0);
            c |= passes[k].fn(fs, fe);
            int n = *passes[k].counter + (passes[k].counter2 ? *passes[k].counter2 : 0) - before;
            if (n && nlog < 4096) {
                LogRow *r = &logrow[nlog++];
                snprintf(r->func, sizeof r->func, "%s", q[fs].a1);
                r->round = round; r->pass = passes[k].name; r->changes = n;
            }
        }
        if (!c) break;
    }
    if (sum) { sum->after = live_quads(fs, fe); sum->rounds = round; }
}

/* prog.optlog: one row per pass that changed something */
static void write_optlog(const char *path, const char *input, int before, int after)
{
    FILE *o = fopen(path, "w");
    if (!o) { perror(path); return; }
    fprintf(o, "# CITU-OPTLOG v1 input=%s\n", input);
    fprintf(o, "# LOG\tFUNC\tROUND\tPASS\tCHANGES\n");
    for (int i = 0; i < nlog; i++)
        fprintf(o, "LOG\t%s\t%d\t%s\t%d\n", logrow[i].func, logrow[i].round, logrow[i].pass, logrow[i].changes);
    fprintf(o, "# SUMMARY\tFUNC\tQUADS_BEFORE\tQUADS_AFTER\tROUNDS\n");
    for (int i = 0; i < nsum; i++)
        fprintf(o, "SUMMARY\t%s\t%d\t%d\t%d\n", logsum[i].func, logsum[i].before, logsum[i].after, logsum[i].rounds);
    fprintf(o, "# END quads_before=%d quads_after=%d\n", before, after);
    fclose(o);
}

/* ======================= 5. OUTPUT ======================= */

static void write_otac(const char *path, const char *input)
{
    FILE *o = fopen(path, "w");
    if (!o) { perror(path); exit(1); }
    fprintf(o, "# CITU-TAC v1 input=%s optimized=constfold,algebra,constprop,copyprop,cse,storefwd,coalesce,deadtemps,deadstore,unreachable,jumpthread,jumpnext,labels\n", input);
    fprintf(o, "# IDX\tOP\tARG1\tARG2\tRESULT\n");
    int k = 0;
    for (int i = 0; i < nq; i++)
        if (!q[i].dead) fprintf(o, "%d\t%s\t%s\t%s\t%s\n", k++, q[i].op, q[i].a1, q[i].a2, q[i].r);
    fprintf(o, "# END quads=%d removed=%d\n", k, nq_in - k);
    fclose(o);
}

/* prog.potac: readable view, same layout as icg's .ptac */
static void write_potac(const char *path)
{
    FILE *o = fopen(path, "w");
    if (!o) { perror(path); return; }
    fprintf(o, "# readable view of the .otac file (not read by any module)\n");
    static const char *cnd[] = { "IFLT", "<", "IFGT", ">", "IFEQ", "==", "IFGE", ">=", "IFLE", "<=", "IFNE", "!=" };
    int k = 0;
    for (int i = 0; i < nq; i++) {
        Quad *x = &q[i];
        if (x->dead) continue;
        const char *a = x->a1, *b = x->a2, *r = x->r;
        if      (is(x, "GLOBAL"))  fprintf(o, "global %s : %s\n", a, b);
        else if (is(x, "FUNC"))    fprintf(o, "\nfunc %s (%s params):\n", a, b);
        else if (is(x, "ENDFUNC")) fprintf(o, "end %s\n", a);
        else if (is(x, "LABEL"))   fprintf(o, "%s:\n", r);
        else if (is(x, "ASSIGN"))  fprintf(o, "%4d    %s = %s\n", k, r, a);
        else if (is(x, "ADD"))     fprintf(o, "%4d    %s = %s + %s\n", k, r, a, b);
        else if (is(x, "SUB"))     fprintf(o, "%4d    %s = %s - %s\n", k, r, a, b);
        else if (is(x, "INDEX"))   fprintf(o, "%4d    %s = %s[%s]\n", k, r, a, b);
        else if (is(x, "STIDX"))   fprintf(o, "%4d    %s[%s] = %s\n", k, r, b, a);
        else if (is(x, "FIELD"))   fprintf(o, "%4d    %s = %s.%s\n", k, r, a, b);
        else if (is(x, "STFLD"))   fprintf(o, "%4d    %s.%s = %s\n", k, r, b, a);
        else if (is(x, "GOTO"))    fprintf(o, "%4d    goto %s\n", k, r);
        else if (is(x, "PARAM"))   fprintf(o, "%4d    param %s\n", k, a);
        else if (is(x, "CALL"))  { if (strcmp(r, "-")) fprintf(o, "%4d    %s = call %s, %s\n", k, r, a, b);
                                   else fprintf(o, "%4d    call %s, %s\n", k, a, b); }
        else if (is(x, "RET"))   { if (strcmp(a, "-")) fprintf(o, "%4d    return %s\n", k, a);
                                   else fprintf(o, "%4d    return\n", k); }
        else if (is_cond(x))
            for (int c = 0; c < 12; c += 2)
                if (is(x, cnd[c])) fprintf(o, "%4d    if %s %s %s goto %s\n", k, a, cnd[c + 1], b, r);
        k++;
    }
    fclose(o);
}

int main(int argc, char **argv)
{
    if (argc < 2) { fprintf(stderr, "usage: %s <prog.tac>\n", argv[0]); return 2; }
    const char *tac = argv[1];
    char dir[512], stem[256], p_otac[800], p_potac[800], p_log[800], note[600];
    path_dir(tac, dir, sizeof dir);
    path_stem(tac, stem, sizeof stem);
    snprintf(p_otac, sizeof p_otac, "%s/%s.otac", dir, stem);
    snprintf(p_potac, sizeof p_potac, "%s/%s.potac", dir, stem);
    snprintf(p_log, sizeof p_log, "%s/%s.optlog", dir, stem);

    if (!read_tac(tac, note, sizeof note)) return 1;

    /* optimize each FUNC ... ENDFUNC range on its own */
    for (int i = 0; i < nq; i++) {
        if (!is(&q[i], "FUNC")) continue;
        int e = i + 1;
        while (e < nq && !is(&q[e], "ENDFUNC")) e++;
        if (e == nq) { fprintf(stderr, "%s: FUNC %s has no ENDFUNC\n", tac, q[i].a1); return 1; }
        optimize_function(i, e);
        i = e;
    }

    write_otac(p_otac, note);
    write_potac(p_potac);
    int out = 0;
    for (int i = 0; i < nq; i++) out += !q[i].dead;
    write_optlog(p_log, note, nq_in, out);
    printf("[opt1] %s -> %s (%d -> %d quads: %d folded, %d simplified, %d operands propagated, %d cse, %d forwarded, %d coalesced, "
           "%d dead temps, %d dead stores, %d unreachable, %d jumps, %d labels removed)\n",
           tac, p_otac, nq_in, out, folded, simplified, propagated, cse_hits, forwarded, coalesced, removed_temps, dead_stores,
           removed_unreachable, removed_jumps, removed_labels);
    fflush(stdout);
    return run_next_module(argv[0], "codegen", p_otac);
}
