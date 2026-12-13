/*
 * link.c - Module 9: linker
 *
 * Usage:   link <prog.objs>
 * Reads:   prog.objs    object manifest written by assemble
 *                       (OBJ <path> <role> rows: the program and the runtime)
 *
 * Before anything is linked, every object's symbols are read (with nm) into
 * one global symbol table, and the linker checks that
 *   - every symbol some object uses is defined by some object, and
 *   - no global symbol is defined by two objects.
 * Either problem is reported by name and stops the build.
 *
 * Then the objects are linked with the system linker (ld) into the
 * executable <dir>/<stem>, and <dir>/<stem>.map records where each program
 * symbol ended up (CITU-MAP format). This is the last module.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <sys/wait.h>
#include "../common/citu.h"

/* ======================= 1. OBJECT MANIFEST ======================= */

typedef struct { char path[600]; char role[16]; } Obj;
static Obj objs[32];
static int nobjs;

static const char *base(const char *path)
{
    const char *b = strrchr(path, '/');
    return b ? b + 1 : path;
}

static int read_objs(const char *path)
{
    FILE *in = fopen(path, "r");
    if (!in) { perror(path); return 0; }
    char buf[1024];
    while (fgets(buf, sizeof buf, in)) {
        if (buf[0] == '#' || buf[0] == '\n') continue;
        buf[strcspn(buf, "\r\n")] = '\0';
        char *f[4]; int n = 0;
        for (char *p = strtok(buf, "\t"); p && n < 4; p = strtok(NULL, "\t")) f[n++] = p;
        if (n != 3 || strcmp(f[0], "OBJ")) { fprintf(stderr, "%s: malformed line\n", path); fclose(in); return 0; }
        if (nobjs == 32) { fprintf(stderr, "%s: too many objects\n", path); fclose(in); return 0; }
        snprintf(objs[nobjs].path, sizeof objs[nobjs].path, "%s", f[1]);
        snprintf(objs[nobjs].role, sizeof objs[nobjs].role, "%s", f[2]);
        nobjs++;
    }
    fclose(in);
    return 1;
}

/* ======================= 2. GLOBAL SYMBOL TABLE ======================= */

/* program-local data symbols (g_<name> globals of the Citu program) and the
   object they live in, for the link map */
typedef struct { char name[128]; int obj; } LocalSym;
static LocalSym locs[1024];
static int nlocs;

typedef struct {
    char name[128];
    int  defined_in;          /* object index, or -1 if only referenced  */
    int  defs;                /* how many objects define it              */
    int  used_by;             /* an object that references it, or -1     */
    char type;                /* nm type letter of the definition (T, B) */
} GSym;

static GSym gs[1024];
static int  ngs;

static GSym *gsym(const char *name)
{
    for (int i = 0; i < ngs; i++) if (!strcmp(gs[i].name, name)) return &gs[i];
    if (ngs == 1024) return NULL;
    GSym *s = &gs[ngs++];
    snprintf(s->name, sizeof s->name, "%.127s", name);
    s->defined_in = -1; s->defs = 0; s->used_by = -1; s->type = '?';
    return s;
}

/* read one object's symbols: "ADDR T name" (defined) or "  U name" (used).
   Only global symbols (upper-case letters) take part in linking; local ones
   such as the .L labels stay inside their object. */
static int scan_object(int k)
{
    if (strchr(objs[k].path, '\'')) { fprintf(stderr, "[link] unsupported character in path %s\n", objs[k].path); return 0; }
    char cmd[800];
    snprintf(cmd, sizeof cmd, "nm '%s'", objs[k].path);
    FILE *p = popen(cmd, "r");
    if (!p) { perror("nm"); return 0; }
    char line[512];
    while (fgets(line, sizeof line, p)) {
        char a[64], b[64], c[256];
        int n = sscanf(line, "%63s %63s %255s", a, b, c);
        char type; const char *name;
        if (n == 2) { type = a[0]; name = b; }          /* "U name"       */
        else if (n == 3) { type = b[0]; name = c; }     /* "addr T name"  */
        else continue;
        if (type < 'A' || type > 'Z') {                 /* local symbol   */
            if (!strncmp(name, "g_", 2) && nlocs < 1024) {
                snprintf(locs[nlocs].name, sizeof locs[nlocs].name, "%.127s", name);
                locs[nlocs++].obj = k;
            }
            continue;
        }
        GSym *s = gsym(name);
        if (!s) { fprintf(stderr, "[link] too many symbols\n"); pclose(p); return 0; }
        if (type == 'U') { if (s->used_by < 0) s->used_by = k; }
        else { s->defs++; if (s->defined_in < 0) { s->defined_in = k; s->type = type; } }
    }
    return pclose(p) == 0;
}

/* ======================= 3. LINK AND MAP ======================= */

static int run(char *const argv[])
{
    pid_t pid = fork();
    if (pid < 0) { perror("fork"); return -1; }
    if (pid == 0) { execvp(argv[0], argv); perror(argv[0]); _exit(127); }
    int status;
    if (waitpid(pid, &status, 0) < 0) { perror("waitpid"); return -1; }
    return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

/* which object a symbol of the final executable came from */
static const char *origin(const char *name)
{
    for (int i = 0; i < ngs; i++)
        if (!strcmp(gs[i].name, name) && gs[i].defined_in >= 0) return base(objs[gs[i].defined_in].path);
    for (int i = 0; i < nlocs; i++)
        if (!strcmp(locs[i].name, name)) return base(objs[locs[i].obj].path);
    return "?";
}

static const char *section_of(char type)
{
    switch (type) {
    case 'T': case 't': return ".text";
    case 'B': case 'b': return ".bss";
    case 'D': case 'd': return ".data";
    default:            return "?";
    }
}

/* CITU-MAP: one row per _start / f_* / g_* symbol of the executable */
static int write_map(const char *exe, const char *map)
{
    if (strchr(exe, '\'')) return 0;
    char cmd[1100];
    snprintf(cmd, sizeof cmd, "nm -n '%s'", exe);
    FILE *p = popen(cmd, "r");
    if (!p) { perror("nm"); return 0; }
    FILE *o = fopen(map, "w");
    if (!o) { perror(map); pclose(p); return 0; }
    fprintf(o, "# CITU-MAP v1 output=%s\n", exe);
    fprintf(o, "# SYMBOL\tOBJECT\tSECTION\tADDRESS\n");
    char line[512];
    int n = 0;
    while (fgets(line, sizeof line, p)) {
        char addr[64], t[8], name[256];
        if (sscanf(line, "%63s %7s %255s", addr, t, name) != 3) continue;
        if (strcmp(name, "_start") && strncmp(name, "f_", 2) && strncmp(name, "g_", 2)) continue;
        if (strchr(name, '.')) continue;                   /* f_jama.L1 and other local labels */
        fprintf(o, "%s\t%s\t%s\t0x%s\n", name, origin(name), section_of(t[0]), addr);
        n++;
    }
    fprintf(o, "# END symbols=%d unresolved=0\n", n);
    fclose(o);
    pclose(p);
    return 1;
}

/* ======================= main ======================= */

int main(int argc, char **argv)
{
    if (argc < 2) { fprintf(stderr, "usage: %s <prog.objs>\n", argv[0]); return 2; }
    const char *manifest = argv[1];
    if (!read_objs(manifest)) return 1;

    for (int k = 0; k < nobjs; k++) {
        if (access(objs[k].path, R_OK) != 0) {
            fprintf(stderr, "[link] error: object %s (%s) does not exist\n", base(objs[k].path), objs[k].role);
            return 1;
        }
        if (!scan_object(k)) { fprintf(stderr, "[link] error: cannot read symbols of %s\n", base(objs[k].path)); return 1; }
    }

    int unresolved = 0, duplicate = 0;
    for (int i = 0; i < ngs; i++) {
        GSym *s = &gs[i];
        if (s->defs == 0) {
            fprintf(stderr, "[link] error: '%s' is used by %s but defined by no object\n",
                    s->name, base(objs[s->used_by].path));
            unresolved++;
        } else if (s->defs > 1) {
            fprintf(stderr, "[link] error: '%s' is defined by more than one object\n", s->name);
            duplicate++;
        }
    }
    if (unresolved || duplicate) {
        fprintf(stderr, "[link] stopping: %d unresolved, %d defined twice\n", unresolved, duplicate);
        return 1;
    }
    /* link: <dir>/<stem> from <dir>/<stem>.objs */
    char dir[512], stem[256], exe[800], map[800];
    path_dir(manifest, dir, sizeof dir);
    path_stem(manifest, stem, sizeof stem);
    snprintf(exe, sizeof exe, "%s/%s", dir, stem);
    snprintf(map, sizeof map, "%s/%s.map", dir, stem);

    char *args[40];
    int na = 0;
    args[na++] = "ld"; args[na++] = "-o"; args[na++] = exe;
    for (int k = 0; k < nobjs; k++) args[na++] = objs[k].path;
    args[na] = NULL;
    if (run(args) != 0) { fprintf(stderr, "[link] error: ld failed\n"); return 1; }
    if (!write_map(exe, map)) { fprintf(stderr, "[link] error: cannot write %s\n", map); return 1; }

    printf("[link] %s: %d objects, %d global symbols, 0 unresolved -> %s, %s\n", manifest, nobjs, ngs, exe, map);
    printf("[link] run it with:  ./%s; echo $?\n", exe);
    return 0;
}
