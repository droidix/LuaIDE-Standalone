#!/usr/bin/env python3
"""Measure source inventories against the pinned Git blobs and inspect a Release ZIP."""
import argparse
from collections import Counter
from hashlib import sha256
import json
from pathlib import Path
import subprocess
import zipfile

from package_macos import EXECUTABLES
from upstream import LFS, REVISION, ROOT, STANDALONE, manifest, original_files, tree

NATIVE = {'.c', '.cpp', '.cc', '.m', '.mm', '.h', '.hpp', '.hxx', '.inl'}
CODE = NATIVE | {'.cmake', '.py', '.lua', '.jinja', '.ui'}


def lines(data):
    return data.count(b'\n') + int(bool(data) and not data.endswith(b'\n'))


def delta(original, path):
    diff = subprocess.run(['git', 'diff', '--no-index', '--numstat', '--no-ext-diff', '--', '-', path],
                          input=original, stdout=subprocess.PIPE)
    if diff.returncode != 1:
        raise RuntimeError(f'Expected a modified file {path}')
    added, removed = diff.stdout.split(b'\t')[:2]
    return int(added), int(removed)


def measure(repository, build, package):
    pin = REVISION.read_text().strip()
    records = subprocess.check_output(['git', '-C', repository, 'ls-tree', '-r', '-l', '-z', pin])
    sizes = [r.partition(b'\t')[0].split()[3] for r in records.split(b'\0') if r]
    count = Counter()
    count['upstream_tree_entries'] = len(sizes)
    count['upstream_blob_bytes'] = sum(int(s) for s in sizes if s != b'-')
    baseline = tree(repository, pin)
    rows = manifest()
    blobs = original_files(repository, (row['git_blob'] for row in rows))
    lfs = set()
    for row in rows:
        path = ROOT / row['path']
        if baseline[row['upstream']] != row['git_blob']:
            raise ValueError(f'Incorrect upstream object for {path}')
        original = blobs[row['git_blob']]
        data = path.read_bytes()
        if original.startswith(LFS):
            digest = original.splitlines()[1].decode().removeprefix('oid sha256:')
            lfs.add(digest)
            count['lfs_paths'] += 1
            if sha256(data).hexdigest() != digest:
                raise ValueError(f'Unresolved or modified LFS object {path}')
            original = data
        if sha256(original).hexdigest() != row['sha256']:
            raise ValueError(f'Incorrect baseline digest for {path}')
        count['imported_files'] += 1
        count['tree_bytes'] += len(data)
        count['modified_files'] += int(original != data)
        if path.suffix in NATIVE:
            count['imported_native_files'] += 1
            count['original_native_lines'] += lines(original)
            count['current_native_lines'] += lines(data)
        if path.suffix in CODE:
            count['imported_code_files'] += 1
            count['original_code_lines'] += lines(original)
            if data != original:
                added, removed = delta(original, path)
                count['adaptation_lines_added'] += added
                count['original_lines_removed'] += removed
                if path.suffix in NATIVE:
                    count['native_lines_added'] += added
                    count['native_lines_removed'] += removed
    count['unique_lfs_objects'] = len(lfs)
    count['retained_native_lines'] = count['original_native_lines'] - count['native_lines_removed']
    count['retained_code_lines'] = count['original_code_lines'] - count['original_lines_removed']
    for name in STANDALONE.read_text().splitlines():
        path = ROOT / name
        data = path.read_bytes()
        count['standalone_files'] += 1
        count['tree_bytes'] += len(data)
        if path.suffix in CODE or path.name == 'CMakeLists.txt':
            count['new_file_code_lines'] += lines(data)
            category = name.partition('/')[0] if '/' in name else 'cmake'
            count['new_' + category + '_lines'] += lines(data)
    count['tree_files'] = count['imported_files'] + count['standalone_files']
    count['new_code_lines'] = count['new_file_code_lines'] + count['adaptation_lines_added']
    if build:
        for binary in EXECUTABLES:
            count[binary + '_build_bytes'] = (build / 'LuaIDE.app/Contents/MacOS' / binary).stat().st_size
    if package:
        count['zip_bytes'] = package.stat().st_size
        with zipfile.ZipFile(package) as archive:
            for binary in EXECUTABLES:
                info = archive.getinfo(package.stem + '/LuaIDE.app/Contents/MacOS/' + binary)
                count[binary + '_packaged_bytes'] = info.file_size
            count['app_payload_bytes'] = sum(entry.file_size for entry in archive.infolist()
                                             if '/LuaIDE.app/' in entry.filename)
    return {'upstream_revision': pin, **count}


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('repository', type=Path, help='Upstream Git repository containing the pinned revision')
    parser.add_argument('--build', type=Path)
    parser.add_argument('--package', type=Path)
    args = parser.parse_args()
    print(json.dumps(measure(args.repository, args.build, args.package), indent=2, sort_keys=True))
