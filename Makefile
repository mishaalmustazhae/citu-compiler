CC      = gcc
CFLAGS  = -Wall -Wextra -std=c99 -D_POSIX_C_SOURCE=200809L -O2
BIN     = bin

all: $(BIN)/lexer $(BIN)/parser $(BIN)/semantic $(BIN)/icg $(BIN)/opt1 $(BIN)/codegen $(BIN)/opt2 $(BIN)/assemble $(BIN)/link runtime/citurt.o

$(BIN)/lexer: src/lexer/lexer.c src/common/citu.h | $(BIN)
	$(CC) $(CFLAGS) -o $@ $<

$(BIN)/parser: src/parser/parser.c src/common/citu.h | $(BIN)
	$(CC) $(CFLAGS) -o $@ $<

$(BIN)/semantic: src/semantic/semantic.c src/common/citu.h | $(BIN)
	$(CC) $(CFLAGS) -o $@ $<

$(BIN)/icg: src/icg/icg.c src/common/citu.h | $(BIN)
	$(CC) $(CFLAGS) -o $@ $<

$(BIN)/opt1: src/opt1/opt1.c src/common/citu.h | $(BIN)
	$(CC) $(CFLAGS) -o $@ $<

$(BIN)/codegen: src/codegen/codegen.c src/common/citu.h | $(BIN)
	$(CC) $(CFLAGS) -o $@ $<

$(BIN)/opt2: src/opt2/opt2.c src/common/citu.h | $(BIN)
	$(CC) $(CFLAGS) -o $@ $<

runtime/citurt.o: runtime/citurt.asm
	nasm -f elf64 -o $@ $<

$(BIN)/assemble: src/assemble/assemble.c src/common/citu.h | $(BIN)
	$(CC) $(CFLAGS) -o $@ $<

$(BIN)/link: src/link/link.c src/common/citu.h | $(BIN)
	$(CC) $(CFLAGS) -o $@ $<

$(BIN):
	mkdir -p $(BIN)

# compile one program through every built module:  make run FILE=prog.citu
FILE ?= examples/ex1_sum.citu
run: all
	./$(BIN)/lexer $(FILE) out
	@echo "outputs in out/; run the program with:  ./out/$(basename $(notdir $(FILE))); echo \$$?"

help:
	@echo "make               build every module into bin/"
	@echo "make run FILE=x    compile x.citu to the executable out/x"
	@echo "make examples      compile all examples into examples/output/"
	@echo "make test          run the regression tests"
	@echo "make mid           build only phases 2-4 (lexer, parser, semantic, ICG)"
	@echo "make mid-run FILE=x  run x.citu through phases 2-4 into out-mid/"
	@echo "make mid-demo      run all examples and error examples through phases 2-4"
	@echo "make clean         remove bin/, out/ and examples/output/"

# compile every example; the lexer triggers the parser on its own
examples: all
	@for f in examples/*.citu; do ./$(BIN)/lexer $$f examples/output; echo; done
	@for f in examples/errors/*.citu; do ./$(BIN)/lexer $$f examples/output/errors; echo; done; true

test: all
	./tests/run_tests.sh

# ---- mid evaluation: phases 2-4 only (lexer, parser, semantic, ICG) ----
# Builds just those four modules into bin-mid/, so the chain stops cleanly
# after the ICG writes .tac. Needs only gcc (no nasm or ld).
MID_BIN = bin-mid
MID_OUT = out-mid

mid:
	@$(MAKE) --no-print-directory BIN=$(MID_BIN) $(MID_BIN)/lexer $(MID_BIN)/parser $(MID_BIN)/semantic $(MID_BIN)/icg

# one program through phases 2-4:  make mid-run FILE=examples/ex2_marks.citu
mid-run: mid
	./$(MID_BIN)/lexer $(FILE) $(MID_OUT)
	@echo "outputs of phases 2-4 are in $(MID_OUT)/"

# every example and every error example, one after another
mid-demo: mid
	@./tests/mid_demo.sh

clean:
	rm -rf $(BIN) out examples/output runtime/citurt.o bin-mid out-mid

.PHONY: all run help examples test clean mid mid-run mid-demo
