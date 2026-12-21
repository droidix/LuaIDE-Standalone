#!/usr/bin/env python3
"""Check the actual ZIP, then optionally drive the GUI against its bundled runtime."""
import argparse
from hashlib import sha256
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import time

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'scripts'))
from package_macos import RUNNERS, check_bundle, run, runtimes, sign


def wait_for_ide(process, app):
    end = time.monotonic() + 12
    while time.monotonic() < end:
        if process.poll() is not None:
            raise RuntimeError(f'LuaIDE exited at startup with {process.returncode}')
        listing = subprocess.run(['/usr/sbin/lsof', '-nP', '-a', '-p', str(process.pid),
                                  '-iTCP', '-sTCP:LISTEN', '-Fn'], text=True, capture_output=True)
        if 'n127.0.0.1:6777' in listing.stdout.splitlines():
            listeners = [key[1:] for key in listing.stdout.splitlines() if key.startswith('n')]
            if listeners != ['127.0.0.1:6777']:
                raise RuntimeError(f'Unexpected listening addresses {listeners}')
            break
        time.sleep(0.1)
    else:
        raise RuntimeError(f'LuaIDE did not listen on loopback: {listing.stdout} {listing.stderr}')
    files = subprocess.check_output(['/usr/sbin/lsof', '-p', str(process.pid), '-Fn'], text=True)
    mapped = [Path(p[1:]).resolve() for p in files.splitlines() if p.startswith('n/') and '.framework/' in p
              and '/Qt' in p]
    if not any('QtWidgets.framework' in path.parts for path in mapped) or any(
            not path.is_relative_to(app.resolve()) for path in mapped):
        raise RuntimeError(f'Unexpected locations of mapped Qt frameworks {mapped}')
    print('Verified runtime Qt locations and loopback listener in production LuaIDE')


def smoke(app, env, folder, native_module):
    examples = app.parent / 'examples'
    ide = app / 'Contents/MacOS/LuaIDE'
    runner = ide.with_name('LuaIDERunner')
    probe = folder / 'debug version.lua'
    probe.write_text('print(_VERSION)\n')
    sessions = [
        (runner, [examples / 'hello.lua', 'package'], 'Hello, package!\n'),
        (runner, [examples / 'program.lua'], 'first\t24\t24\ncounter\t5\t7\n'),
    ]
    for name in RUNNERS:
        if name != runner.name:
            version = name.removeprefix('LuaIDERunner-')
            sessions.append((ide.with_name(name), [probe], f'Lua {version}\n'))
    with subprocess.Popen([ide], env=env, cwd=folder) as process:
        try:
            wait_for_ide(process, app)
            for binary, args, expected in sessions:
                result = subprocess.run([binary, '--debug', *args], env=env, cwd=folder,
                                        text=True, capture_output=True, timeout=22)
                if process.poll() is not None or result.returncode or result.stdout != expected:
                    raise RuntimeError(f'Packaged IDE status {process.returncode}, runner {result}')
                time.sleep(0.4)
            print(f'All {len(RUNNERS)} bundled runtimes debugged scripts in the unmodified packaged application')
        finally:
            if process.poll() is None:
                process.terminate()
                try:
                    process.wait(timeout=4)
                except subprocess.TimeoutExpired:
                    process.kill()
    module = [native_module.resolve()] if native_module else []
    subprocess.run([sys.executable, ROOT / 'tests/runner.py', runner, *module], env=env, cwd=folder, check=True)


def gui_tests(app, test_binary, env, folder):
    # Only the disposable copy receives the test driver and QtTest. Use the
    # very same packaged runner, platform plugins, frameworks and resources.
    driver = app / 'Contents/MacOS/LuaIDE'
    shutil.copy2(test_binary, driver)
    qt_lib, = runtimes(driver)
    test = app / 'Contents/Frameworks/QtTest.framework'
    # The SDK archive has materialized copies of the Current and Resources
    # symlinks. Recreate macOS's versioned framework layout for codesign.
    version = test / 'Versions/A'
    source = Path(qt_lib) / test.name / 'Versions/A'
    shutil.copytree(source / 'Resources', version / 'Resources')
    shutil.copy2(source / 'QtTest', version / 'QtTest')
    (test / 'Versions/Current').symlink_to('A')
    for file in ('QtTest', 'Resources'):
        (test / file).symlink_to('Versions/Current/' + file)
    run('install_name_tool', '-rpath', qt_lib, '@executable_path/../Frameworks', driver)
    sign(test)
    sign(app)
    run('codesign', '--verify', '--deep', '--strict', app)
    for mode in ('editor', 'close', 'folders', 'workspace', 'versions', 'version_debug', 'debugger', 'execution',
                 'output', 'program', 'live', 'busy', 'inspection', 'persistence', 'chunks'):
        subprocess.run([sys.executable, ROOT / 'tests/gui.py', driver, mode], env=env, cwd=folder, check=True)
        print('Verified packaged GUI', mode)


def verify(archive, test_binary, native_module):
    checksum = sha256(archive.read_bytes()).hexdigest()
    if archive.with_suffix('.zip.sha256').read_text().split() != [checksum, archive.name]:
        raise ValueError('ZIP checksum mismatch')
    with tempfile.TemporaryDirectory(prefix='LuaIDE package ') as temp:
        folder = Path(temp).resolve()
        run('ditto', '-x', '-k', archive, folder)
        app = folder / archive.stem / 'LuaIDE.app'
        check_bundle(app)
        env = dict(HOME=str(folder), CFFIXED_USER_HOME=str(folder), PATH='/usr/bin:/bin:/usr/sbin:/sbin',
                   TMPDIR=str(folder) + '/')
        if os.environ.get('QT_QPA_PLATFORM') == 'offscreen':
            env['QT_QPA_PLATFORM'] = 'offscreen'
        smoke(app, env, folder, native_module)
        if test_binary:
            env.setdefault('QT_QPA_PLATFORM', 'cocoa')
            gui_tests(app, test_binary, env, folder)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('archive', type=Path)
    parser.add_argument('--test-binary', type=Path)
    parser.add_argument('--native-module', type=Path)
    args = parser.parse_args()
    verify(args.archive.resolve(), args.test_binary, args.native_module)
