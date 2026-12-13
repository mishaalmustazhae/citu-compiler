#!/bin/sh
# Regression tests for every phase built so far.
#   tests/lexer/X.citu     -> compares the token rows of X.tok
#   tests/parser/X.citu    -> compares ACCEPTED, or the syntax error lines
#   tests/semantic/X.citu  -> compares the diagnostics written into X.sym
#   tests/opt1/X.citu and examples/ex*.citu -> compares the quads of X.otac
#   tests/link/expected/X.err               -> linker errors for bad object lists
#   tests/opt2/X.asm                         -> compares the lines of X.oasm
#   tests/run/X.citu and examples/ex*.citu  -> runs the compiled program and
#                                              compares its exit code
# Usage: ./tests/run_tests.sh [--update]   (--update rewrites expected files:
#        check every changed file by hand before committing it)
cd "$(dirname "$0")/.." || exit 1
out=$(mktemp -d)
pass=0; fail=0
UPDATE=$1

check() {   # check <suite> <name> <got-file>
    exp=tests/$1/expected/$2.${3##*.}
    if [ "$UPDATE" = "--update" ]; then cp "$3" "$exp"; return; fi
    if diff -u "$exp" "$3" > "$out/diff"; then
        echo "ok   $1/$2"; pass=$((pass + 1))
    else
        echo "FAIL $1/$2"; cat "$out/diff"; fail=$((fail + 1))
    fi
}

run() {     # run the whole pipeline from the lexer, keep stderr
    rm -rf "$out/w"; mkdir -p "$out/w"
    ./bin/lexer "$1" "$out/w" > "$out/w/stdout" 2> "$out/w/stderr"
}

for src in tests/lexer/*.citu; do
    n=$(basename "$src" .citu); run "$src"
    grep -v '^#' "$out/w/$n.tok" > "$out/$n.tok"
    check lexer "$n" "$out/$n.tok"
done

for src in tests/parser/*.citu; do
    n=$(basename "$src" .citu); run "$src"
    if [ -f "$out/w/$n.tree" ]; then echo ACCEPTED > "$out/$n.result"
    else grep 'Syntax error' "$out/w/stderr" > "$out/$n.result"; fi
    check parser "$n" "$out/$n.result"
done

for src in tests/semantic/*.citu; do
    n=$(basename "$src" .citu); run "$src"
    grep -E '^# [0-9]+:[0-9]+: (error|warning):' "$out/w/$n.sym" > "$out/$n.diag"
    check semantic "$n" "$out/$n.diag"
done

for src in tests/opt1/*.citu examples/ex*.citu; do
    n=$(basename "$src" .citu); run "$src"
    if [ ! -f "$out/w/$n.otac" ]; then echo "FAIL opt1/$n: no .otac"; fail=$((fail + 1)); continue; fi
    grep -v '^#' "$out/w/$n.otac" > "$out/$n.otac"
    check opt1 "$n" "$out/$n.otac"
done

# opt2: hand-written assembly straight into bin/opt2; compare the .oasm lines
for src in tests/opt2/*.asm; do
    n=$(basename "$src" .asm)
    mkdir -p "$out/o2"; cp "$src" "$out/o2/$n.asm"
    ./bin/opt2 "$out/o2/$n.asm" > /dev/null 2>&1
    grep -v '^;' "$out/o2/$n.oasm" > "$out/$n.oasm"
    check opt2 "$n" "$out/$n.oasm"
done

# link: the linker must reject a bad set of objects, naming the problem.
# The objects come from compiling examples/ex1_sum through the pipeline.
run examples/ex1_sum.citu
o="$out/w/ex1_sum.o"
printf 'OBJ\truntime/citurt.o\truntime\n' > "$out/missing_main.objs"                  # no program: f_main undefined
printf 'OBJ\t%s\tprogram\nOBJ\t%s\tprogram\nOBJ\truntime/citurt.o\truntime\n' "$o" "$o" > "$out/duplicate.objs"
printf 'OBJ\t%s/w/nothere.o\tprogram\n' "$out" > "$out/missing_file.objs"
for n in missing_main duplicate missing_file; do
    ./bin/link "$out/$n.objs" 2> "$out/$n.err" > /dev/null
    check link "$n" "$out/$n.err"
done

# run: compile through the pipeline to prog.o, link it with the Citu runtime, run it and
# compare the exit code (main's return value, mod 256) with expected/<name>.exit
for src in tests/run/*.citu examples/ex*.citu; do
    n=$(basename "$src" .citu); run "$src"
    if [ ! -f "$out/w/$n.o" ]; then echo "FAIL run/$n: the pipeline made no .o"; cat "$out/w/stderr"; fail=$((fail + 1)); continue; fi
    if ! ld runtime/citurt.o "$out/w/$n.o" -o "$out/w/$n.exe"; then   # the pipeline's own object
        echo "FAIL run/$n: link failed"; fail=$((fail + 1)); continue
    fi
    "$out/w/$n.exe"; echo $? > "$out/$n.exit"
    if [ -f "tests/run/expected/$n.exit" ] || [ "$UPDATE" = "--update" ]; then check run "$n" "$out/$n.exit"; fi
done

rm -rf "$out"
[ "$UPDATE" = "--update" ] && { echo "expected files updated"; exit 0; }
echo "$pass passed, $fail failed"
[ "$fail" -eq 0 ]
