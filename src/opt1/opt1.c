/*
 * opt1.c - Module 5: machine-independent optimizer (works on three-address code)
 *
 * Usage:   opt1 <prog.tac>
 * Reads:   prog.tac     (written by the icg module)
 * Writes:  prog.otac    same CITU-TAC format, fewer / simpler quads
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

static int removed_unreachable, removed_jumps, removed_labels;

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
            changed = 1;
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

static void optimize_function(int fs, int fe)
{
    for (int round = 0; round < 50; round++) {
        int c = 0;
        c |= pass_unreachable(fs, fe);
        c |= pass_thread_jumps(fs, fe);
        c |= pass_jump_to_next(fs, fe);
        c |= pass_unused_labels(fs, fe);
        if (!c) break;
    }
}

/* ======================= 4. OUTPUT ======================= */

static void write_otac(const char *path, const char *input)
{
    FILE *o = fopen(path, "w");
    if (!o) { perror(path); exit(1); }
    fprintf(o, "# CITU-TAC v1 input=%s optimized=unreachable,jumpthread,jumpnext,labels\n", input);
    fprintf(o, "# IDX\tOP\tARG1\tARG2\tRESULT\n");
    int k = 0;
    for (int i = 0; i < nq; i++)
        if (!q[i].dead) fprintf(o, "%d\t%s\t%s\t%s\t%s\n", k++, q[i].op, q[i].a1, q[i].a2, q[i].r);
    fprintf(o, "# END quads=%d removed=%d\n", k, nq_in - k);
    fclose(o);
}

int main(int argc, char **argv)
{
    if (argc < 2) { fprintf(stderr, "usage: %s <prog.tac>\n", argv[0]); return 2; }
    const char *tac = argv[1];
    char dir[512], stem[256], p_otac[800], note[600];
    path_dir(tac, dir, sizeof dir);
    path_stem(tac, stem, sizeof stem);
    snprintf(p_otac, sizeof p_otac, "%s/%s.otac", dir, stem);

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
    int out = 0;
    for (int i = 0; i < nq; i++) out += !q[i].dead;
    printf("[opt1] %s -> %s (%d -> %d quads: %d unreachable, %d jumps, %d labels removed)\n",
           tac, p_otac, nq_in, out, removed_unreachable, removed_jumps, removed_labels);
    fflush(stdout);
    return run_next_module(argv[0], "codegen", p_otac);
}
