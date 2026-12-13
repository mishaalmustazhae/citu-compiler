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
	@echo "make clean         remove bin/, out/ and examples/output/"

# compile every example; the lexer triggers the parser on its own
examples: all
	@for f in examples/*.citu; do ./$(BIN)/lexer $$f examples/output; echo; done
	@for f in examples/errors/*.citu; do ./$(BIN)/lexer $$f examples/output/errors; echo; done; true

test: all
	./tests/run_tests.sh

clean:
	rm -rf $(BIN) out examples/output runtime/citurt.o

.PHONY: all run help examples test clean
