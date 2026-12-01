"""Check the documentation against the interpreter (run by `make test-docs`).

- In README.md and the manual, a form followed by `; => value` must have that
  value. A block that has such a form runs as a whole, in a fresh interpreter
  with the library modules imported.
- The manual's C example must compile, run, and print what the manual says.
- Every public name must have an index entry in the manual, and every index
  entry must name something that exists.
"""
import pathlib
import re
import subprocess
import sys
import tempfile

TAU = sys.argv[1]
MANUAL = pathlib.Path("docs/tau-lisp.texi").read_text()
MODULES = "seq set math string io regex random time test json csv".split()
# The other definitions in these two modules are helpers.
CODECS = {"json": {"parse", "encode"}, "csv": {"parse", "parse-maps"}}
problems = []


def untexinfo(text):
    return re.sub(r"@([@{}])", r"\1", text)


def forms(block):
    """(source, expected value or None) for each top-level form in block."""
    start, depth, i = None, 0, 0
    while i < len(block):
        token = re.compile(r'"(?:\\.|[^"\\])*"|;[^\n]*|[()\[\]{}]|\s+|[^\s()\[\]{}";]+').match(block, i)
        text, i = token.group(), token.end()
        if text.isspace() or text[0] == ";":
            continue
        start = token.start() if start is None else start
        depth += (text in "([{") - (text in ")]}")
        if depth == 0 and not re.fullmatch(r"[#'`,@]+", text):
            expected = re.compile(r"[ \t]*; => ([^\n]+)").match(block, i)
            yield block[start:i], expected and expected.group(1)
            start = None
    assert start is None, "unbalanced example:\n" + block


def check_examples():
    readme = pathlib.Path("README.md").read_text()
    blocks = re.findall(r"```lisp\n(.*?)```", readme, re.S)
    blocks += map(untexinfo, re.findall(r"@example\n(.*?)@end example", MANUAL, re.S))
    count = 0
    for block in (b for b in blocks if "; => " in b):
        pairs = list(forms(block))
        marked = [pair for pair in pairs if pair[1]]
        count += len(marked)
        if len(marked) != block.count("; => "):
            problems.append("a result does not directly follow a form:\n" + block)
        program = ["(import " + " ".join(MODULES) + ")"]
        for source, expected in pairs:
            if expected:
                # Values that cannot be read back, such as functions, do not belong here.
                program.append("(let ((got %s) (want '%s)) (core/print (if (core/= got want) :ok "
                               "[:got got :want want])))" % (source, expected))
            else:
                program.append(source)
        with tempfile.NamedTemporaryFile("w", suffix=".tl") as script:
            script.write("\n".join(program))
            script.flush()
            run = subprocess.run([TAU, script.name], capture_output=True, text=True, timeout=30)
        output = run.stdout + run.stderr
        if run.returncode or "[:got" in output or output.count(":ok\n") < len(marked):
            problems.append("example:\n" + block + output)
    return count


def check_c_example():
    source, expected = re.search(
        r"@c test-docs: C example\n@example\n(.*?)@end example.*?"
        r"@c test-docs: C output\n@example\n(.*?)@end example", MANUAL, re.S).groups()
    with tempfile.TemporaryDirectory() as directory:
        path = pathlib.Path(directory, "host.c")
        path.write_text(untexinfo(source))
        host = str(path.with_suffix(""))
        subprocess.run(["cc", "-std=c11", "-Wall", "-Wextra", "-Werror", "-Isrc", "-o", host, str(path),
                        "build/libtau.a", "-lgc", "-lgmp", "-lm"], check=True)
        output = subprocess.run([host], capture_output=True, text=True, timeout=30).stdout
    if output != expected:
        problems.append("C example printed:\n" + output)


def check_index():
    defined = r"^\((?:def|defun|defun-mem|defmacro) ([^\s%()][^\s()]*)"
    names = set()
    for module in MODULES:
        source = pathlib.Path("lib", module + ".tl").read_text()
        public = CODECS.get(module) or re.findall(defined, source, re.M)
        names |= {module + "/" + name for name in public}
    names |= {n for n in re.findall(defined, pathlib.Path("lib/core.tl").read_text(), re.M)
              if not n.startswith("core/")}
    for path in pathlib.Path("src").glob("*.c"):
        source = path.read_text()
        names |= set(re.findall(r'defprim\("([^%"][^"]*)"', source))
        names |= set(re.findall(r'intern\("([^%:"][^"]*)"\)->sym\.gval', source))
        names |= set(re.findall(r'\{"([^"]+)", F_', source))
    indexed = set(map(untexinfo, re.findall(r"^@findex (.+)$", MANUAL, re.M)))
    for label, difference in (("not in the index", names - indexed),
                              ("indexed but not defined", indexed - names)):
        if difference:
            problems.append(label + ": " + " ".join(sorted(difference)))
    return len(names)


examples = check_examples()
check_c_example()
indexed = check_index()
if problems:
    sys.exit("\n\n".join(problems))
print("documentation: %d results, %d names and the C example checked" % (examples, indexed))
