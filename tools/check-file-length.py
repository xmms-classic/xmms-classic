#!/usr/bin/env python3
"""Per-file length checker for tracked C sources.

Policy: tracked .c/.h files (intl/ and third_party/ excluded) must stay at
or below 500 lines. tools/file-length-baseline.txt grandfathered the files
that were already over the limit when the guard landed; the recorded
count is a growth cap, so a grandfathered file may shrink freely but may not grow
past its admitted size. A baseline entry whose file has dropped to the
limit or left the tree is stale and fails the guard, so the baseline only
shrinks.

Modes:
  --tree COMMIT   scan tracked .c/.h blobs in COMMIT (pre-push hook and
                  CI use this, so uncommitted local changes never matter)
  FILE...         scan the named working-tree files
  (neither)       scan all tracked .c/.h files in the working tree

Exit codes: 0 clean, 1 violations (over-limit growth or stale baseline
entries), 2 usage or IO error.
"""
import argparse
import os
import subprocess
import sys

DEFAULT_LIMIT = 500
DEFAULT_BASELINE = 'tools/file-length-baseline.txt'


GENERATED_CODE_PATHS = {'config.h', 'libxmms/config.h', 'xmms/i18n.h'}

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


def line_count(text):
    """wc -l semantics: trailing newline does not start a new line."""
    if not text:
        return 0
    return text.count('\n') + (0 if text.endswith('\n') else 1)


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
        # generated Meson/archive build directories are not source.
        dirs[:] = [d for d in dirs if d not in ('.git', '_build', 'build', 'dist')]
        for name in files:
            rel = os.path.relpath(os.path.join(root, name), '.')
            if rel in GENERATED_CODE_PATHS:
                continue
            if is_code_path(rel):
                paths.append(rel)
    return paths


def normalize_path(path, toplevel):
    """Map an absolute working-tree path onto repo-relative space.

    Baseline keys are repo-relative. --tree and the default scan already
    produce those; explicit file arguments may be absolute, so map them
    when a repo is present and leave everything else as given.
    """
    if os.path.isabs(path) and toplevel:
        rel = os.path.relpath(os.path.abspath(path), toplevel)
        if not rel.startswith('..'):
            return rel
    return path


def load_baseline(path):
    baseline = {}
    try:
        with open(path, 'r', encoding='utf-8', errors='replace') as fh:
            for raw in fh:
                line = raw.rstrip('\n')
                if not line or line.startswith('#') or '\t' not in line:
                    continue
                entry_path, _, count = line.partition('\t')
                try:
                    baseline[entry_path] = int(count)
                except ValueError:
                    print(f'warning: malformed baseline entry ignored: {line}',
                          file=sys.stderr)
    except FileNotFoundError:
        pass  # no baseline: every file must meet the limit on its own
    return baseline


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument('--tree', metavar='COMMIT',
                    help='scan tracked .c/.h blobs in COMMIT instead of files')
    ap.add_argument('--baseline', default=DEFAULT_BASELINE,
                    help=f'baseline file (default {DEFAULT_BASELINE})')
    ap.add_argument('--limit', type=int, default=DEFAULT_LIMIT,
                    help=f'maximum lines per file (default {DEFAULT_LIMIT})')
    ap.add_argument('--quiet', action='store_true',
                    help='print nothing on success')
    ap.add_argument('files', nargs='*',
                    help='explicit paths to check (default: tracked files)')
    args = ap.parse_args()

    if args.limit < 0:
        print('error: --limit must not be negative', file=sys.stderr)
        return 2

    full_scan = args.tree is not None or not args.files
    toplevel = repo_toplevel() if args.files else None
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
            results.append((path, line_count(blob_text(oid))))
    else:
        paths = args.files or working_tree_code_paths()
        for path in filter(None, paths):
            if not is_code_path(path):
                continue
            results.append((normalize_path(path, toplevel),
                            line_count(read_text(path))))

    baseline = load_baseline(args.baseline)
    over = []
    stale = []
    for path, lines in results:
        admitted = baseline.get(path)
        cap = max(args.limit, admitted) if admitted is not None else args.limit
        if lines > cap:
            over.append((path, lines, admitted))
        if admitted is not None and lines <= args.limit:
            stale.append((path, lines))
    if full_scan:
        scanned = {path for path, _ in results}
        for path in baseline:
            if path not in scanned:
                stale.append((path, None))

    if over or stale:
        for path, lines, admitted in sorted(over):
            cap = max(args.limit, admitted) if admitted is not None else args.limit
            over_by = lines - cap
            remove = f'{over_by} line' + ('' if over_by == 1 else 's')
            if admitted is None:
                print(f'{path}: {lines} lines (limit {args.limit}, '
                      f'over by {over_by}; remove at least {remove} '
                      f'or split the file)')
            else:
                print(f'{path}: {lines} lines (limit {args.limit}, '
                      f'admitted {admitted}; over the growth cap by '
                      f'{over_by}; remove at least {remove})')
        for path, lines in sorted(stale):
            if lines is None:
                print(f'stale baseline entry: {path} '
                      f'(no longer in the tree; prune it)')
            else:
                print(f'stale baseline entry: {path} '
                      f'(now {lines} lines; prune it)')
        print(f'{len(over)} file(s) over their limit, '
              f'{len(stale)} stale baseline entr{"y" if len(stale) == 1 else "ies"}')
        return 1

    if not args.quiet and results:
        worst = max(results, key=lambda r: (r[1], r[0]))
        print(f'file length: {len(results)} file(s) checked, '
              f'all within limits (largest: {worst[0]} {worst[1]} lines)')
    elif not args.quiet:
        print(f'file length: no .c/.h files to check (limit {args.limit})')
    return 0


if __name__ == '__main__':
    sys.exit(main())
