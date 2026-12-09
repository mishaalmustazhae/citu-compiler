/*
 * lexer.c - Module 1: lexical analyzer for Citu
 *
 * Usage:   lexer <source.citu> [outdir]          (outdir defaults to "out")
 * Reads:   source.citu
 * Writes:  <outdir>/<stem>.tok
 * Then:    triggers the parser module with the .tok file.
 *
 * Comments: // to the end of the line, and block comments that open with a
 * slash-star and close with star-slash (they may span lines).
 * Every lexical error is reported with its source line and a ^ under it.
 *
 * A hand-coded DFA: the first character picks the path (letter -> word,
 * digit -> number, symbol -> operator/punctuation). Longest match is used,
 * and a word is looked up in the keyword table after it is fully read.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <sys/stat.h>
#include "../common/citu.h"

/* reserved words: keywords + the restricted set of data types */
static const Sym RESERVED[] = {
    T_JABTAK, T_AGAR, T_MAGAR, T_NIKAL, T_WAPIS, T_DHANCHA, T_KHALI,
    T_SHURO, T_KHATAM, T_MEINDALO,
    T_INT16, T_INT32, T_UINT16, T_UINT32, T_FLOAT, T_CHAR
};
#define NUM_RESERVED ((int)(sizeof(RESERVED) / sizeof(RESERVED[0])))

/* ---- token list (dynamic array) ---- */
static Token *toks;
static int    ntoks, cap;
static int    nerrors;

static void add_token(Sym s, const char *lex, int len, int line, int col)
{
    if (ntoks == cap) {
        cap = cap ? cap * 2 : 256;
        toks = realloc(toks, (size_t)cap * sizeof(Token));
    }
    Token *t = &toks[ntoks++];
    t->sym = s;
    if (len >= MAX_LEXEME) len = MAX_LEXEME - 1;
    memcpy(t->lex, lex, (size_t)len);
    t->lex[len] = '\0';
    t->line = line;
    t->col  = col;
}

static const char *g_src;      /* whole source, for showing the line of an error */

/* print source line 'line' and a caret under column 'col' */
static void show_line(int line, int col)
{
    const char *p = g_src;
    for (int l = 1; l < line && *p; p++) if (*p == '\n') l++;
    int n = (int)strcspn(p, "\r\n");
    fprintf(stderr, "    %.*s\n    ", n, p);
    for (int i = 1; i < col; i++) fputc(p[i - 1] == '\t' ? '\t' : ' ', stderr);
    fputs("^\n", stderr);
}

/* errors are kept in the stream as ERROR tokens (sym = NUM_T) */
static void lex_error(const char *msg, const char *lex, int len, int line, int col)
{
    fprintf(stderr, "Lexical error (line %d, col %d): %s '%.*s'\n", line, col, msg, len, lex);
    show_line(line, col);
    add_token(NUM_T, lex, len, line, col);
    nerrors++;
}

static void tokenize(const char *src)
{
    int line = 1;
    const char *p = src, *line_start = src;
    g_src = src;

    while (*p) {
        int col = (int)(p - line_start) + 1;

        if (*p == '\n') { line++; p++; line_start = p; continue; }
        if (isspace((unsigned char)*p)) { p++; continue; }

        /* comment: // to end of line */
        if (p[0] == '/' && p[1] == '/') { while (*p && *p != '\n') p++; continue; }

        /* block comment, slash-star ... star-slash (may span lines; an
           unclosed one is an error at the position where it opens) */
        if (p[0] == '/' && p[1] == '*') {
            const char *open = p;
            int oline = line, ocol = col;
            p += 2;
            while (*p && !(p[0] == '*' && p[1] == '/')) {
                if (*p == '\n') { line++; line_start = p + 1; }
                p++;
            }
            if (*p) p += 2;
            else lex_error("unterminated /* comment", open, 2, oline, ocol);
            continue;
        }

        const char *start = p;

        /* identifier or reserved word */
        if (isalpha((unsigned char)*p) || *p == '_') {
            while (isalnum((unsigned char)*p) || *p == '_') p++;
            int len = (int)(p - start);
            if (len > MAX_IDENT) { lex_error("identifier longer than 31 characters", start, len, line, col); continue; }
            Sym s = T_ID;
            for (int k = 0; k < NUM_RESERVED; k++) {
                const char *w = SYM_NAME[RESERVED[k]];
                if ((int)strlen(w) == len && strncmp(w, start, (size_t)len) == 0) { s = RESERVED[k]; break; }
            }
            add_token(s, start, len, line, col);
            continue;
        }

        /* number: digits ( . digits )? */
        if (isdigit((unsigned char)*p)) {
            int bad = 0;
            while (isdigit((unsigned char)*p)) p++;
            if (*p == '.' && isdigit((unsigned char)p[1])) {
                p++;
                while (isdigit((unsigned char)*p)) p++;
            }
            if (isalpha((unsigned char)*p) || *p == '_') {          /* e.g. 9abc */
                while (isalnum((unsigned char)*p) || *p == '_') p++;
                bad = 1;
            }
            if (bad) lex_error("malformed number", start, (int)(p - start), line, col);
            else     add_token(T_NUM, start, (int)(p - start), line, col);
            continue;
        }

        /* single-character operators and punctuation */
        Sym s = NUM_T;
        switch (*p) {
        case '(': s = T_LP;    break;  case ')': s = T_RP;    break;
        case '[': s = T_LB;    break;  case ']': s = T_RB;    break;
        case ';': s = T_SEMI;  break;  case ',': s = T_COMMA; break;
        case '.': s = T_DOT;   break;
        case '+': s = T_PLUS;  break;  case '-': s = T_MINUS; break;
        case '<': s = T_LT;    break;  case '>': s = T_GT;    break;
        case '=': s = T_EQ;    break;      /* comparison only; assignment is meindalo */
        }
        p++;
        if (s != NUM_T) { add_token(s, start, 1, line, col); continue; }

        unsigned char c = (unsigned char)*start;
        if (c >= 0x80) {
            /* non-ASCII (e.g. an Urdu letter in UTF-8): one error for the whole
               multi-byte character, not one per byte */
            while (((unsigned char)*p & 0xC0) == 0x80) p++;
            lex_error("non-ASCII character (Citu source must be plain ASCII)", start, (int)(p - start), line, col);
        } else if (c < 0x20 || c == 0x7F) {
            /* invisible control character: name it by its code */
            char shown[16];
            snprintf(shown, sizeof shown, "\\x%02X", c);
            lex_error("invisible control character", shown, (int)strlen(shown), line, col);
        } else
            lex_error("unexpected character", start, 1, line, col);
    }
}

static int write_tokens(const char *path, const char *src_path)
{
    FILE *o = fopen(path, "w");
    if (!o) { perror(path); return 0; }
    fprintf(o, "# CITU-TOKENS v1 source=%s\n", src_path);
    fprintf(o, "# LINE\tCOL\tTOKEN\tLEXEME\n");
    for (int i = 0; i < ntoks; i++)
        fprintf(o, "%d\t%d\t%s\t%s\n", toks[i].line, toks[i].col,
                toks[i].sym == NUM_T ? "ERROR" : SYM_NAME[toks[i].sym], toks[i].lex);
    fprintf(o, "# END tokens=%d errors=%d\n", ntoks, nerrors);
    fclose(o);
    return 1;
}

int main(int argc, char **argv)
{
    if (argc < 2) { fprintf(stderr, "usage: %s <source.citu> [outdir]\n", argv[0]); return 2; }
    const char *src_path = argv[1];
    const char *outdir   = argc > 2 ? argv[2] : "out";

    FILE *in = fopen(src_path, "rb");
    if (!in) { perror(src_path); return 1; }
    fseek(in, 0, SEEK_END);
    long size = ftell(in);
    rewind(in);
    char *src = malloc((size_t)size + 1);
    size_t n = fread(src, 1, (size_t)size, in);
    src[n] = '\0';
    fclose(in);

    tokenize(src);
    free(src);

    mkdir(outdir, 0755);
    char stem[256], tok_path[600];
    path_stem(src_path, stem, sizeof stem);
    snprintf(tok_path, sizeof tok_path, "%s/%s.tok", outdir, stem);
    if (!write_tokens(tok_path, src_path)) return 1;

    printf("[lexer] %s -> %s (%d tokens, %d errors)\n", src_path, tok_path, ntoks, nerrors);
    free(toks);
    if (nerrors) { fprintf(stderr, "[lexer] stopping: fix lexical errors first\n"); return 1; }

    return run_next_module(argv[0], "parser", tok_path);
}
