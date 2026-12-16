#!/usr/bin/env python3
"""Audit imported O3DE blobs, including resolved Git LFS objects."""
import argparse
import hashlib
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parents[1]
MANIFEST = ROOT / 'docs/upstream-files.tsv'
REVISION = ROOT / 'docs/upstream-commit.txt'


def tree(repository, ref):
    records = subprocess.check_output(['git', '-C', repository, 'ls-tree', '-r', '-z', ref])
    return {name.decode(): meta.split()[-1].decode() for meta, name in
            (entry.split(b'\t', 1) for entry in records.split(b'\0') if entry)}


def imported_paths():
    for folder in ('Code', 'Gems', 'Registry'):
        for path in (ROOT / folder).rglob('*'):
            if path.is_file():
                yield path.relative_to(ROOT).as_posix()
    yield from ('LICENSE', 'LICENSE_APACHE2.TXT', 'LICENSE_MIT.TXT', 'cmake/AzAutoGen.py')


def record(repository):
    revision = REVISION.read_text().strip()
    blobs = tree(repository, revision)
    rows = ['path\tupstream\tgit_blob\tsha256']
    for name in sorted(imported_paths()):
        source = 'LICENSE.txt' if name == 'LICENSE' else name
        if source not in blobs:
            continue
        raw = (repository / source).read_bytes()
        if hashlib.sha1(b'blob %d\0' % len(raw) + raw).hexdigest() != blobs[source]:
            raw = subprocess.check_output(['git', '-C', repository, 'cat-file', 'blob', blobs[source]])
        digest = hashlib.sha256(raw).hexdigest()
        if raw.startswith(b'version https://git-lfs'):
            digest = raw.splitlines()[1].decode().split(':')[1]
        rows.append('\t'.join((name, source, blobs[source], digest)))
    MANIFEST.write_text('\n'.join(rows) + '\n')


def audit(repository, ref):
    remote = tree(repository, ref) if repository else None
    changes = []
    missing = []
    for line in MANIFEST.read_text().splitlines()[1:]:
        name, source, blob, digest = line.split('\t')
        path = ROOT / name
        if path.is_symlink() or not path.is_file():
            missing.append(name)
            continue
        modified = hashlib.sha256(path.read_bytes()).hexdigest() != digest
        if modified:
            changes.append(name)
        if remote is not None and remote.get(source) != blob:
            print('review' if modified else 'upstream', 'changed' if source in remote else 'deleted', source)
    print(f'{len(changes)} local modifications')
    print('\n'.join(changes))
    if missing:
        raise SystemExit('Missing or linked files\n' + '\n'.join(missing))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('repository', nargs='?', type=Path)
    parser.add_argument('--ref', default='HEAD')
    parser.add_argument('--record', action='store_true', help='Regenerate the baseline from the pinned revision')
    args = parser.parse_args()
    if args.record:
        if not args.repository:
            parser.error('--record needs a repository')
        record(args.repository)
    audit(args.repository, args.ref)
