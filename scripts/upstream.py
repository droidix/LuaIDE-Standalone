#!/usr/bin/env python3
"""Audit the import, compare a candidate O3DE tree or regenerate the pinned inventories."""
import argparse
import csv
from hashlib import sha256
import io
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parents[1]
MANIFEST = ROOT / 'docs/upstream-files.tsv'
REVISION = ROOT / 'docs/upstream-commit.txt'
MODIFIED = ROOT / 'docs/modified-upstream.tsv'
STANDALONE = ROOT / 'docs/standalone-files.txt'
LFS = b'version https://git-lfs.github.com/spec/v1'


def tree(repository, ref):
    records = subprocess.check_output(['git', '-C', repository, 'ls-tree', '-r', '-z', ref])
    return {name.decode(): meta.split()[-1].decode() for meta, name in
            (entry.split(b'\t', 1) for entry in records.split(b'\0') if entry)}


def original_files(repository, blobs):
    # Read Git objects, so changes in the upstream worktree, smudging state
    # and the currently checked-out branch cannot change a pinned baseline.
    keys = list(dict.fromkeys(blobs))
    result = subprocess.run(['git', '-C', repository, 'cat-file', '--batch'],
                            input=('\n'.join(keys) + '\n').encode(), stdout=subprocess.PIPE, check=True)
    stream = io.BytesIO(result.stdout)
    files = {}
    for key in keys:
        header = stream.readline().split()
        if len(header) != 3 or header[0].decode() != key or header[1] != b'blob':
            raise ValueError(f'Missing upstream blob {key}')
        files[key] = stream.read(int(header[2]))
        if stream.read(1) != b'\n':
            raise ValueError(f'Truncated blob {key}')
    return files


def imported_paths():
    for folder in ('Code', 'Gems', 'Registry'):
        for path in (ROOT / folder).rglob('*'):
            if path.is_file() and path.name != '.DS_Store':
                yield path.relative_to(ROOT).as_posix()
    yield from ('LICENSE', 'LICENSE_APACHE2.TXT', 'LICENSE_MIT.TXT', 'cmake/AzAutoGen.py')


def record(repository):
    revision = REVISION.read_text().strip()
    blobs = tree(repository, revision)
    sources = {name: 'LICENSE.txt' if name == 'LICENSE' else name for name in sorted(imported_paths())}
    if absent := sorted(set(sources.values()) - blobs.keys()):
        raise SystemExit('Missing from pinned upstream tree\n' + '\n'.join(absent))
    files = original_files(repository, (blobs[source] for source in sources.values()))
    rows = ['path\tupstream\tgit_blob\tsha256']
    for name, source in sources.items():
        raw = files[blobs[source]]
        digest = sha256(raw).hexdigest()
        if raw.startswith(LFS):
            digest = raw.splitlines()[1].decode().removeprefix('oid sha256:')
            if sha256((ROOT / name).read_bytes()).hexdigest() != digest:
                raise SystemExit(f'Need resolved LFS content for {name} ({digest})')
        rows.append('\t'.join((name, source, blobs[source], digest)))
    MANIFEST.write_text('\n'.join(rows) + '\n')


def manifest():
    with MANIFEST.open() as handle:
        return list(csv.DictReader(handle, delimiter='\t'))


def standalone_paths(imports):
    if (ROOT / '.git').exists():
        paths = subprocess.check_output(['git', '-C', ROOT, 'ls-files', '--cached', '--others',
                                         '--exclude-standard', '-z']).decode().split('\0')
        return sorted(({p for p in paths if p and (ROOT / p).is_file()} |
                       {MODIFIED.relative_to(ROOT).as_posix(), STANDALONE.relative_to(ROOT).as_posix()}) - imports)
    # git archive intentionally has no Git metadata.
    return STANDALONE.read_text().splitlines()


def audit(repository=None, ref='HEAD', write_lists=False, check=False):
    remote = tree(repository, ref) if repository else None
    changes, names, errors = {}, set(), []
    for row in manifest():
        name, source, blob, digest = (row[k] for k in ('path', 'upstream', 'git_blob', 'sha256'))
        path = ROOT / name
        if name in names:
            errors.append(f'Duplicate imported file {name}')
        names.add(name)
        if path.is_symlink() or not path.is_file() or not path.resolve().is_relative_to(ROOT):
            errors.append(f'Missing or linked import {name}')
            continue
        data = path.read_bytes()
        if data.startswith(LFS):
            errors.append(f'Unresolved LFS pointer {name}')
        local = sha256(data).hexdigest()
        if local != digest:
            changes[name] = local
        if remote is not None and remote.get(source) != blob:
            print('review' if name in changes else 'upstream', 'changed' if source in remote else 'deleted', source)
    for path in sorted(set(imported_paths()) - names):
        errors.append(f'Unrecorded import {path}')
    if write_lists or check:
        files = standalone_paths(names)
        for file in files:
            path = ROOT / file
            if path in (MODIFIED, STANDALONE) and write_lists:
                continue
            if path.is_symlink() or not path.is_file() or not path.resolve().is_relative_to(ROOT):
                errors.append(f'Missing or linked standalone file {file}')
        inventories = {STANDALONE: '\n'.join(files) + '\n',
                       MODIFIED: 'path\tsha256\n' + ''.join(f'{k}\t{v}\n' for k, v in sorted(changes.items()))}
        for inventory, content in inventories.items():
            if write_lists and not errors:
                inventory.write_text(content)
            elif not inventory.exists() or inventory.read_text() != content:
                errors.append(f'Out of date {inventory.name}')
    print(f'{len(names)} imported files, {len(changes)} local modifications')
    if not check:
        print('\n'.join(changes))
    if errors:
        raise SystemExit('\n'.join(errors))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('repository', nargs='?', type=Path, help='Optional upstream Git checkout')
    parser.add_argument('--ref', default='HEAD', help='Candidate upstream revision to compare, defaults to HEAD')
    parser.add_argument('--record', action='store_true', help='Regenerate the baseline from docs/upstream-commit.txt')
    flags = parser.add_mutually_exclusive_group()
    flags.add_argument('--write-lists', action='store_true', help='Refresh the adaptation and standalone file lists')
    flags.add_argument('--check', action='store_true', help='Fail if inventory, local import hashes or files differ')
    args = parser.parse_args()
    if args.record:
        if not args.repository:
            parser.error('--record needs a repository')
        record(args.repository)
    audit(args.repository, args.ref, args.write_lists, args.check)
