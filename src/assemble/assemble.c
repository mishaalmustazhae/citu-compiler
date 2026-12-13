/*
 * assemble.c - Module 8: create executable, part 1 (assembling)
 *
 * Usage:   assemble <prog.oasm>        (a plain prog.asm works too)
 * Reads:   prog.oasm    optimized NASM assembly (written by opt2)
 * Writes:  prog.o       ELF64 relocatable object, made by running nasm
 *          prog.objs    manifest of every object the program needs:
 *                       prog.o and the Citu runtime (runtime/citurt.o)
 * Then:    triggers link with prog.objs.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <sys/wait.h>
#include "../common/citu.h"

/* run a program with arguments (no shell, so file names need no quoting);
   returns its exit status, or -1 if it could not be started */
static int run(char *const argv[])
{
    pid_t pid = fork();
    if (pid < 0) { perror("fork"); return -1; }
    if (pid == 0) {
        execvp(argv[0], argv);
        perror(argv[0]);
        _exit(127);
    }
    int status;
    if (waitpid(pid, &status, 0) < 0) { perror("waitpid"); return -1; }
    return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

int main(int argc, char **argv)
{
    if (argc < 2) { fprintf(stderr, "usage: %s <prog.oasm>\n", argv[0]); return 2; }
    const char *in = argv[1];
    char dir[512], stem[256], p_obj[800], p_objs[800], bindir[512], rt[800];
    path_dir(in, dir, sizeof dir);
    path_stem(in, stem, sizeof stem);
    snprintf(p_obj,  sizeof p_obj,  "%s/%s.o", dir, stem);
    snprintf(p_objs, sizeof p_objs, "%s/%s.objs", dir, stem);

    /* 1. assemble the program */
    char *nasm[] = { "nasm", "-f", "elf64", "-o", p_obj, (char *)in, NULL };
    int rc = run(nasm);
    if (rc != 0) {
        fprintf(stderr, "[assemble] nasm failed on %s (status %d); see the messages above\n", in, rc);
        return 1;
    }

    /* 2. the runtime object lives next to bin/: <bin>/../runtime/citurt.o */
    path_dir(argv[0], bindir, sizeof bindir);
    snprintf(rt, sizeof rt, "%s/../runtime/citurt.o", bindir);
    if (access(rt, R_OK) != 0) {
        fprintf(stderr, "[assemble] runtime object %s not found (run make first)\n", rt);
        return 1;
    }

    /* 3. the object manifest */
    FILE *o = fopen(p_objs, "w");
    if (!o) { perror(p_objs); return 1; }
    fprintf(o, "# CITU-OBJS v1 input=%s\n", in);
    fprintf(o, "# OBJ\tPATH\tROLE\n");
    fprintf(o, "OBJ\t%s\tprogram\n", p_obj);
    fprintf(o, "OBJ\t%s\truntime\n", rt);
    fprintf(o, "# END objects=2\n");
    fclose(o);

    printf("[assemble] %s -> %s, %s (program + runtime)\n", in, p_obj, p_objs);
    fflush(stdout);
    return run_next_module(argv[0], "link", p_objs);
}
