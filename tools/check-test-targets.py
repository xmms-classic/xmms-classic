#!/usr/bin/env python3
"""Audit the test-only build targets in tests/meson.build.

Two invariants keep on-demand test builds sound:

1. Every build target declared in tests/meson.build (executable, static
   library, shared module, shared library, custom target) must be
   non-default, so plain Ninja/Meson builds and `just build`/`just run`
   produce no test-only artifacts.

2. Every test that consumes a build product through its arguments or
   environment must declare an explicit Meson dependency, so
   `meson test <name>` and `--suite` runs build what they need from an
   empty profile.
"""

import argparse
import re
import sys

TARGET_CALLS = (
    'executable',
    'static_library',
    'shared_module',
    'shared_library',
    'custom_target',
)

CALL_RE = re.compile(
    r'^(\s*)(?:[A-Za-z_][A-Za-z0-9_]*\s*=\s*)?'
    r'(' + '|'.join(TARGET_CALLS) + r')\(',
    re.M,
)
NAME_RE = re.compile(r"['\"]([A-Za-z0-9._+-]+)['\"]")
DEPENDS_RE = re.compile(r'\bdepends\s*:')
BUILD_PRODUCT_RE = re.compile(r'tests_build_dir\s*/')


def find_block_end(text, open_paren_index):
    """Return the index of the paren balancing open_paren_index."""
    depth = 0
    index = open_paren_index
    while index < len(text):
        char = text[index]
        if char == '#':
            newline = text.find('\n', index)
            index = len(text) if newline < 0 else newline
            continue
        if char in ('\'', '"'):
            triple = text[index:index + 3] == char * 3
            index += 3 if triple else 1
            closer = char * 3 if triple else char
            while index < len(text):
                if text[index] == '\\':
                    index += 2
                    continue
                if text.startswith(closer, index):
                    index += len(closer)
                    break
                index += 1
            continue
        elif char == '(':
            depth += 1
        elif char == ')':
            depth -= 1
            if depth == 0:
                return index
        index += 1
    raise ValueError('unbalanced parentheses')


def iter_blocks(text, call_re):
    for match in call_re.finditer(text):
        start = match.start()
        open_paren = start + len(match.group(0)) - 1
        end = find_block_end(text, open_paren)
        yield start, match.group(1), match.group(2), text[start:end + 1]


def block_name(block):
    match = NAME_RE.search(block)
    return match.group(1) if match else '<unnamed>'


def check_non_default(text):
    failures = []
    for _, _, call, block in iter_blocks(text, CALL_RE):
        if 'build_by_default: false' not in block:
            failures.append((call, block_name(block)))
    return failures


def check_test_dependencies(text):
    failures = []
    test_re = re.compile(r'^(\s*)(test)\(', re.M)
    for _, _, _, block in iter_blocks(text, test_re):
        if not DEPENDS_RE.search(block) and BUILD_PRODUCT_RE.search(block):
            failures.append(('test', block_name(block)))
    return failures


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        'meson_file',
        help='path to tests/meson.build',
    )
    args = parser.parse_args()

    with open(args.meson_file, encoding='utf-8') as handle:
        text = handle.read()

    failures = check_non_default(text) + check_test_dependencies(text)
    if failures:
        for kind, name in failures:
            print(
                f'{args.meson_file}: {kind} target {name!r} violates the '
                'on-demand build contract (missing build_by_default: false '
                'or explicit depends:)',
                file=sys.stderr,
            )
        print(
            f'check-test-targets: {len(failures)} violation(s)',
            file=sys.stderr,
        )
        return 1
    print('check-test-targets: OK')
    return 0


if __name__ == '__main__':
    sys.exit(main())
