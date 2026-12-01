CFLAGS ?= -std=c11 -D_GNU_SOURCE -O2 -Wall -Wextra
LIB_CFLAGS = $(CFLAGS) -fPIC -fvisibility=hidden
LDLIBS = -lgc -lgmp -lm
PREFIX ?= $(HOME)/local
DESTDIR ?=
bindir = $(DESTDIR)$(PREFIX)/bin
libdir = $(DESTDIR)$(PREFIX)/lib
includedir = $(DESTDIR)$(PREFIX)/include
pkgconfigdir = $(libdir)/pkgconfig
infodir = $(DESTDIR)$(PREFIX)/share/info
mandir = $(DESTDIR)$(PREFIX)/share/man/man1

SOVERSION = 0
VERSION = 0.1.0
SHLIB = build/libtau.so
SHLIB_SONAME = libtau.so.$(SOVERSION)
SHLIB_REAL = build/libtau.so.$(VERSION)

# Everything but the REPL driver goes into the embeddable library.
LIB_SRCS = $(filter-out src/main.c,$(wildcard src/*.c))
LIB_OBJS = $(LIB_SRCS:src/%.c=build/%.o)

all: tau lib

tau: build/main.o build/libtau.a
	$(CC) $(CFLAGS) -o $@ $^ $(LDLIBS)

lib: build/libtau.a $(SHLIB) build/tau.pc

# One relocatable object whose hidden (internal) symbols are made local, so a
# host linking libtau.a statically sees only the public tau_* names.
build/libtau.o: $(LIB_OBJS)
	$(LD) -r -o $@ $^
	objcopy --localize-hidden $@

build/libtau.a: build/libtau.o
	rm -f $@
	$(AR) rcs $@ $<

$(SHLIB_REAL): $(LIB_OBJS)
	$(CC) -shared -Wl,-soname,$(SHLIB_SONAME) -o $@ $^ $(LDLIBS)

$(SHLIB): $(SHLIB_REAL)
	ln -sf libtau.so.$(VERSION) build/$(SHLIB_SONAME)
	ln -sf $(SHLIB_SONAME) $@

build/tau.pc: tau.pc.in Makefile | build
	sed -e 's|@PREFIX@|$(PREFIX)|' -e 's|@VERSION@|$(VERSION)|' $< > $@

build/tau-lisp.info: docs/tau-lisp.texi | build
	makeinfo -o $@ $<

build/main.o: src/main.c src/tau.h | build
	$(CC) $(CFLAGS) -c -o $@ $<

build/%.o: src/%.c src/tau_internal.h src/tau.h | build
	$(CC) $(LIB_CFLAGS) -Ibuild -c -o $@ $<

# lib/core.tl, and every other lib/*.tl as a built-in module, are compiled in
# as C string literals
CSTRING = sed 's/\\/\\\\/g; s/"/\\"/g; s/^/"/; s/$$/\\n"/'
MODULES = $(filter-out lib/core.tl,$(wildcard lib/*.tl))
build/embed.o: build/core.inc
build/module.o: build/stdlib.inc
build/core.inc: lib/core.tl Makefile | build
	$(CSTRING) $< > $@
# The directory timestamp also changes when a module is added or removed.
build/stdlib.inc: $(MODULES) $(CURDIR)/lib Makefile | build
	for f in $(MODULES); do printf '{"%s",\n' "$$(basename $$f .tl)"; $(CSTRING) $$f; printf '},\n'; done > $@

build:
	mkdir -p build

# REPL, static & shared libraries, public header and pkg-config file under $(PREFIX)
install: tau lib build/tau-lisp.info
	install -d $(bindir) $(libdir) $(includedir) $(pkgconfigdir) $(infodir) $(mandir)
	install -m 755 tau $(bindir)/tau
	install -m 644 build/libtau.a $(libdir)/
	install -m 755 $(SHLIB_REAL) $(libdir)/
	ln -sf libtau.so.$(VERSION) $(libdir)/$(SHLIB_SONAME)
	ln -sf $(SHLIB_SONAME) $(libdir)/libtau.so
	install -m 644 src/tau.h $(includedir)/
	install -m 644 build/tau.pc $(pkgconfigdir)/
	install -m 644 build/tau-lisp.info $(infodir)/
	install -m 644 docs/tau.1 $(mandir)/

uninstall:
	rm -f $(bindir)/tau $(libdir)/libtau.a $(libdir)/libtau.so $(libdir)/$(SHLIB_SONAME) $(libdir)/libtau.so.$(VERSION) \
	      $(includedir)/tau.h $(pkgconfigdir)/tau.pc $(infodir)/tau-lisp.info $(mandir)/tau.1

# Unit modules share the test registry; test.tl covers output and process boundaries.
test: tau lib build/embed_test build/embed_test_shared
	./tau tests/unit.tl
	./tau tests/test.tl > tests/out.txt 2>&1; diff -u tests/expected.txt tests/out.txt && echo PASS
	build/embed_test
	LD_LIBRARY_PATH=build build/embed_test_shared

test-lsp: tau
	python3 tests/test_lsp.py ./tau

# Examples and index in README.md and the manual.
test-docs: tau build/libtau.a
	python3 tests/test_docs.py ./tau

# Host programs: only the public header, linked against the static or shared library.
build/embed_test build/embed_test_shared: tests/embed_test.c src/tau.h
	$(CC) $(CFLAGS) -Isrc -o $@ tests/embed_test.c $(filter build/%,$^) $(LDLIBS)
build/embed_test: build/libtau.a
build/embed_test_shared: $(SHLIB)

bench: tau
	./tau bench/bench.tl

clean:
	rm -rf tau build tests/out.txt

.PHONY: all lib install uninstall test test-lsp test-docs bench clean
