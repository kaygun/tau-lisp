CFLAGS ?= -std=c11 -D_GNU_SOURCE -O2 -Wall -Wextra
LDLIBS = -lgc -lm
SRCS = $(wildcard src/*.c)
OBJS = $(SRCS:src/%.c=build/%.o)

tau: $(OBJS)
	$(CC) $(CFLAGS) -o $@ $(OBJS) $(LDLIBS)

build/%.o: src/%.c src/tau.h | build
	$(CC) $(CFLAGS) -Ibuild -c -o $@ $<

# lib/core.tl is compiled in as a string literal
build/main.o: build/core.inc
build/core.inc: lib/core.tl | build
	sed 's/\\/\\\\/g; s/"/\\"/g; s/^/"/; s/$$/\\n"/' $< > $@

build:
	mkdir -p build

test: tau
	./tau tests/test.tl > tests/out.txt 2>&1; diff -u tests/expected.txt tests/out.txt && echo PASS

bench: tau
	bash -c "time ./tau bench/bench.tl"

clean:
	rm -rf tau build tests/out.txt

.PHONY: test bench clean
