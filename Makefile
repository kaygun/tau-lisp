CFLAGS ?= -std=c11 -D_GNU_SOURCE -O2 -Wall -Wextra
LDLIBS = -lgc -lgmp -lm
PREFIX ?= $(HOME)/local
# Everything but the REPL driver goes into the embeddable library.
LIB_SRCS = $(filter-out src/main.c,$(wildcard src/*.c))
LIB_OBJS = $(LIB_SRCS:src/%.c=build/%.o)

all: tau lib

tau: build/main.o build/libtau.a
	$(CC) $(CFLAGS) -o $@ $^ $(LDLIBS)

lib: build/libtau.a build/tau.pc

build/libtau.a: $(LIB_OBJS)
	$(AR) rcs $@ $^

build/tau.pc: tau.pc.in Makefile | build
	sed 's|@PREFIX@|$(PREFIX)|' $< > $@

build/%.o: src/%.c src/tau.h src/tau_embed.h | build
	$(CC) $(CFLAGS) -Ibuild -c -o $@ $<

# lib/core.tl, and every other lib/*.tl as a built-in module, are compiled in
# as C string literals
CSTRING = sed 's/\\/\\\\/g; s/"/\\"/g; s/^/"/; s/$$/\\n"/'
MODULES = $(filter-out lib/core.tl,$(wildcard lib/*.tl))
build/embed.o: build/core.inc build/stdlib.inc
build/core.inc: lib/core.tl | build
	$(CSTRING) $< > $@
build/stdlib.inc: $(MODULES) | build
	for f in $(MODULES); do printf '{"%s",\n' "$$(basename $$f .tl)"; $(CSTRING) $$f; printf '},\n'; done > $@

build:
	mkdir -p build

# libtau.a, tau_embed.h and a pkg-config file under $(PREFIX) (default ~/local)
install: lib
	install -d $(PREFIX)/lib/pkgconfig $(PREFIX)/include
	install -m 644 build/libtau.a $(PREFIX)/lib/
	install -m 644 src/tau_embed.h $(PREFIX)/include/
	install -m 644 build/tau.pc $(PREFIX)/lib/pkgconfig/

# Unit modules share the test registry; test.tl covers output and process boundaries.
test: tau build/embed_test
	./tau tests/unit.tl
	./tau tests/test.tl > tests/out.txt 2>&1; diff -u tests/expected.txt tests/out.txt && echo PASS
	build/embed_test

# a host program: only the public header, linked against the library
build/embed_test: tests/embed_test.c src/tau_embed.h build/libtau.a
	$(CC) $(CFLAGS) -Isrc -o $@ $< build/libtau.a $(LDLIBS)

bench: tau
	./tau bench/bench.tl

clean:
	rm -rf tau build tests/out.txt

.PHONY: all lib install test bench clean
