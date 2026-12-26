#!/usr/bin/env python3
"""Map changed repository paths to registered Meson test target names.

Reads repository-relative paths from arguments or stdin and prints one
space-separated line of unique test names derived from tests/meson.build.
Exit status is 0 even when no target matches, 2 on usage or IO errors.
"""
import argparse
import itertools
import os
import posixpath
import re
import sys
from pathlib import Path

IDENT_RE = re.compile(r"[A-Za-z_][A-Za-z0-9_]*")
STRING_PREFIX_RE = re.compile(r"(?i)(?:[rubf])*('''|\"\"\"|'|\")")
ASSIGN_RE = re.compile(r"(?m)^([A-Za-z_][A-Za-z0-9_]*)\s*=\s*")
SCRIPT_REF_RE = re.compile(
    r"tests_source_dir\s*/\s*(?:'([^']+)'|\"([^\"]+)\"|([A-Za-z_][A-Za-z0-9_]*))"
)
BUILD_REF_RE = re.compile(
    r"tests_build_dir\s*/\s*(?:'([^']+)'|\"([^\"]+)\"|([A-Za-z_][A-Za-z0-9_]*))"
)
PATH_TOKEN_RE = re.compile(
    r"(?:\$srcdir/|\.\./)?[A-Za-z0-9_.+-]+(?:/[A-Za-z0-9_.+-]+)+\.(?:c|h|sh|py)"
)


class ExprError(Exception):
    pass


def skip_string(text, i):
    match = STRING_PREFIX_RE.match(text, i)
    if not match:
        return None
    quote = match.group(1)
    j = match.end()
    while j < len(text):
        if text[j] == "\\" and quote in ("'", '"'):
            j += 2
            continue
        if text.startswith(quote, j):
            return j + len(quote)
        j += 1
    return len(text)


def skip_comment(text, i):
    end = text.find("\n", i)
    return len(text) if end < 0 else end


def scan_word(text, i):
    if i > 0 and (text[i - 1].isalnum() or text[i - 1] == "_"):
        return None
    match = IDENT_RE.match(text, i)
    return match.group(0) if match else None


def matching_paren(text, start):
    """Return the index just past the ')' matching text[start] == '('."""
    depth = 0
    i = start
    while i < len(text):
        if text[i] == "#":
            i = skip_comment(text, i)
            continue
        end = skip_string(text, i)
        if end is not None:
            i = end
            continue
        if text[i] == "(":
            depth += 1
        elif text[i] == ")":
            depth -= 1
            if depth == 0:
                return i + 1
        i += 1
    raise ExprError("unbalanced parentheses")


def split_top_level(text, sep=","):
    parts = []
    start = 0
    depth = 0
    i = 0
    while i < len(text):
        if text[i] == "#":
            i = skip_comment(text, i)
            continue
        end = skip_string(text, i)
        if end is not None:
            i = end
            continue
        if text[i] in "([{":
            depth += 1
        elif text[i] in ")]}":
            depth -= 1
        elif text[i] == sep and depth == 0:
            parts.append(text[start:i])
            start = i + 1
        i += 1
    parts.append(text[start:])
    return parts


def find_calls(text, name):
    calls = []
    i = 0
    while i < len(text):
        if text[i] == "#":
            i = skip_comment(text, i)
            continue
        end = skip_string(text, i)
        if end is not None:
            i = end
            continue
        if scan_word(text, i) == name:
            j = i + len(name)
            while j < len(text) and text[j] in " \t\r\n":
                j += 1
            if j < len(text) and text[j] == "(":
                close = matching_paren(text, j)
                calls.append((i, close, text[j + 1 : close - 1]))
                i = close
                continue
        i += 1
    return calls


def read_expression(text, start):
    depth = 0
    i = start
    while i < len(text):
        if text[i] == "#":
            i = skip_comment(text, i)
            continue
        end = skip_string(text, i)
        if end is not None:
            i = end
            continue
        if text[i] in "([{":
            depth += 1
        elif text[i] in ")]}":
            depth -= 1
        elif text[i] == "\n" and depth == 0:
            break
        i += 1
    return text[start:i].strip(), i


class ExprParser:
    def __init__(self, text, env):
        self.text = text
        self.env = env
        self.pos = 0

    def skip_space(self):
        while self.pos < len(self.text) and self.text[self.pos] in " \t\r\n":
            self.pos += 1

    def peek(self):
        self.skip_space()
        if self.pos >= len(self.text):
            return ""
        return self.text[self.pos]

    def parse_value(self):
        value = self.parse_primary()
        while True:
            self.skip_space()
            if self.pos < len(self.text) and self.text[self.pos] == "+":
                self.pos += 1
                right = self.parse_primary()
                if isinstance(value, str) and isinstance(right, str):
                    value = value + right
                elif isinstance(value, list) and isinstance(right, list):
                    value = value + right
                elif isinstance(value, list) and isinstance(right, str):
                    value = value + [right]
                elif isinstance(value, str) and isinstance(right, list):
                    value = [value] + right
                else:
                    raise ExprError("unsupported + operands")
                continue
            break
        return value

    def parse_primary(self):
        self.skip_space()
        if self.pos >= len(self.text):
            raise ExprError("missing expression")
        c = self.text[self.pos]
        if c in "'\"":
            end = skip_string(self.text, self.pos)
            if end is None:
                raise ExprError("bad string")
            raw = self.text[self.pos:end]
            quote_match = STRING_PREFIX_RE.match(raw)
            quote = quote_match.group(1)
            body = raw[quote_match.end() : len(raw) - len(quote)]
            if quote in ("'", '"'):
                body = body.replace("\\" + quote, quote).replace("\\\\", "\\")
            self.pos = end
            return body
        if c == "[":
            close = self.matching(self.pos, "[", "]")
            value = []
            for part in split_top_level(self.text[self.pos + 1 : close - 1]):
                if part.strip():
                    item = ExprParser(part, self.env).parse()
                    if isinstance(item, list):
                        value.extend(item)
                    elif isinstance(item, str):
                        value.append(item)
            self.pos = close
            return value
        if c == "(":
            close = self.matching(self.pos, "(", ")")
            value = ExprParser(self.text[self.pos + 1 : close - 1], self.env).parse()
            self.pos = close
            return value
        match = IDENT_RE.match(self.text, self.pos)
        if not match:
            raise ExprError("unexpected token")
        name = match.group(0)
        self.pos = match.end()
        self.skip_space()
        if self.pos < len(self.text) and self.text[self.pos] == "(":
            close = self.matching(self.pos, "(", ")")
            inner = self.text[self.pos + 1 : close - 1]
            self.pos = close
            if name != "files":
                raise ExprError("unsupported call")
            value = []
            for part in split_top_level(inner):
                if not part.strip():
                    continue
                item = ExprParser(part, self.env).parse()
                if isinstance(item, list):
                    value.extend(item)
                elif isinstance(item, str):
                    value.append(item)
            return value
        if name in self.env:
            return self.env[name]
        raise ExprError("unknown identifier")

    def matching(self, start, opener, closer):
        depth = 0
        i = start
        while i < len(self.text):
            if self.text[i] == "#":
                i = skip_comment(self.text, i)
                continue
            end = skip_string(self.text, i)
            if end is not None:
                i = end
                continue
            if self.text[i] == opener:
                depth += 1
            elif self.text[i] == closer:
                depth -= 1
                if depth == 0:
                    return i + 1
            i += 1
        raise ExprError("unbalanced expression")

    def parse(self):
        value = self.parse_value()
        self.skip_space()
        if self.pos != len(self.text):
            raise ExprError("trailing tokens")
        return value


def eval_expr(text, env):
    try:
        return ExprParser(text.strip(), env).parse()
    except ExprError:
        return None


def normalize_source(raw, tests_dir="tests"):
    if not isinstance(raw, str) or not raw or raw.startswith("/"):
        return None
    text = raw.replace("\\", "/")
    if text.startswith("./"):
        text = text[2:]
    if text.startswith("tests/"):
        path = posixpath.normpath(text)
    else:
        path = posixpath.normpath(posixpath.join(tests_dir, text))
    if path.startswith("../") or path == "..":
        return None
    return path


def find_foreach_scopes(text, variables):
    stack = []
    pairs = []
    i = 0
    while i < len(text):
        if text[i] == "#":
            i = skip_comment(text, i)
            continue
        end = skip_string(text, i)
        if end is not None:
            i = end
            continue
        word = scan_word(text, i)
        if word == "foreach":
            stack.append(i)
            i += len(word)
            continue
        if word == "endforeach":
            if stack:
                pairs.append((stack.pop(), i))
            i += len(word)
            continue
        i += 1
    scopes = []
    for start, end_pos in pairs:
        match = re.match(
            r"\s*([A-Za-z_][A-Za-z0-9_]*)\s*:\s*",
            text[start + len("foreach") :],
        )
        if not match:
            continue
        colon_end = start + len("foreach") + match.end()
        expr, header_end = read_expression(text, colon_end)
        values = eval_expr(expr, variables)
        if not isinstance(values, list):
            values = []
        scopes.append(
            {
                "var": match.group(1),
                "values": values,
                "start": header_end,
                "end": end_pos,
            }
        )
    return scopes


def parse_tests_meson(path, root):
    text = Path(path).read_text(encoding="utf-8")
    variables = {}
    for match in ASSIGN_RE.finditer(text):
        name = match.group(1)
        expr, _ = read_expression(text, match.end())
        if not expr:
            continue
        value = eval_expr(expr, variables)
        if value is not None:
            variables[name] = value

    scopes = find_foreach_scopes(text, variables)

    exe_sources = {}
    registered = set()
    test_scripts = {}
    test_build_refs = {}
    test_extra_sources = {}

    def env_for(position):
        containing = [
            scope
            for scope in scopes
            if scope["start"] <= position < scope["end"]
        ]
        if not containing:
            return [{}]
        envs = []
        for combo in itertools.product(*(scope["values"] for scope in containing)):
            env = {}
            for scope, value in zip(containing, combo):
                env[scope["var"]] = value
            envs.append(env)
        return envs

    for start, _close, inner in find_calls(text, "executable"):
        args = split_top_level(inner)
        if len(args) < 2:
            continue
        for env in env_for(start):
            name = eval_expr(args[0], {})
            if not isinstance(name, str):
                name = env.get(args[0].strip())
            if not isinstance(name, str) or not name:
                continue
            sources = eval_expr(args[1], {**variables, **env})
            if not isinstance(sources, list):
                continue
            bucket = exe_sources.setdefault(name, set())
            for raw in sources:
                source = normalize_source(raw)
                if source:
                    bucket.add(source)

    for start, _close, inner in find_calls(text, "test"):
        args = split_top_level(inner)
        if not args:
            continue
        raw_inner = text[start:_close]
        for env in env_for(start):
            name = eval_expr(args[0], {})
            if not isinstance(name, str):
                name = env.get(args[0].strip())
            if not isinstance(name, str) or not name:
                continue
            registered.add(name)
            scripts = test_scripts.setdefault(name, set())
            for match in SCRIPT_REF_RE.finditer(raw_inner):
                ref = match.group(1) or match.group(2)
                if ref is None:
                    ref = env.get(match.group(3))
                if isinstance(ref, str) and ref:
                    path = posixpath.normpath(posixpath.join("tests", ref))
                    scripts.add(path)
            refs = test_build_refs.setdefault(name, set())
            for match in BUILD_REF_RE.finditer(raw_inner):
                ref = match.group(1) or match.group(2)
                if ref is None:
                    ref = env.get(match.group(3))
                if isinstance(ref, str) and ref:
                    refs.add(ref)
            extras = test_extra_sources.setdefault(name, set())
            for match in PATH_TOKEN_RE.finditer(raw_inner):
                token = match.group(0)
                if token.startswith("$srcdir/"):
                    token = token[len("$srcdir/") :]
                if token.startswith("../"):
                    token = token[3:]
                path = posixpath.normpath(token)
                if not path.startswith("../") and (Path(root) / path).is_file():
                    extras.add(path)

    path_to_tests = {}
    for test_name in registered:
        paths = set(test_scripts.get(test_name, set()))
        paths.update(test_extra_sources.get(test_name, set()))
        for ref in test_build_refs.get(test_name, set()):
            paths.update(exe_sources.get(ref, set()))
        if test_name in exe_sources:
            paths.update(exe_sources[test_name])
        for path in paths:
            path_to_tests.setdefault(path, set()).add(test_name)
    return registered, path_to_tests


def match_paths(paths, registered, path_to_tests):
    targets = set()
    for raw in paths:
        path = raw.strip().replace("\\", "/")
        if not path:
            continue
        if path.startswith("./"):
            path = path[2:]
        targets.update(path_to_tests.get(path, set()))
        if path.startswith("tests/"):
            stem = Path(path).stem
            if stem in registered:
                targets.add(stem)
            candidate = path
            if candidate.endswith(".c") and candidate[:-2] in registered:
                targets.add(candidate[:-2])
    return sorted(targets)


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument(
        "--root",
        type=Path,
        default=Path(__file__).resolve().parent.parent,
        help="repository root (default: this checkout)",
    )
    parser.add_argument("--tests-meson", type=Path)
    parser.add_argument("paths", nargs="*")
    args = parser.parse_args()

    tests_meson = args.tests_meson or args.root / "tests" / "meson.build"
    if not tests_meson.is_file():
        return 0
    try:
        registered, path_to_tests = parse_tests_meson(tests_meson, args.root)
    except (OSError, ExprError) as exc:
        print(f"find-test-targets: cannot parse {tests_meson}: {exc}", file=sys.stderr)
        return 2
    paths = args.paths
    if not paths:
        paths = [line for line in sys.stdin.read().splitlines() if line.strip()]
    targets = match_paths(paths, registered, path_to_tests)
    if targets:
        print(" ".join(targets))
    return 0


if __name__ == "__main__":
    sys.exit(main())
