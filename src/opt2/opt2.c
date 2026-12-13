/*
 * opt2.c - Module 7: optimizer 2 (peephole optimization on assembly)
 *
 * Usage:   opt2 <prog.asm>
 * Reads:   prog.asm     NASM text written by the code generator
 * Writes:  prog.oasm    the same format, with useless instructions removed
 * Then:    triggers assemble with prog.oasm.
 *
 * The program is kept as an array of text lines. Each rule looks at one
 * instruction and the next one (a "peephole") and deletes or rewrites it.
 * Rules repeat until a full pass changes nothing.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../common/citu.h"

#define MAXLINE 160

typedef struct {
    char text[MAXLINE];      /* the line without its newline              */
    int  dead;               /* removed by a rule                          */
} Line;

static Line *ln;
static int   nln, nin;       /* lines kept / instruction lines read        */
static int   n_jumpnext, n_movself, n_addzero, n_storeload, n_imm;

/* "    mov rax, rax" -> "mov rax, rax" (no leading/trailing blanks) */
static const char *body(const Line *l)
{
    const char *p = l->text;
    while (*p == ' ' || *p == '\t') p++;
    return p;
}

static int is_instr(const Line *l)    /* an indented instruction (not a label, comment or directive) */
{
    return !l->dead && (l->text[0] == ' ' || l->text[0] == '\t') && body(l)[0] && body(l)[0] != ';';
}

/* index of the next live line that is not blank or a comment, or -1 */
static int next_line(int i)
{
    for (int j = i + 1; j < nln; j++) {
        if (ln[j].dead) continue;
        const char *b = body(&ln[j]);
        if (*b == '\0' || *b == ';') continue;
        return j;
    }
    return -1;
}

static int read_asm(const char *path, char *input_note, size_t n)
{
    FILE *in = fopen(path, "r");
    if (!in) { perror(path); return 0; }
    char buf[512];
    int cap = 0;
    while (fgets(buf, sizeof buf, in)) {
        buf[strcspn(buf, "\r\n")] = '\0';
        if (!strncmp(buf, "; CITU-ASM", 10)) continue;   /* old header/footer: rewritten */
        if (!strncmp(buf, "; END", 5)) continue;
        if (nln == cap) { cap = cap ? cap * 2 : 512; ln = realloc(ln, (size_t)cap * sizeof(Line)); }
        snprintf(ln[nln].text, MAXLINE, "%.159s", buf);
        ln[nln].dead = 0;
        if (is_instr(&ln[nln])) nin++;
        nln++;
    }
    fclose(in);
    snprintf(input_note, n, "%s", path);
    return 1;
}

/* ---------------- rules ---------------- */

/* jmp .X  directly followed by  .X:  -> the jump goes where execution goes anyway */
static int rule_jump_to_next(int i)
{
    const char *b = body(&ln[i]);
    if (strncmp(b, "jmp ", 4)) return 0;
    int n = next_line(i);
    if (n < 0) return 0;
    char label[MAXLINE];
    snprintf(label, sizeof label, "%s:", b + 4);
    if (strcmp(ln[n].text, label)) return 0;
    ln[i].dead = 1; n_jumpnext++;
    return 1;
}

/* mov R, R  does nothing */
static int rule_mov_self(int i)
{
    char a[32], b[32];
    if (sscanf(body(&ln[i]), "mov %31[^,], %31s", a, b) != 2) return 0;
    if (strcmp(a, b) || strchr(a, '[')) return 0;
    ln[i].dead = 1; n_movself++;
    return 1;
}

/* add R, 0  /  sub R, 0  leave R unchanged (the flags are never used after them) */
static int rule_add_zero(int i)
{
    char op[8], reg[32], imm[32];
    if (sscanf(body(&ln[i]), "%7s %31[^,], %31s", op, reg, imm) != 3) return 0;
    if ((strcmp(op, "add") && strcmp(op, "sub")) || strcmp(imm, "0")) return 0;
    ln[i].dead = 1; n_addzero++;
    return 1;
}

/* mov [rbp-N], rax  directly followed by  mov rax, [rbp-N]  -> rax already
   holds that value, so the load is deleted. Only full 64-bit moves (temporary
   slots): a sized store followed by a widening load (mov dword .., eax then
   movsxd rax, ..) is not the same value in general and is left alone. A label
   in between stops it, since another jump could arrive there. */
static int rule_store_load(int i)
{
    char slot[64], slot2[64];
    if (sscanf(body(&ln[i]), "mov [%63[^]]], rax", slot) != 1) return 0;
    int n = next_line(i);
    if (n < 0 || !is_instr(&ln[n])) return 0;
    if (sscanf(body(&ln[n]), "mov rax, [%63[^]]]", slot2) != 1 || strcmp(slot, slot2)) return 0;
    ln[n].dead = 1; n_storeload++;
    return 1;
}

/* does register rcx (or ecx/cx/cl) appear in this instruction text? */
static int mentions_rcx(const char *b)
{
    return strstr(b, "rcx") || strstr(b, "ecx") || strstr(b, " cx") || strstr(b, ",cx") ||
           strstr(b, " cl") || strstr(b, ",cl");
}

/* Is rcx dead after line i, i.e. never read before it is written again?
   The code generator loads every operand afresh for each TAC quad, so rcx
   never carries a value across a label, jump or return. A call keeps it
   (rcx may be an argument), and anything we don't understand keeps it. */
static int rcx_dead_after(int i)
{
    for (int j = next_line(i); j >= 0; j = next_line(j)) {
        const char *b = body(&ln[j]);
        if (!is_instr(&ln[j])) return 1;                         /* a label */
        if (b[0] == 'j' || !strncmp(b, "leave", 5) || !strncmp(b, "ret", 3)) return 1;
        if (!strncmp(b, "call", 4)) return 0;
        char op[16], dst[32], src[64];
        if (sscanf(b, "%15s %31[^,], %63[^\n]", op, dst, src) == 3 &&
            (!strcmp(dst, "rcx") || !strcmp(dst, "ecx")) && !strncmp(op, "mov", 3) && !mentions_rcx(src))
            return 1;                                            /* written before any read */
        if (mentions_rcx(b)) return 0;                           /* read */
    }
    return 1;
}

/* mov rcx, IMM  followed by  add/sub/cmp rax, rcx  ->  add/sub/cmp rax, IMM
   (when IMM fits in a signed 32-bit immediate and rcx is dead afterwards) */
static int rule_immediate(int i)
{
    char imm[32];
    if (sscanf(body(&ln[i]), "mov rcx, %31s", imm) != 1) return 0;
    char *end;
    long long v = strtoll(imm, &end, 10);
    if (*end || v < -2147483648LL || v > 2147483647LL) return 0;
    int n = next_line(i);
    if (n < 0 || !is_instr(&ln[n])) return 0;
    char op[8];
    const char *b = body(&ln[n]);
    if (sscanf(b, "%7s rax, rcx", op) != 1 || strcmp(b + strlen(op), " rax, rcx")) return 0;
    if (strcmp(op, "add") && strcmp(op, "sub") && strcmp(op, "cmp")) return 0;
    if (!rcx_dead_after(n)) return 0;
    snprintf(ln[n].text, MAXLINE, "    %s rax, %s", op, imm);
    ln[i].dead = 1; n_imm++;
    return 1;
}

static void optimize(void)
{
    for (int round = 0; round < 50; round++) {
        int changed = 0;
        for (int i = 0; i < nln; i++) {
            if (!is_instr(&ln[i])) continue;
            changed |= rule_jump_to_next(i) || rule_mov_self(i) || rule_add_zero(i) ||
                       rule_store_load(i) || rule_immediate(i);
        }
        if (!changed) break;
    }
}

int main(int argc, char **argv)
{
    if (argc < 2) { fprintf(stderr, "usage: %s <prog.asm>\n", argv[0]); return 2; }
    const char *in = argv[1];
    char dir[512], stem[256], p_oasm[800], note[600];
    path_dir(in, dir, sizeof dir);
    path_stem(in, stem, sizeof stem);
    snprintf(p_oasm, sizeof p_oasm, "%s/%s.oasm", dir, stem);

    if (!read_asm(in, note, sizeof note)) return 1;
    optimize();

    FILE *o = fopen(p_oasm, "w");
    if (!o) { perror(p_oasm); return 1; }
    fprintf(o, "; CITU-ASM v1 input=%s optimized=jumpnext,movself,addzero,storeload,immediate\n", note);
    int kept = 0;
    for (int i = 0; i < nln; i++) {
        if (ln[i].dead) continue;
        fprintf(o, "%s\n", ln[i].text);
        if (is_instr(&ln[i])) kept++;
    }
    fprintf(o, "; END lines=%d removed=%d\n", kept, nin - kept);
    fclose(o);

    printf("[opt2] %s -> %s (%d -> %d instructions: %d jumps to next line, %d mov to itself, %d add/sub 0, "
           "%d store-load, %d immediates)\n",
           in, p_oasm, nin, kept, n_jumpnext, n_movself, n_addzero, n_storeload, n_imm);
    fflush(stdout);
    return run_next_module(argv[0], "assemble", p_oasm);
}
