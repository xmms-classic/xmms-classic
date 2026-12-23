#!/usr/bin/env python3
"""Per-file comment ratio checker for tracked C sources.

Policy: every tracked .c/.h file must carry proportionally less than
5% comments. License headers and /* XPM */ format markers do not
count toward the ratio (they are required content, not commentary);
generated gettext sources under intl/ are out of scope entirely.

Modes:
  --tree COMMIT   scan tracked .c/.h blobs in COMMIT (pre-push hook use)
  FILE...         scan the named working-tree files
  (neither)       scan tracked .c/.h files in a checkout, or walk a tarball tree

Metric: comment lines touched by non-license comment spans divided by
total file lines (wc -l semantics). A file fails when
comment_lines * 100 >= threshold * total_lines, evaluated in integer
math so the 5% boundary is exact.

Exit codes: 0 clean, 1 violations, 2 usage or IO error.
"""
import argparse
import os
import re
import subprocess
import sys

LICENSE_RE = re.compile(
    r'copyright|licen[cs]e|free software|general public|warranty', re.I)
XPM_RE = re.compile(r'/\*\s*XPM\s*\*/')

DEFAULT_THRESHOLD = 5


GENERATED_CODE_PATHS = {'config.h', 'libxmms/config.h', 'xmms/i18n.h'}

def find_spans(text):
    """Return [start, end) spans of every C comment, string/char aware."""
    n = len(text)
    i = 0
    state = 0  # 0 normal, 1 block, 2 line, 3 string, 4 char
    spans = []
    while i < n:
        c = text[i]
        if state == 0:
            if c == '/' and i + 1 < n and text[i + 1] in '*/':
                spans.append([i, None])
                state = 1 if text[i + 1] == '*' else 2
                i += 2
                continue
            if c == '"':
                state = 3
            elif c == "'":
                state = 4
            i += 1
        elif state == 1:
            if c == '*' and i + 1 < n and text[i + 1] == '/':
                spans[-1][1] = i + 2
                state = 0
                i += 2
            else:
                i += 1
        elif state == 2:
            if c == '\n':
                spans[-1][1] = i
                state = 0
            else:
                i += 1
        elif state == 3:
            if c == '\\':
                i += 2
            elif c == '"':
                state = 0
                i += 1
            else:
                i += 1
        elif state == 4:
            if c == '\\':
                i += 2
            elif c == "'":
                state = 0
                i += 1
            else:
                i += 1
    if state in (1, 2) and spans and spans[-1][1] is None:
        spans[-1][1] = n
    return spans


def is_exempt_license(text, s, body):
    """First comment block at the top of the file holding legal text."""
    return text[:s].strip() == '' and LICENSE_RE.search(body) is not None


def comment_line_count(text):
    """Count non-blank lines carrying counted comment content."""
    lines = text.split('\n')
    spans = find_spans(text)
    counted = set()
    for idx, (s, e) in enumerate(spans):
        body = text[s:e]
        if idx == 0 and is_exempt_license(text, s, body):
            continue
        if XPM_RE.fullmatch(body.strip()):
            continue
        first = text.count('\n', 0, s)
        last = text.count('\n', 0, e)
        for ln in range(first, last + 1):
            if ln < len(lines) and lines[ln].strip():
                counted.add(ln)
    return len(counted)


def total_lines(text):
    if not text:
        return 0
    return text.count('\n') + (0 if text.endswith('\n') else 1)


def is_code_path(path):
    if 'third_party' in path.replace('\\', '/').split('/'):
        return False
    return (path.endswith('.c') or path.endswith('.h')) \
        and not path.startswith('intl/')


def tree_files(commit):
    """Tracked .c/.h paths and blob ids in COMMIT (git ls-tree -r -z)."""
    out = subprocess.run(['git', 'ls-tree', '-r', '-z', commit],
                         capture_output=True, check=True).stdout
    files = []
    for entry in out.decode('utf-8', 'surrogateescape').split('\x00'):
        if not entry:
            continue
        meta, path = entry.split('\t', 1)
        mode, otype, oid = meta.split()
        if otype != 'blob' or not is_code_path(path):
            continue
        files.append((path, oid))
    return files


def blob_text(oid):
    out = subprocess.run(['git', 'cat-file', 'blob', oid],
                         capture_output=True, check=True).stdout
    return out.decode('latin-1')


def read_text(path):
    with open(path, 'rb') as fh:
        return fh.read().decode('latin-1')


def repo_toplevel():
    try:
        out = subprocess.run(['git', 'rev-parse', '--show-toplevel'],
                             capture_output=True)
        if out.returncode != 0:
            return None
        return out.stdout.decode('utf-8', 'surrogateescape').strip() or None
    except OSError:
        return None


def working_tree_code_paths():
    """Tracked paths in a checkout, or a directory walk in a release tarball."""
    top = repo_toplevel()
    if top and os.path.realpath(top) == os.path.realpath(os.getcwd()):
        out = subprocess.run(['git', 'ls-files', '-z', '*.c', '*.h'],
                             capture_output=True, check=True).stdout
        return [p for p in out.decode('latin-1').split('\x00') if p]
    paths = []
    for root, dirs, files in os.walk('.'):
        dirs[:] = [d for d in dirs if d not in ('.git', '_build', 'build', 'dist')]
        for name in files:
            rel = os.path.relpath(os.path.join(root, name), '.')
            if rel in GENERATED_CODE_PATHS:
                continue
            if is_code_path(rel):
                paths.append(rel)
    return paths


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument('--tree', metavar='COMMIT',
                    help='scan tracked .c/.h blobs in COMMIT instead of files')
    ap.add_argument('--threshold', type=int, default=DEFAULT_THRESHOLD,
                    help='block at or above this percent (default 5)')
    ap.add_argument('--quiet', action='store_true',
                    help='print nothing on success')
    ap.add_argument('files', nargs='*',
                    help='explicit paths to check (default: tracked files)')
    args = ap.parse_args()

    if args.threshold < 0:
        print('error: --threshold must not be negative', file=sys.stderr)
        return 2

    results = []
    if args.tree:
        try:
            entries = tree_files(args.tree)
        except subprocess.CalledProcessError as exc:
            print(f'error: git failed on {args.tree}: '
                  f'{exc.stderr.decode("latin-1", "replace").strip()}',
                  file=sys.stderr)
            return 2
        for path, oid in entries:
            text = blob_text(oid)
            results.append((path, comment_line_count(text), total_lines(text)))
    else:
        paths = args.files or working_tree_code_paths()
        for path in filter(None, paths):
            if not is_code_path(path):
                continue
            text = read_text(path)
            results.append((path, comment_line_count(text), total_lines(text)))

    violations = []
    for path, clines, total in results:
        if clines * 100 >= args.threshold * (total or 1):
            violations.append((path, clines, total))

    if violations:
        for path, clines, total in sorted(violations):
            pct = 100.0 * clines / total if total else 100.0
            print(f'{path}: {pct:.1f}% comments ({clines}/{total} lines)')
        print(f'{len(violations)} file(s) at or above {args.threshold}% '
              f'comments (limit is strictly below {args.threshold}%)')
        return 1

    if not args.quiet and results:
        worst = max(results, key=lambda r: (r[1] / (r[2] or 1), r[0]))
        pct = 100.0 * worst[1] / worst[2] if worst[2] else 0.0
        print(f'comment ratio: {len(results)} file(s) checked, '
              f'all under {args.threshold}% (worst: {worst[0]} {pct:.1f}%)')
    elif not args.quiet:
        print(f'comment ratio: no .c/.h files to check '
              f'(threshold {args.threshold}%)')
    return 0


if __name__ == '__main__':
    sys.exit(main())
