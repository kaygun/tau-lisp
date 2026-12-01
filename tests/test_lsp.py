"""Exercise the installed command's protocol boundary using only Python stdlib."""
import json
import subprocess
import sys


def frame(body):
    return b"Content-Length: %d\r\n\r\n" % len(body) + body


def message(method, **fields):
    body = json.dumps({"jsonrpc": "2.0", "method": method, **fields}, ensure_ascii=False)
    return frame(body.encode("utf-8"))


def responses(data):
    while data:
        header, _, data = data.partition(b"\r\n\r\n")
        name, length = header.split(b": ")
        assert name == b"Content-Length", header
        size = int(length)
        body, data = data[:size], data[size:]
        assert len(body) == size
        response = json.loads(body)
        assert response["jsonrpc"] == "2.0"
        yield response


def run(data):
    return subprocess.run([sys.argv[1], "--lsp"], input=data, capture_output=True, timeout=10)


uri = "file:///tmp/τ.tl"
opened = {"uri": uri, "languageId": "tau-lisp", "version": 1, "text": "; τ\n]"}
result = run(b"".join([
    message("shutdown", id=0),
    message("initialize", id="init", params={"capabilities": {}}),
    message("initialized", params={}),
    frame(b"{"),
    message("textDocument/didOpen", params={"textDocument": opened}),
    message("textDocument/didChange", params={
        "textDocument": {"uri": uri, "version": 2},
        "contentChanges": [{"text": '(error "must never evaluate")'}],
    }),
    message("textDocument/didClose", params={"textDocument": {"uri": uri}}),
    message("textDocument/hover", id=7),
    message("shutdown", id=8),
    message("exit"),
]))
assert result.returncode == 0 and not result.stderr, result
early, init, malformed, opened, changed, closed, unsupported, shutdown = responses(result.stdout)
assert early["id"] == 0 and early["error"]["code"] == -32002
assert init["id"] == "init"
assert init["result"]["capabilities"]["textDocumentSync"] == {"openClose": True, "change": 1}
assert malformed["id"] is None and malformed["error"]["code"] == -32700
assert opened["method"] == "textDocument/publishDiagnostics"
assert opened["params"]["uri"] == uri and opened["params"]["version"] == 1
diagnostic, = opened["params"]["diagnostics"]
assert diagnostic["range"]["start"] == {"line": 1, "character": 0}
assert "unexpected" in diagnostic["message"]
assert changed["params"] == {"uri": uri, "version": 2, "diagnostics": []}
assert closed["params"] == {"uri": uri, "diagnostics": []}
assert unsupported["id"] == 7 and unsupported["error"]["code"] == -32601
assert shutdown["id"] == 8 and shutdown["result"] is None

early_exit = run(message("exit"))
assert early_exit.returncode == 1 and not early_exit.stdout, early_exit
truncated = run(b"Content-Length: 4\r\n\r\n{}")
assert truncated.returncode == 1 and not truncated.stdout, truncated
assert b"short read" in truncated.stderr, truncated
print("LSP protocol tests passed")
