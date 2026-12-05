#!/bin/sh
# Regression tests for optimizer 1.
# Each tests/opt1/<name>.citu is run through the whole pipeline and its
# .otac is compared with tests/opt1/expected/<name>.otac (header and footer
# comment lines are ignored, only the quads are compared).
#   ./tests/run_tests.sh            run all tests
#   ./tests/run_tests.sh --update   rewrite the expected files (check them by hand!)
cd "$(dirname "$0")/.." || exit 1
out=$(mktemp -d)
pass=0; fail=0
for src in tests/opt1/*.citu examples/ex*.citu; do
    name=$(basename "$src" .citu)
    exp=tests/opt1/expected/$name.otac
    ./bin/lexer "$src" "$out" >/dev/null 2>&1
    if [ ! -f "$out/$name.otac" ]; then
        echo "FAIL $name: pipeline produced no .otac"; fail=$((fail + 1)); continue
    fi
    grep -v '^#' "$out/$name.otac" > "$out/$name.got"
    if [ "$1" = "--update" ]; then cp "$out/$name.got" "$exp"; echo "updated $exp"; continue; fi
    if diff -u "$exp" "$out/$name.got" > "$out/$name.diff"; then
        echo "ok   $name"; pass=$((pass + 1))
    else
        echo "FAIL $name"; cat "$out/$name.diff"; fail=$((fail + 1))
    fi
done
rm -rf "$out"
[ "$1" = "--update" ] && exit 0
echo "$pass passed, $fail failed"
[ "$fail" -eq 0 ]
