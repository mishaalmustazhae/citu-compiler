CC      = gcc
CFLAGS  = -Wall -Wextra -std=c99 -D_POSIX_C_SOURCE=200809L -O2
BIN     = bin

all: $(BIN)/lexer $(BIN)/parser $(BIN)/semantic $(BIN)/icg $(BIN)/opt1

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

$(BIN):
	mkdir -p $(BIN)

# compile every example; the lexer triggers the parser on its own
examples: all
	@for f in examples/*.citu; do ./$(BIN)/lexer $$f examples/output; echo; done
	@for f in examples/errors/*.citu; do ./$(BIN)/lexer $$f examples/output/errors; echo; done; true

test: all
	./tests/run_tests.sh

clean:
	rm -rf $(BIN) out examples/output

.PHONY: all examples test clean
