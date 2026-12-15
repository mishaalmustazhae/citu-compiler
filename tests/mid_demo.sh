#!/bin/sh
# Mid evaluation demo: runs phases 2-4 (lexer -> parser -> semantic -> ICG)
# on every example, then on the three programs that must be rejected.
# Run from the repository root:  make mid-demo
OUT=out-mid
BIN=bin-mid

line() { echo; echo "=================================================================="; echo "$1"; echo "=================================================================="; }

for f in examples/*.citu; do
    stem=$(basename "$f" .citu)
    line "VALID: $f"
    ./$BIN/lexer "$f" "$OUT"
    echo
    echo "Files written for $stem:"
    for ext in tok tree trace ptree sym atree tac ptac; do
        [ -f "$OUT/$stem.$ext" ] && echo "  $OUT/$stem.$ext"
    done
done

for f in examples/errors/*.citu; do
    line "MUST BE REJECTED: $f"
    ./$BIN/lexer "$f" "$OUT/errors"
done

echo
echo "Done. Open the files in $OUT/ (for example $OUT/ex1_sum.tac)."
exit 0
