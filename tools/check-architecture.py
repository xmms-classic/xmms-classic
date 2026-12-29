#!/usr/bin/env python3
"""Deterministic architecture guard for XMMS Classic first-party code.

Rules:
  self-ipc       In-process player and plugin code must not call xmms_remote_*
                 except for the documented narrow exceptions.
  gui-blocking   GUI process code must not hold the owner thread in a
                 synchronous sleep, condition wait, join, command or blocking
                 child-process wait.
  callback-context Cross-context dispatch must attach callbacks to its explicit
                 GMainContext instead of the default context. Context-owning
                 modules must not use g_idle_add/g_timeout_add default helpers.
  queue-capacity Named work, control, vis-frame and wire queues must keep
                 their explicit capacity constants and admission checks.

The exceptions file is tab-separated: rule, path, symbol, function, reason.
Symbol and function accept shell globs. Stale exception entries fail so the
exception list only shrinks. Exit codes: 0 clean, 1 violations, 2 usage/IO.
"""
import argparse
from fnmatch import fnmatchcase
import os
from pathlib import Path
import re
import sys

DEFAULT_EXCEPTIONS = Path(__file__).with_name("architecture-exceptions.tsv")
SOURCE_DIRS = {
    "xmms",
    "libxmms",
    "Input",
    "Output",
    "Effect",
    "General",
    "Visualization",
    "vis",
    "prefs",
    "wmxmms",
}
SELF_IPC_DIRS = {"xmms", "Input", "Output", "Effect", "General", "Visualization"}
GUI_DIRS = {"xmms", "General", "Visualization", "vis", "prefs", "wmxmms"}
SKIP_DIRS = {
    ".git",
    ".worktrees",
    "build",
    "_build",
    "dist",
    "graft",
    "intl",
    "third_party",
    "tests",
    "tools",
}
IDENT_CALL = re.compile(r"\b([A-Za-z_][A-Za-z0-9_]*)\s*\(")
BLOCKING_SYMBOLS = {
    "sleep",
    "usleep",
    "g_usleep",
    "xmms_usleep",
    "nanosleep",
    "g_cond_wait",
    "g_cond_wait_until",
    "pthread_cond_wait",
    "pthread_cond_timedwait",
    "g_spawn_sync",
    "g_spawn_command_line_sync",
    "g_subprocess_communicate",
    "g_subprocess_wait",
    "g_subprocess_wait_check",
    "pthread_join",
    "g_thread_join",
    "system",
    "popen",
}
DEFAULT_CONTEXT_HELPERS = {
    "g_idle_add",
    "g_idle_add_full",
    "g_timeout_add",
    "g_timeout_add_full",
}
CONTEXT_INVOKE = {"g_main_context_invoke", "g_main_context_invoke_full"}

QUEUE_CONTRACTS = [
    {
        "name": "work-pool",
        "files": ["libxmms/work.h", "libxmms/work.c"],
        "patterns": [
            (
                "libxmms/work.h",
                r"#\s*define\s+XMMS_WORK_MAX_QUEUED\s+[1-9][0-9]*\b",
                "define positive XMMS_WORK_MAX_QUEUED",
            ),
            (
                "libxmms/work.h",
                r"#\s*define\s+XMMS_WORK_MAX_ACTIVE\s+[1-9][0-9]*\b",
                "define positive XMMS_WORK_MAX_ACTIVE",
            ),
            (
                "libxmms/work.c",
                r"pool_queue\.length\s*>=\s*XMMS_WORK_MAX_QUEUED\b",
                "reject submit at XMMS_WORK_MAX_QUEUED",
            ),
            (
                "libxmms/work.c",
                r"pool_thread_count\s*<\s*XMMS_WORK_MAX_ACTIVE\b",
                "cap worker threads at XMMS_WORK_MAX_ACTIVE",
            ),
        ],
    },
    {
        "name": "control-reactor",
        "files": ["xmms/control_reactor.h", "xmms/control_reactor.c"],
        "patterns": [
            (
                "xmms/control_reactor.h",
                r"#\s*define\s+XMMS_CTRL_MAX_PENDING_CLIENTS\s+[1-9][0-9]*\b",
                "define positive XMMS_CTRL_MAX_PENDING_CLIENTS",
            ),
            (
                "xmms/control_reactor.c",
                r"clients->len\s*>=\s*XMMS_CTRL_MAX_PENDING_CLIENTS\b",
                "reject clients at XMMS_CTRL_MAX_PENDING_CLIENTS",
            ),
        ],
    },
    {
        "name": "control-outbox",
        "files": ["xmms/control_outbox.h", "xmms/control_outbox.c"],
        "patterns": [
            (
                "xmms/control_outbox.h",
                r"#\s*define\s+XMMS_CTRL_MAX_PENDING_BYTES\s+\([^)]*[1-9][0-9]*[^)]*\)",
                "define positive XMMS_CTRL_MAX_PENDING_BYTES",
            ),
            (
                "xmms/control_outbox.h",
                r"#\s*define\s+XMMS_CTRL_MAX_PENDING_TOTAL\s+\([^)]*[1-9][0-9]*[^)]*\)",
                "define positive XMMS_CTRL_MAX_PENDING_TOTAL",
            ),
            (
                "xmms/control_outbox.c",
                r"queued\s*\+\s*frame_len\s*>\s*outbox->max_pending\b",
                "reject a connection over max_pending",
            ),
            (
                "xmms/control_outbox.c",
                r"pending_bytes\s*\+\s*frame_len\s*>\s*outbox->max_total\b",
                "reject the outbox over max_total",
            ),
        ],
    },
    {
        "name": "vis-frame-ring",
        "files": ["xmms/vis_frame.h", "xmms/vis_frame.c"],
        "patterns": [
            (
                "xmms/vis_frame.h",
                r"#\s*define\s+VIS_FRAME_RING_CAPACITY\s+[1-9][0-9]*\b",
                "define positive VIS_FRAME_RING_CAPACITY",
            ),
            (
                "xmms/vis_frame.c",
                r"ring_count\s*==\s*VIS_FRAME_RING_CAPACITY\b",
                "evict the oldest vis frame at ring capacity",
            ),
        ],
    },
    {
        "name": "control-wire",
        "files": [
            "libxmms/ctrlproto.h",
            "libxmms/ctrlproto.c",
            "libxmms/ctrlproto_v2_session.c",
        ],
        "patterns": [
            (
                "libxmms/ctrlproto.h",
                r"#\s*define\s+XMMS_CTRL_MAX_PAYLOAD\s+\([^)]*[1-9][0-9]*[^)]*\)",
                "define positive XMMS_CTRL_MAX_PAYLOAD",
            ),
            (
                "libxmms/ctrlproto.h",
                r"#\s*define\s+XMMS_CTRL_V2_MAX_STASHED_EVENTS\s+[1-9][0-9]*u?\b",
                "define positive XMMS_CTRL_V2_MAX_STASHED_EVENTS",
            ),
            (
                "libxmms/ctrlproto.c",
                r"data_length\s*>\s*XMMS_CTRL_MAX_PAYLOAD\b",
                "reject wire payloads over XMMS_CTRL_MAX_PAYLOAD",
            ),
            (
                "libxmms/ctrlproto_v2_session.c",
                r"events\.length\s*>=\s*XMMS_CTRL_V2_MAX_STASHED_EVENTS\b",
                "evict old v2 events at XMMS_CTRL_V2_MAX_STASHED_EVENTS",
            ),
        ],
    },
]


def strip_c(text):
    """Replace comments and literals with spaces, preserving newlines."""
    out = []
    i = 0
    n = len(text)
    state = 0
    while i < n:
        c = text[i]
        nxt = text[i + 1] if i + 1 < n else ""
        if state == 0:
            if c == "/" and nxt == "*":
                out.extend((" ", " "))
                i += 2
                state = 1
            elif c == "/" and nxt == "/":
                out.extend((" ", " "))
                i += 2
                state = 2
            elif c == '"':
                out.append(" ")
                i += 1
                state = 3
            elif c == "'":
                out.append(" ")
                i += 1
                state = 4
            else:
                out.append(c)
                i += 1
        elif state == 1:
            if c == "*" and nxt == "/":
                out.extend((" ", " "))
                i += 2
                state = 0
            else:
                out.append("\n" if c == "\n" else " ")
                i += 1
        elif state == 2:
            if c == "\n":
                out.append("\n")
                state = 0
            else:
                out.append(" ")
            i += 1
        elif state in (3, 4):
            quote = '"' if state == 3 else "'"
            if c == "\\" and i + 1 < n:
                out.append(" ")
                out.append("\n" if nxt == "\n" else " ")
                i += 2
            elif c == quote:
                out.append(" ")
                i += 1
                state = 0
            else:
                out.append("\n" if c == "\n" else " ")
                i += 1
    return "".join(out)


DIRECTIVE = re.compile(
    r"^[ \t]*#[ \t]*(if|ifdef|ifndef|elif|else|endif)\b(.*)$"
)


def disabled_line(line):
    return re.sub(r"[^\n]", " ", line)


def strip_disabled(text):
    """Blank preprocessor regions disabled by #if 0, keeping newlines."""
    out = []
    stack = []
    for line in text.splitlines(keepends=True):
        match = DIRECTIVE.match(line)
        active = not any(entry["disabled"] for entry in stack)
        if match:
            kind = match.group(1)
            expr = match.group(2).strip()
            if kind in ("if", "ifdef", "ifndef"):
                is_zero = kind == "if" and re.fullmatch(
                    r"\(?\s*0\s*\)?", expr
                ) is not None
                stack.append(
                    {
                        "parent": not active,
                        "if0": is_zero,
                        "disabled": not active or is_zero,
                    }
                )
            elif kind == "elif":
                if stack:
                    entry = stack[-1]
                    is_zero = re.fullmatch(r"\(?\s*0\s*\)?", expr) is not None
                    entry["disabled"] = entry["parent"] or is_zero
            elif kind == "else":
                if stack:
                    entry = stack[-1]
                    entry["disabled"] = entry["parent"]
            elif kind == "endif":
                if stack:
                    stack.pop()
            out.append(line if active else disabled_line(line))
            continue
        enabled = not any(entry["disabled"] for entry in stack)
        out.append(line if enabled else disabled_line(line))
    return "".join(out)


def strip_source(text):
    return strip_disabled(strip_c(text))


def find_functions(stripped):
    """Return (name, start, end) spans for top-level C function bodies."""
    functions = []
    depth = 0
    top_start = 0
    body_start = None
    body_name = None
    for i, c in enumerate(stripped):
        if c == "{":
            if depth == 0:
                header = stripped[top_start:i]
                if ";" not in header and ")" in header:
                    before = header[:header.rfind(")")]
                    match = None
                    for candidate in IDENT_CALL.finditer(before):
                        name = candidate.group(1)
                        if name not in {
                            "if",
                            "for",
                            "while",
                            "switch",
                            "sizeof",
                            "return",
                        }:
                            match = candidate
                    if match:
                        body_name = match.group(1)
                        body_start = i
                depth = 1
            else:
                depth += 1
        elif c == "}":
            if depth > 0:
                depth -= 1
                if depth == 0:
                    if body_start is not None:
                        functions.append((body_name, body_start, i + 1))
                        body_start = None
                        body_name = None
                    top_start = i + 1
        elif c == ";" and depth == 0:
            top_start = i + 1
    return functions


def enclosing_function(functions, pos):
    for name, start, end in functions:
        if start <= pos < end:
            return name
    return "<global>"


def find_calls(stripped):
    """Yield (symbol, function, line, args) for every C call."""
    functions = find_functions(stripped)
    for match in IDENT_CALL.finditer(stripped):
        symbol = match.group(1)
        if symbol in {
            "if",
            "for",
            "while",
            "switch",
            "sizeof",
            "return",
        }:
            continue
        open_paren = match.end() - 1
        depth = 0
        end = len(stripped)
        for i in range(open_paren, len(stripped)):
            if stripped[i] == "(":
                depth += 1
            elif stripped[i] == ")":
                depth -= 1
                if depth == 0:
                    end = i
                    break
        args = stripped[open_paren + 1:end]
        line = stripped.count("\n", 0, match.start()) + 1
        yield symbol, enclosing_function(functions, match.start()), line, args


def split_args(args):
    parts = []
    depth = 0
    start = 0
    for i, c in enumerate(args):
        if c in "([{":
            depth += 1
        elif c in ")]}":
            depth -= 1
        elif c == "," and depth == 0:
            parts.append(args[start:i].strip())
            start = i + 1
    tail = args[start:].strip()
    if tail or parts:
        parts.append(tail)
    return parts


def load_exceptions(path):
    entries = []
    try:
        lines = Path(path).read_text(encoding="utf-8").splitlines()
    except FileNotFoundError:
        return entries
    except OSError as error:
        raise ValueError(f"cannot read exceptions {path}: {error}") from error
    for lineno, raw in enumerate(lines, 1):
        if not raw.strip() or raw.lstrip().startswith("#"):
            continue
        fields = raw.split("\t")
        if len(fields) != 5 or not all(fields):
            raise ValueError(f"{path}:{lineno}: expected five tab-separated fields")
        rule, rel, symbol, function, reason = fields
        entries.append(
            {
                "rule": rule,
                "path": rel,
                "symbol": symbol,
                "function": function,
                "reason": reason,
                "line": lineno,
                "used": False,
            }
        )
    return entries


def iter_sources(root):
    for dirpath, dirnames, filenames in os.walk(root):
        rel_dir = Path(dirpath).relative_to(root)
        if rel_dir.parts:
            if rel_dir.parts[0] not in SOURCE_DIRS:
                dirnames[:] = []
                continue
        dirnames[:] = [
            name
            for name in dirnames
            if name not in SKIP_DIRS and not name.startswith(".")
        ]
        for filename in sorted(filenames):
            if not filename.endswith((".c", ".h")):
                continue
            path = Path(dirpath) / filename
            rel = path.relative_to(root).as_posix()
            yield rel, path


def check_file(rel, text):
    top = rel.split("/", 1)[0]
    stripped = strip_source(text)
    violations = []
    for symbol, function, line, args in find_calls(stripped):
        if top in SELF_IPC_DIRS and symbol.startswith("xmms_remote_"):
            violations.append(
                (
                    "self-ipc",
                    rel,
                    function,
                    symbol,
                    line,
                    f"{rel}:{line}: self-ipc: {function}() calls {symbol}() "
                    "from in-process code",
                )
            )
        if top in GUI_DIRS and symbol in BLOCKING_SYMBOLS:
            violations.append(
                (
                    "gui-blocking",
                    rel,
                    function,
                    symbol,
                    line,
                    f"{rel}:{line}: gui-blocking: {function}() calls "
                    f"blocking {symbol}()",
                )
            )
        if top in GUI_DIRS and symbol == "waitpid":
            args_text = args
            if "WNOHANG" not in args_text:
                violations.append(
                    (
                        "gui-blocking",
                        rel,
                        function,
                        symbol,
                        line,
                        f"{rel}:{line}: gui-blocking: {function}() calls "
                        "blocking waitpid()",
                    )
                )
        if top in GUI_DIRS and symbol == "g_main_context_iteration":
            parts = split_args(args)
            if len(parts) >= 2 and parts[1] == "TRUE":
                violations.append(
                    (
                        "gui-blocking",
                        rel,
                        function,
                        symbol,
                        line,
                        f"{rel}:{line}: gui-blocking: {function}() runs a "
                        "blocking g_main_context_iteration(TRUE)",
                    )
                )
        if symbol in CONTEXT_INVOKE:
            parts = split_args(args)
            if parts and parts[0] == "NULL":
                violations.append(
                    (
                        "callback-context",
                        rel,
                        function,
                        symbol,
                        line,
                        f"{rel}:{line}: callback-context: {function}() calls "
                        f"{symbol}() with the default context",
                    )
                )
        if symbol == "g_source_attach":
            parts = split_args(args)
            if len(parts) >= 2 and parts[1] == "NULL":
                violations.append(
                    (
                        "callback-context",
                        rel,
                        function,
                        symbol,
                        line,
                        f"{rel}:{line}: callback-context: {function}() attaches "
                        "a source to the default context instead of an owner",
                    )
                )
        if symbol in DEFAULT_CONTEXT_HELPERS and re.search(
            r"\bGMainContext\b", stripped
        ):
            violations.append(
                (
                    "callback-context",
                    rel,
                    function,
                    symbol,
                    line,
                    f"{rel}:{line}: callback-context: {function}() uses "
                    f"default-context {symbol}() in a context-owning module",
                )
            )
    return violations


def check_queue_contracts(root):
    texts = {}
    for path in {
        entry
        for contract in QUEUE_CONTRACTS
        for entry in contract["files"]
    }:
        candidate = root / path
        if candidate.is_file():
            texts[path] = strip_source(
                candidate.read_text(encoding="utf-8", errors="replace")
            )
    violations = []
    for contract in QUEUE_CONTRACTS:
        if not any(path in texts for path in contract["files"]):
            continue
        for path, pattern, description in contract["patterns"]:
            text = texts.get(path)
            if text is None or not re.search(pattern, text):
                violations.append(
                    (
                        "queue-capacity",
                        path,
                        "<file>",
                        contract["name"],
                        1,
                        f"{path}: queue-capacity: {contract['name']} must "
                        f"{description}",
                    )
                )
    return violations


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--root", default=str(Path(__file__).resolve().parent.parent))
    ap.add_argument("--exceptions", default=str(DEFAULT_EXCEPTIONS))
    ap.add_argument("--quiet", action="store_true")
    args = ap.parse_args()
    root = Path(args.root).resolve()
    if not root.is_dir():
        print(f"error: root is not a directory: {root}", file=sys.stderr)
        return 2
    try:
        exceptions = load_exceptions(args.exceptions)
    except ValueError as error:
        print(f"error: {error}", file=sys.stderr)
        return 2
    violations = []
    scanned = 0
    for rel, path in iter_sources(root):
        scanned += 1
        try:
            text = path.read_text(encoding="utf-8", errors="replace")
        except OSError as error:
            print(f"error: cannot read {rel}: {error}", file=sys.stderr)
            return 2
        violations.extend(check_file(rel, text))
    violations.extend(check_queue_contracts(root))
    remaining = []
    for violation in violations:
        rule, rel, function, symbol, line, message = violation
        matched = False
        for entry in exceptions:
            if (
                entry["rule"] == rule
                and entry["path"] == rel
                and fnmatchcase(symbol, entry["symbol"])
                and fnmatchcase(function, entry["function"])
            ):
                entry["used"] = True
                matched = True
                break
        if not matched:
            remaining.append(message)
    stale = [
        f"stale exception: {entry['rule']} {entry['path']} "
        f"{entry['symbol']} {entry['function']} "
        f"(line {entry['line']}; no matching violation)"
        for entry in exceptions
        if not entry["used"]
    ]
    if remaining or stale:
        for message in remaining + stale:
            print(message)
        print(
            f"architecture: {len(remaining)} violation(s), "
            f"{len(stale)} stale exception(s)"
        )
        return 1
    if not args.quiet:
        print(
            f"architecture: {scanned} file(s) checked, "
            f"{len(exceptions)} documented exception(s)"
        )
    return 0


if __name__ == "__main__":
    sys.exit(main())
