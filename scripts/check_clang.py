#!/usr/bin/env python3
"""Check the firmware diff with the same clang tools used by CI."""

import argparse
import difflib
import json
import re
import shlex
import subprocess
import tempfile
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
COPIED_HCI = Path('src/usb/internal/bt_hci_usb.c')
HUNK = re.compile(r'^@@ -\d+(?:,\d+)? \+(\d+)(?:,(\d+))? @@', re.MULTILINE)
GCC_ONLY = {'-fno-printf-return-value', '-fno-reorder-functions', '-mfp16-format=ieee'}


def git_diff(base, options, paths=()):
    return subprocess.check_output(
        ['git', 'diff', '--no-ext-diff', '--no-textconv', *options, f'{base}...HEAD', '--', *paths],
        cwd=ROOT, text=True,
    )


def check_format(base, changed):
    subprocess.run(
        ['clang-format', '--style=file', '--assume-filename=src/main.c', '--dump-config'],
        cwd=ROOT, stdout=subprocess.DEVNULL, check=True,
    )
    clean = True
    for path in changed:
        if path == COPIED_HCI or path.suffix not in {'.c', '.h'} or path.parts[0] != 'src':
            continue
        diff = git_diff(base, ['--unified=0'], [str(path)])
        ranges = []
        for first, count in HUNK.findall(diff):
            first, count = int(first), int(count or '1')
            if count:
                ranges.append(f'--lines={first}:{first + count - 1}')
        if not ranges:
            continue
        original = (ROOT / path).read_text()
        formatted = subprocess.check_output(['clang-format', '--style=file', *ranges, str(path)],
                                            cwd=ROOT, text=True)
        if formatted != original:
            clean = False
            print(''.join(difflib.unified_diff(original.splitlines(keepends=True),
                                               formatted.splitlines(keepends=True),
                                               f'a/{path}', f'b/{path}')), end='')
    if clean:
        print('clang-format: changed firmware lines are clean.')
    return 0 if clean else 1


def check_tidy(database, changed):
    src = ROOT / 'src'
    # Headers can affect several translation units. The app is small enough to
    # analyze all of them when a header, analysis config or build input changes.
    analyze_app = any(path.suffix == '.h' and path.parts[0] == 'src' for path in changed) or any(
        path.parts[0] in {'boards', 'dts', 'sysbuild'} or path in {
            Path('.clang-tidy'), Path('.github/workflows/build.yml'), Path('scripts/check_clang.py'),
            Path('CMakeLists.txt'), Path('Kconfig'), Path('prj.conf'), Path('sysbuild.conf'), Path('west.yml'),
        } for path in changed
    )
    sources = {(ROOT / path).resolve() for path in changed if path.suffix == '.c' and path.parts[0] == 'src'}
    entries = []
    for row in json.loads(database.read_text()):
        path = (Path(row['directory']) / row['file']).resolve()
        if not path.is_relative_to(src) or (not analyze_app and path not in sources):
            continue
        args = row['arguments'] if 'arguments' in row else shlex.split(row['command'])
        entries.append({
            'directory': row['directory'],
            'file': str(path),
            'arguments': [args[0], '--target=arm-none-eabi', *(a for a in args[1:] if a not in GCC_ONLY)],
        })
    if analyze_app and not entries:
        raise SystemExit(f'No application sources in {database}')
    analyzed = {Path(row['file']) for row in entries}
    for path in sorted(sources - analyzed):
        print(f'clang-tidy: {path.relative_to(ROOT)} is not built in release, skipping.', flush=True)
    if not analyzed:
        print('clang-tidy: no affected release sources.')
        return 0

    with tempfile.TemporaryDirectory() as tmp:
        (Path(tmp) / 'compile_commands.json').write_text(json.dumps(entries))
        # Warnings are informational. A failure to parse a compile command or
        # source still returns a non-zero status from clang-tidy.
        return subprocess.call(['clang-tidy', '-p', tmp, f'--header-filter=^{re.escape(str(src))}/',
                                *map(str, sorted(analyzed))], cwd=ROOT)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('tool', choices=('format', 'tidy'))
    parser.add_argument('base', help='base revision of the pull request')
    parser.add_argument('--database', type=Path, help='release app compile_commands.json')
    args = parser.parse_args()
    if args.tool == 'tidy' and args.database is None:
        parser.error('tidy requires --database')
    changed = [Path(path) for path in git_diff(args.base, ['--name-only', '-z']).split('\0')
               if path]
    if args.tool == 'format':
        return check_format(args.base, changed)
    return check_tidy(args.database, changed)


if __name__ == '__main__':
    raise SystemExit(main())
