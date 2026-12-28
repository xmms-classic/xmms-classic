#!/usr/bin/env python3
"""Map changed repository paths to registered Meson test target names.

Reads repository-relative paths from arguments or stdin and prints one
space-separated line of unique test names derived from tests/meson.build.
With --separate, prints direct matches and shared-file targets on separate
prefixed lines instead. Exit status is 0 even when no target matches, 2 on
usage or IO errors.
"""
import argparse
import itertools
import posixpath
import re
import sys
from pathlib import Path

IDENT_RE = re.compile(r"[A-Za-z_][A-Za-z0-9_]*")
STRING_PREFIX_RE = re.compile(r"(?i)(?:[rubf])*('''|\"\"\"|'|\")")
SCRIPT_REF_RE = re.compile(
    r"tests_source_dir\s*/\s*(?:'([^']+)'|\"([^\"]+)\"|([A-Za-z_][A-Za-z0-9_]*))"
)
BUILD_REF_RE = re.compile(
    r"tests_build_dir\s*/\s*(?:'([^']+)'|\"([^\"]+)\"|([A-Za-z_][A-Za-z0-9_]*))"
)
PATH_TOKEN_RE = re.compile(
    r"(?:\$srcdir/|\.\./)?[A-Za-z0-9_.+-]+(?:/[A-Za-z0-9_.+-]+)+\.(?:c|h|sh|py)"
)
MULTI_OPS = ("==", "!=", "<=", ">=", "+=", "-=", "*=", "/=", "&&", "||", "=>")
BRACKETS = {"(": ")", "[": "]", "{": "}"}
CLOSERS = {value: key for key, value in BRACKETS.items()}


class ExprError(Exception):
    pass


def skip_string(text, start):
    match = STRING_PREFIX_RE.match(text, start)
    if not match:
        return None
    quote = match.group(1)
    i = match.end()
    while i < len(text):
        if text[i] == "\\" and quote in ("'", '"'):
            i += 2
        elif text.startswith(quote, i):
            return i + len(quote)
        else:
            i += 1
    return len(text)


def tokenize(text):
    tokens = []
    i = 0
    while i < len(text):
        c = text[i]
        if c == "#":
            end = text.find("\n", i)
            i = len(text) if end < 0 else end
            continue
        if c in " \t\r":
            i += 1
            continue
        if c == "\n":
            tokens.append(("nl", c, i))
            i += 1
            continue
        end = skip_string(text, i)
        if end is not None:
            raw = text[i:end]
            match = STRING_PREFIX_RE.match(raw)
            quote = match.group(1)
            body = raw[match.end() : len(raw) - len(quote)]
            if quote in ("'", '"'):
                body = body.replace("\\" + quote, quote).replace("\\\\", "\\")
            tokens.append(("str", body, i))
            i = end
            continue
        match = IDENT_RE.match(text, i)
        if match:
            tokens.append(("id", match.group(0), i))
            i = match.end()
            continue
        if c.isdigit():
            j = i + 1
            while j < len(text) and (text[j].isalnum() or text[j] in "._"):
                j += 1
            tokens.append(("num", text[i:j], i))
            i = j
            continue
        if text[i : i + 2] in MULTI_OPS:
            tokens.append(("op", text[i : i + 2], i))
            i += 2
            continue
        tokens.append(("op", c, i))
        i += 1
    return tokens


def trim_newlines(tokens):
    while tokens and tokens[0][0] == "nl":
        tokens = tokens[1:]
    while tokens and tokens[-1][0] == "nl":
        tokens = tokens[:-1]
    return tokens


def matching_index(tokens, start):
    stack = []
    for i in range(start, len(tokens)):
        kind, value, _ = tokens[i]
        if kind != "op":
            continue
        if value in BRACKETS:
            stack.append(value)
        elif value in CLOSERS:
            if not stack or stack[-1] != CLOSERS[value]:
                raise ExprError("unbalanced brackets")
            stack.pop()
            if not stack:
                return i
    raise ExprError("unbalanced brackets")


def split_args(tokens):
    parts = []
    start = 0
    depth = 0
    for i, (kind, value, _) in enumerate(tokens):
        if kind != "op":
            continue
        if value in BRACKETS:
            depth += 1
        elif value in CLOSERS:
            depth -= 1
        elif value == "," and depth == 0:
            parts.append(tokens[start:i])
            start = i + 1
    parts.append(tokens[start:])
    return [arg for arg in (trim_newlines(part) for part in parts) if arg]


def add_values(value, right):
    if isinstance(value, str) and isinstance(right, str):
        return value + right
    if isinstance(value, list) and isinstance(right, list):
        return value + right
    if isinstance(value, list) and isinstance(right, str):
        return value + [right]
    if isinstance(value, str) and isinstance(right, list):
        return [value] + right
    raise ExprError("unsupported + operands")


class ExprParser:
    def __init__(self, tokens, env):
        self.tokens = tokens
        self.env = env
        self.pos = 0

    def skip_newlines(self):
        while self.pos < len(self.tokens) and self.tokens[self.pos][0] == "nl":
            self.pos += 1

    def parse(self):
        value = self.parse_value()
        self.skip_newlines()
        if self.pos != len(self.tokens):
            raise ExprError("trailing tokens")
        return value

    def parse_value(self):
        value = self.parse_primary()
        while True:
            self.skip_newlines()
            if self.pos >= len(self.tokens) or self.tokens[self.pos][:2] != ("op", "+"):
                return value
            self.pos += 1
            value = add_values(value, self.parse_primary())

    def parse_items(self, tokens):
        result = []
        for arg in split_args(tokens):
            item = ExprParser(arg, self.env).parse()
            if isinstance(item, list):
                result.extend(item)
            elif isinstance(item, str):
                result.append(item)
        return result

    def parse_primary(self):
        self.skip_newlines()
        if self.pos >= len(self.tokens):
            raise ExprError("missing expression")
        kind, value, _ = self.tokens[self.pos]
        if kind == "str":
            self.pos += 1
            return value
        if kind == "id":
            self.pos += 1
            self.skip_newlines()
            if self.pos < len(self.tokens) and self.tokens[self.pos][:2] == ("op", "("):
                open_pos = self.pos
                close = matching_index(self.tokens, open_pos)
                self.pos = close + 1
                if value != "files":
                    raise ExprError("unsupported call")
                return self.parse_items(self.tokens[open_pos + 1 : close])
            if value in self.env:
                return self.env[value]
            raise ExprError("unknown identifier")
        if kind == "op" and value in ("[", "("):
            close = matching_index(self.tokens, self.pos)
            inner = self.tokens[self.pos + 1 : close]
            self.pos = close + 1
            if value == "[":
                return self.parse_items(inner)
            return ExprParser(trim_newlines(inner), self.env).parse()
        raise ExprError("unexpected token")


def eval_tokens(tokens, env):
    tokens = trim_newlines(tokens)
    if not tokens:
        return None
    try:
        return ExprParser(tokens, env).parse()
    except ExprError:
        return None


def collect_until_newline(tokens, start):
    depth = 0
    i = start
    while i < len(tokens):
        kind, value, _ = tokens[i]
        if kind == "op" and value in BRACKETS:
            depth += 1
        elif kind == "op" and value in CLOSERS:
            depth -= 1
        elif kind == "nl" and depth == 0:
            break
        i += 1
    return tokens[start:i], i


def collect_variables(tokens):
    variables = {}
    i = 0
    while i < len(tokens):
        kind, value, _ = tokens[i]
        if kind == "id" and i + 1 < len(tokens) and tokens[i + 1][:2] == ("op", "="):
            start = i + 2
            while start < len(tokens) and tokens[start][0] == "nl":
                start += 1
            expr, end = collect_until_newline(tokens, start)
            result = eval_tokens(expr, variables)
            if result is not None:
                variables[value] = result
            i = end + 1
            continue
        i += 1
    return variables


def find_foreach_scopes(tokens, variables):
    stack = []
    pairs = []
    for idx, (kind, value, _) in enumerate(tokens):
        if kind != "id":
            continue
        if value == "foreach":
            stack.append(idx)
        elif value == "endforeach" and stack:
            pairs.append((stack.pop(), idx))
    scopes = []
    for start_idx, end_idx in pairs:
        j = start_idx + 1
        while j < end_idx and tokens[j][0] == "nl":
            j += 1
        if j >= end_idx or tokens[j][0] != "id":
            continue
        var = tokens[j][1]
        j += 1
        while j < end_idx and tokens[j][0] == "nl":
            j += 1
        if j >= end_idx or tokens[j][:2] != ("op", ":"):
            continue
        expr, stop = collect_until_newline(tokens, j + 1)
        values = eval_tokens(expr, variables)
        if not isinstance(values, list):
            values = []
        scopes.append({"var": var, "values": values, "start": stop, "end": end_idx})
    return scopes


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


def extract_refs(raw_inner, pattern, lookup):
    found = set()
    for match in pattern.finditer(raw_inner):
        ref = match.group(1) or match.group(2)
        if ref is None:
            ref = lookup.get(match.group(3))
        if isinstance(ref, str) and ref:
            found.add(ref)
    return found


def parse_tests_meson(path, root):
    text = Path(path).read_text(encoding="utf-8")
    tokens = tokenize(text)
    variables = collect_variables(tokens)
    scopes = find_foreach_scopes(tokens, variables)

    exe_sources = {}
    registered = set()
    test_scripts = {}
    test_build_refs = {}
    test_extra_sources = {}

    def env_for(position):
        containing = [
            scope for scope in scopes if scope["start"] <= position < scope["end"]
        ]
        if not containing:
            return [{}]
        return [
            {scope["var"]: value for scope, value in zip(containing, combo)}
            for combo in itertools.product(*(scope["values"] for scope in containing))
        ]

    i = 0
    while i < len(tokens):
        kind, value, _ = tokens[i]
        if kind != "id" or value not in ("executable", "test"):
            i += 1
            continue
        j = i + 1
        while j < len(tokens) and tokens[j][0] == "nl":
            j += 1
        if j >= len(tokens) or tokens[j][:2] != ("op", "("):
            i += 1
            continue
        close = matching_index(tokens, j)
        args = split_args(tokens[j + 1 : close])
        raw_inner = text[tokens[j][2] + 1 : tokens[close][2]]
        for env in env_for(i):
            lookup = {**variables, **env}
            if value == "executable":
                if len(args) < 2:
                    continue
                name = eval_tokens(args[0], lookup)
                sources = eval_tokens(args[1], lookup)
                if not isinstance(name, str) or not name:
                    continue
                if isinstance(sources, str):
                    sources = [sources]
                if not isinstance(sources, list):
                    continue
                bucket = exe_sources.setdefault(name, set())
                for raw in sources:
                    source = normalize_source(raw)
                    if source:
                        bucket.add(source)
                continue
            if not args:
                continue
            name = eval_tokens(args[0], lookup)
            if not isinstance(name, str) or not name:
                continue
            registered.add(name)
            scripts = test_scripts.setdefault(name, set())
            for ref in extract_refs(raw_inner, SCRIPT_REF_RE, lookup):
                scripts.add(posixpath.normpath(posixpath.join("tests", ref)))
            refs = test_build_refs.setdefault(name, set())
            refs.update(extract_refs(raw_inner, BUILD_REF_RE, lookup))
            extras = test_extra_sources.setdefault(name, set())
            for match in PATH_TOKEN_RE.finditer(raw_inner):
                token_path = match.group(0)
                if token_path.startswith("$srcdir/"):
                    token_path = token_path[len("$srcdir/") :]
                if token_path.startswith("../"):
                    token_path = token_path[3:]
                norm = posixpath.normpath(token_path)
                if not norm.startswith("../") and (Path(root) / norm).is_file():
                    extras.add(norm)
        i = close + 1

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


def normalize_input_path(raw):
    path = raw.strip().replace("\\", "/")
    if path.startswith("./"):
        path = path[2:]
    return path


def targets_for_path(path, registered, path_to_tests):
    targets = set(path_to_tests.get(path, set()))
    stem_target = None
    if path.startswith("tests/"):
        stem = Path(path).stem
        if stem in registered:
            stem_target = stem
            targets.add(stem_target)
    return targets, stem_target


def classify_paths(paths, registered, path_to_tests):
    direct = set()
    shared = set()
    for raw in paths:
        path = normalize_input_path(raw)
        if not path:
            continue
        targets, stem_target = targets_for_path(path, registered, path_to_tests)
        if len(targets) == 1:
            direct.update(targets)
        elif len(targets) > 1:
            if stem_target is not None:
                direct.add(stem_target)
                targets.discard(stem_target)
            shared.update(targets)
    shared.difference_update(direct)
    return sorted(direct), sorted(shared)


def match_paths(paths, registered, path_to_tests):
    targets = set()
    for raw in paths:
        path = normalize_input_path(raw)
        if not path:
            continue
        path_targets, _stem_target = targets_for_path(path, registered, path_to_tests)
        targets.update(path_targets)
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
    parser.add_argument(
        "--separate",
        action="store_true",
        help="print direct targets and shared-file targets on separate lines",
    )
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
    if args.separate:
        direct, shared = classify_paths(paths, registered, path_to_tests)
        if direct:
            print("direct: " + " ".join(direct))
        if shared:
            print("shared: " + " ".join(shared))
        return 0
    targets = match_paths(paths, registered, path_to_tests)
    if targets:
        print(" ".join(targets))
    return 0


if __name__ == "__main__":
    sys.exit(main())
