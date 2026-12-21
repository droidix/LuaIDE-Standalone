#!/usr/bin/env python3
"""Rebuild Git HEAD in a new directory with macOS read access to the original trees denied."""
import argparse
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

from package_macos import EXECUTABLES

ROOT = Path(__file__).resolve().parents[1]


def check_build_paths(build, denied):
    # Apple link maps contain raw string literals including Lua's non-UTF-8
    # bytecode signature. Scan paths without decoding or skipping any bytes.
    for file in ('CMakeCache.txt', 'build.ninja', 'compile_commands.json', *(binary + '.map' for binary in EXECUTABLES)):
        data = (build / file).read_bytes()
        for path in denied:
            if bytes(path) + b'/' in data:
                raise RuntimeError(f'Found {path} in {file}')
    print('Verified CMake, Ninja, compiler and linker paths', flush=True)


def verify(work, upstream):
    source, home = work / 'source', work / 'home'
    source.mkdir()
    home.mkdir()
    revision = subprocess.check_output(['git', 'rev-parse', 'HEAD'], cwd=ROOT, text=True).strip()
    print(f'Exporting {revision} to {source}', flush=True)
    with subprocess.Popen(['git', 'archive', revision], cwd=ROOT, stdout=subprocess.PIPE) as archive:
        subprocess.run(['/usr/bin/tar', '-xf', '-'], cwd=source, stdin=archive.stdout, check=True)
    if archive.returncode:
        raise RuntimeError('Git archive failed')
    for path in source.rglob('*'):
        if path.is_symlink():
            raise ValueError(f'Unexpected symlink in source archive {path}')

    denied = [ROOT]
    if upstream:
        denied.append(upstream.resolve(strict=True))
    profile = '(version 1)(allow default)' + ''.join(
        f'(deny file-read* (subpath (param "denied{i}")))' for i in range(len(denied)))
    sandbox = ['/usr/bin/sandbox-exec']
    for i, path in enumerate(denied):
        sandbox.extend(['-D', f'denied{i}={path}'])
    sandbox.extend(['-p', profile])
    venv = work / 'tools'
    env = dict(PATH=f'{venv}/bin:/usr/bin:/bin:/usr/sbin:/sbin', HOME=str(home), CFFIXED_USER_HOME=str(home),
               TMPDIR=str(work) + '/', QT_QPA_PLATFORM='cocoa')

    def run(*command):
        print('+', *command, flush=True)
        subprocess.run([*sandbox, *command], env=env, cwd=source, check=True)

    interpreter = Path(sys.executable).resolve()
    for denied_root in denied:
        marker = next(path for path in (denied_root / 'LICENSE', denied_root / 'LICENSE.txt') if path.is_file())
        run(interpreter, '-c', """import pathlib, sys
try:
    pathlib.Path(sys.argv[1]).read_bytes()
except PermissionError:
    print('Verified read denial', sys.argv[1])
else:
    raise RuntimeError('Read should have failed')
""", marker)

    run(interpreter, 'scripts/upstream.py', '--check')
    run(interpreter, '-m', 'venv', venv)
    run('python3', '-m', 'pip', 'install', '--disable-pip-version-check', '-r', 'scripts/requirements.txt')
    run('cmake', '--preset', 'release', '-DLUAIDE_LINK_MAPS=ON')
    run('cmake', '--build', '--preset', 'release')
    check_build_paths(source / 'build', denied)
    run('ctest', '--preset', 'release')
    run('python3', 'scripts/dependency_report.py', 'build')
    run('cmake', '--build', 'build', '--target', 'verify_package')
    print('Verified a standalone build, applications and package from', revision, flush=True)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--deny-upstream', type=Path, help='Path of the original O3DE checkout, if present')
    parser.add_argument('--keep', type=Path, help='Retain the build and ZIP under this new directory')
    args = parser.parse_args()
    if not shutil.which('sandbox-exec') or sys.platform != 'darwin':
        parser.error('Requires the macOS sandbox-exec utility')
    if args.keep:
        work = args.keep.resolve()
        if work.is_relative_to(ROOT):
            parser.error('--keep must be outside the repository')
        work.mkdir()
        verify(work, args.deny_upstream)
    else:
        with tempfile.TemporaryDirectory(prefix='LuaIDE independent ') as folder:
            verify(Path(folder).resolve(), args.deny_upstream)
