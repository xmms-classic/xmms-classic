#!/usr/bin/env python3
"""Guard bundled plugin sources against unsafe shared-profile writes.

Rules:
  default-file-write       Bundled plugin code must not call
                           xmms_cfg_write_default_file().
  shared-profile-write     Bundled plugin code must not write the shared
                           config file through xmms_cfg_write_file(), the
                           default filename or an explicit xmms_user_path
                           "config" target.
  unreviewed-config-write  xmms_cfg_write_file() with a target that is not
                           clearly a private plugin file needs a reviewed
                           exception.

Protected sparse updates through xmms_cfg_apply_default_changes() pass.
Private files and standalone plugin sources outside the bundled plugin
families are allowed. Comments and #if 0 disabled regions are ignored.

The exceptions file is tab-separated: rule, path, symbol, function, reason.
Symbol and function accept shell globs. Stale exception entries fail so the
list only shrinks. Exit codes: 0 clean, 1 violations, 2 usage/IO.
"""
import argparse
import os
from pathlib import Path
import re
import sys

BUNDLED_DIRS = {
    "General",
    "Input",
    "Output",
    "Effect",
    "Visualization",
}
BUNDLED_SUBDIRS = {
    ("vis", "plugins"),
}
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
ASSIGNMENT = re.compile(
    r"(?<![=!<>])\b([A-Za-z_][A-Za-z0-9_]*)\s*=\s*(?!=)([^;]+);"
)
SHARED_EXPR = (
    r"\bxmms_cfg_get_default_filename\s*\(\s*\)"
    r"|\bxmms_user_path\s*\(\s*\"config\"\s*\)"
    r"|\b(?:g_build_filename|g_build_filenamev)\s*\([^;]*\"config\""
    r"|\"(?:[^\"\\]|\\.)*\bconfig\b(?:[^\"\\]|\\.)*\""
)
SHARED_RE = re.compile(SHARED_EXPR)
MAX_EXPR_LENGTH = 4096
MAX_ALIAS_VALUES = 8
MAX_EXPANSIONS = 8
WRITE_CALLS = {
    "g_file_set_contents",
    "g_file_set_contents_full",
    "fopen",
    "freopen",
    "g_fopen",
    "open",
    "open64",
    "openat",
    "creat",
    "g_creat",
    "rename",
    "g_rename",
    "unlink",
    "g_unlink",
    "remove",
}


def strip_comments(text, mask_literals):
    """Blank comments, optionally masking string and character literals."""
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
                out.append(" " if mask_literals else c)
                i += 1
                state = 3
            elif c == "'":
                out.append(" " if mask_literals else c)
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
                if mask_literals:
                    out.extend((" ", " "))
                else:
                    out.extend((c, nxt))
                i += 2
            elif c == quote:
                out.append(" " if mask_literals else c)
                i += 1
                state = 0
            else:
                out.append(" " if mask_literals else c)
                i += 1
    return "".join(out)


DIRECTIVE = re.compile(
    r"^[ \t]*#[ \t]*(if|ifdef|ifndef|elif|else|endif)\b(.*)$"
)


def disabled_line(line):
    return re.sub(r"[^\n]", " ", line)


def strip_disabled(text):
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
                        "disabled": not active or is_zero,
                    }
                )
            elif kind == "elif":
                if stack:
                    entry = stack[-1]
                    is_zero = re.fullmatch(
                        r"\(?\s*0\s*\)?", expr
                    ) is not None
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


def prepare(text):
    code = strip_disabled(strip_comments(text, True))
    scan = strip_disabled(strip_comments(text, False))
    return code, scan


def find_functions(stripped):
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
                    before = header[: header.rfind(")")]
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


def enclosing_function(functions, pos, source_len):
    for name, start, end in functions:
        if start <= pos < end:
            return name, start, end
    return "<global>", 0, source_len


def split_arg_spans(code, start, end):
    parts = []
    depth = 0
    part_start = start
    for i in range(start, end):
        c = code[i]
        if c in "([{":
            depth += 1
        elif c in ")]}":
            depth -= 1
        elif c == "," and depth == 0:
            parts.append((part_start, i))
            part_start = i + 1
    tail = code[part_start:end].strip()
    if tail or parts:
        parts.append((part_start, end))
    return parts


def find_calls(code):
    functions = find_functions(code)
    for match in IDENT_CALL.finditer(code):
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
        end = len(code)
        for i in range(open_paren, len(code)):
            if code[i] == "(":
                depth += 1
            elif code[i] == ")":
                depth -= 1
                if depth == 0:
                    end = i
                    break
        function, fn_start, fn_end = enclosing_function(
            functions, match.start(), len(code)
        )
        line = code.count("\n", 0, match.start()) + 1
        yield symbol, function, fn_start, fn_end, line, open_paren + 1, end


def alias_map(code, scan, start, end):
    aliases = {}
    for match in ASSIGNMENT.finditer(scan, start, end):
        var = match.group(1)
        if code[match.start(1):match.end(1)] != var:
            continue
        values = aliases.setdefault(var, [])
        if len(values) >= MAX_ALIAS_VALUES:
            continue
        rhs = match.group(2).strip()
        if len(rhs) <= MAX_EXPR_LENGTH:
            values.append(rhs)
    return aliases


def expand_expr(expr, aliases):
    current = expr.strip()
    if len(current) > MAX_EXPR_LENGTH:
        current = current[:MAX_EXPR_LENGTH]
    seen = set()
    identifier = re.compile(r"\b[A-Za-z_][A-Za-z0-9_]*\b")

    for _ in range(MAX_EXPANSIONS):
        out = []
        used = 0
        last = 0
        changed = False
        overflow = False
        for match in identifier.finditer(current):
            name = match.group(0)
            replacement = name
            if name in aliases and name not in seen:
                seen.add(name)
                replacement = "(" + " ".join(aliases[name]) + ")"
                changed = True
            segment = current[last:match.start()]
            needed = len(segment) + len(replacement)
            if used + needed > MAX_EXPR_LENGTH:
                remaining = MAX_EXPR_LENGTH - used
                if len(segment) >= remaining:
                    out.append(segment[:remaining])
                else:
                    out.append(segment)
                    remaining -= len(segment)
                    out.append(replacement[:remaining])
                overflow = True
                break
            out.append(segment)
            out.append(replacement)
            used += needed
            last = match.end()
        if overflow:
            return "".join(out)
        tail = current[last:]
        if used + len(tail) > MAX_EXPR_LENGTH:
            out.append(tail[:MAX_EXPR_LENGTH - used])
            return "".join(out)
        out.append(tail)
        next_value = "".join(out)
        if not changed:
            break
        current = next_value
    return current


def is_shared_path(expr, aliases):
    expanded = expand_expr(expr, aliases)
    return SHARED_RE.search(expanded) is not None


def is_clearly_private(expr, aliases):
    expanded = expand_expr(expr, aliases)
    return '"' in expanded or "xmms_user_path" in expanded


def source_paths(root):
    for dirpath, dirnames, filenames in os.walk(root):
        rel_dir = Path(dirpath).relative_to(root)
        parts = rel_dir.parts
        if parts:
            in_bundled = parts[0] in BUNDLED_DIRS
            in_vis_plugins = (
                parts[0] == "vis"
                and (len(parts) == 1 or parts[1] == "plugins")
            )
            if (
                any(part in SKIP_DIRS for part in parts)
                or any(part.startswith(".") for part in parts)
                or not (in_bundled or in_vis_plugins)
            ):
                dirnames[:] = []
                continue
        dirnames[:] = sorted(
            name
            for name in dirnames
            if name not in SKIP_DIRS and not name.startswith(".")
        )
        for filename in sorted(filenames):
            if not filename.endswith((".c", ".h")):
                continue
            path = Path(dirpath) / filename
            yield path.relative_to(root).as_posix(), path


def check_file(rel, text):
    code, scan = prepare(text)
    violations = []
    alias_cache = {}
    for (
        symbol,
        function,
        fn_start,
        fn_end,
        line,
        arg_start,
        arg_end,
    ) in find_calls(code):
        key = (fn_start, fn_end)
        aliases = alias_cache.get(key)
        if aliases is None:
            aliases = alias_map(code, scan, fn_start, fn_end)
            alias_cache[key] = aliases
        spans = split_arg_spans(code, arg_start, arg_end)
        args = [scan[start:end].strip() for start, end in spans]
        if symbol == "xmms_cfg_write_default_file":
            violations.append(
                (
                    "default-file-write",
                    rel,
                    function,
                    symbol,
                    line,
                    f"{rel}:{line}: default-file-write: {function}() calls "
                    "xmms_cfg_write_default_file()",
                )
            )
            continue
        if symbol == "xmms_cfg_set_default_filename":
            if args and is_shared_path(args[0], aliases):
                violations.append(
                    (
                        "shared-profile-write",
                        rel,
                        function,
                        symbol,
                        line,
                        f"{rel}:{line}: shared-profile-write: {function}() "
                        "redirects the default config file to the shared "
                        "profile",
                    )
                )
            continue
        if symbol == "xmms_cfg_write_file":
            target = args[1] if len(args) > 1 else ""
            if is_shared_path(target, aliases):
                violations.append(
                    (
                        "shared-profile-write",
                        rel,
                        function,
                        symbol,
                        line,
                        f"{rel}:{line}: shared-profile-write: {function}() "
                        "rewrites the shared profile through "
                        "xmms_cfg_write_file()",
                    )
                )
            elif not is_clearly_private(target, aliases):
                violations.append(
                    (
                        "unreviewed-config-write",
                        rel,
                        function,
                        symbol,
                        line,
                        f"{rel}:{line}: unreviewed-config-write: "
                        f"{function}() writes an unclassified config target "
                        "through xmms_cfg_write_file()",
                    )
                )
            continue
        if symbol in WRITE_CALLS:
            if symbol in ("fopen", "freopen", "g_fopen"):
                if len(args) < 2 or not re.search(r"[wa+]", args[1]):
                    continue
            if symbol in ("open", "open64", "openat"):
                flags = args[2] if symbol == "openat" and len(args) > 2 \
                    else (args[1] if len(args) > 1 else "")
                if not re.search(
                    r"\bO_(?:WRONLY|RDWR|CREAT|TRUNC|APPEND)\b", flags
                ):
                    continue
            if any(is_shared_path(arg, aliases) for arg in args):
                violations.append(
                    (
                        "shared-profile-write",
                        rel,
                        function,
                        symbol,
                        line,
                        f"{rel}:{line}: shared-profile-write: {function}() "
                        f"writes the shared profile through {symbol}()",
                    )
                )
    return violations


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


def matches(pattern, value):
    if pattern == value:
        return True
    regex = "".join(
        ".*" if char == "*" else re.escape(char)
        for char in pattern
    )
    return re.fullmatch(regex, value) is not None


def main():
    default_root = Path(__file__).resolve().parent.parent
    default_exceptions = Path(__file__).with_name(
        "plugin-config-write-exceptions.tsv"
    )
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--root", default=str(default_root))
    ap.add_argument("--exceptions", default=str(default_exceptions))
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
    for rel, path in source_paths(root):
        scanned += 1
        try:
            text = path.read_text(encoding="utf-8", errors="replace")
        except OSError as error:
            print(f"error: cannot read {rel}: {error}", file=sys.stderr)
            return 2
        violations.extend(check_file(rel, text))
    remaining = []
    for rule, rel, function, symbol, line, message in violations:
        matched = False
        for entry in exceptions:
            if (
                entry["rule"] == rule
                and entry["path"] == rel
                and matches(entry["symbol"], symbol)
                and matches(entry["function"], function)
            ):
                entry["used"] = True
                matched = True
                break
        if not matched:
            remaining.append(message)
    stale = [
        f"{args.exceptions}:{entry['line']}: stale exception: "
        f"{entry['rule']} {entry['path']} {entry['symbol']} "
        f"{entry['function']}"
        for entry in exceptions
        if not entry["used"]
    ]
    if remaining:
        for message in remaining:
            print(message)
    if stale:
        for message in stale:
            print(message)
    if remaining or stale:
        return 1
    if not args.quiet:
        print(
            f"plugin config guard: {scanned} bundled plugin sources checked, "
            f"{len(exceptions)} documented exceptions"
        )
    return 0


if __name__ == "__main__":
    sys.exit(main())
