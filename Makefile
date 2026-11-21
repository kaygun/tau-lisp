CFLAGS ?= -std=c11 -D_GNU_SOURCE -O2 -Wall -Wextra
LDLIBS = -lgc -lgmp -lm
SRCS = $(wildcard src/*.c)
OBJS = $(SRCS:src/%.c=build/%.o)

tau: $(OBJS)
	$(CC) $(CFLAGS) -o $@ $(OBJS) $(LDLIBS)

build/%.o: src/%.c src/tau.h | build
	$(CC) $(CFLAGS) -Ibuild -c -o $@ $<

# lib/core.tl, and every other lib/*.tl as a built-in module, are compiled in
# as C string literals
CSTRING = sed 's/\\/\\\\/g; s/"/\\"/g; s/^/"/; s/$$/\\n"/'
MODULES = $(filter-out lib/core.tl,$(wildcard lib/*.tl))
build/main.o: build/core.inc build/stdlib.inc
build/core.inc: lib/core.tl | build
	$(CSTRING) $< > $@
build/stdlib.inc: $(MODULES) | build
	for f in $(MODULES); do printf '{"%s",\n' "$$(basename $$f .tl)"; $(CSTRING) $$f; printf '},\n'; done > $@

build:
	mkdir -p build

# Unit modules share the test registry; test.tl covers output and process boundaries.
test: tau
	./tau tests/unit.tl
	./tau tests/test.tl > tests/out.txt 2>&1; diff -u tests/expected.txt tests/out.txt && echo PASS

bench: tau
	./tau bench/bench.tl

clean:
	rm -rf tau build tests/out.txt

.PHONY: test bench clean
