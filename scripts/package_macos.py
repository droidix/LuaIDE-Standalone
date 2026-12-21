#!/usr/bin/env python3
"""Build and inspect a relocatable, ad-hoc signed macOS distribution."""
import argparse
from hashlib import sha256
from pathlib import Path
import plistlib
import re
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
RUNNERS = ('LuaIDERunner', 'LuaIDERunner-5.1', 'LuaIDERunner-5.2', 'LuaIDERunner-5.3', 'LuaIDERunner-5.4')
EXECUTABLES = ('LuaIDE', *RUNNERS)
PLUGINS = ('platforms/libqcocoa', 'platforms/libqoffscreen', 'styles/libqmacstyle',
           'imageformats/libqgif', 'imageformats/libqsvg', 'iconengines/libqsvgicon')
FRAMEWORKS = {'QtCore', 'QtGui', 'QtWidgets', 'QtSvg', 'QtSvgWidgets', 'QtXml'}


def run(*args):
    subprocess.run(args, check=True)


def output(*args):
    return subprocess.check_output(args, text=True)


def runtimes(binary):
    return re.findall(r'cmd LC_RPATH\s+cmdsize \d+\s+path (.+?) \(offset ', output('otool', '-l', binary))


def copy_notices(destination, qt):
    for name in ('LICENSE', 'LICENSE_APACHE2.TXT', 'LICENSE_MIT.TXT', 'THIRD_PARTY_NOTICES.md',
                 'docs/upstream-commit.txt', 'Code/3rdParty/*/LICENSE.txt',
                 'Code/Framework/AzCore/External/*/LICENSE',
                 'Code/Framework/AzQtComponents/AzQtComponents/Components/Fonts/Open_Sans/LICENSE.txt',
                 'third_party/licenses/*.txt'):
        for file in ROOT.glob(name):
            target = destination / file.relative_to(ROOT)
            target.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(file, target)
    for file in ('LICENSE', 'LGPL-3.0-only.txt', 'QT-NOTICE.TXT', 'sbom/qtbase-6.12.0.spdx', 'sbom/qtsvg-6.12.0.spdx'):
        target = destination / 'Qt' / file
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(qt / file, target)


def check_bundle(app):
    contents = app / 'Contents'
    libs = contents / 'Frameworks'
    qt = sorted(libs.glob('*.framework'))
    plugins = sorted((contents / 'PlugIns').rglob('*.dylib'))
    executables = [contents / 'MacOS' / name for name in EXECUTABLES]
    if {f.stem for f in qt} != FRAMEWORKS:
        raise ValueError(f'Unexpected framework set {qt}')
    expected = {contents / 'PlugIns' / (plugin + '.dylib') for plugin in PLUGINS}
    if set(plugins) != expected:
        raise ValueError(f'Unexpected plugin set {plugins}')
    for file in app.rglob('*'):
        if file.is_symlink() and (file.readlink().is_absolute() or not file.resolve(strict=True).is_relative_to(app.resolve())):
            raise ValueError(f'External link {file}')
    for binary in [*executables, *plugins, *(path / path.stem for path in qt)]:
        for path in runtimes(binary):
            if not path.startswith(('@executable_path/', '@loader_path/')):
                raise ValueError(f'Non-relocatable run path in {binary}: {path}')
        for entry in output('otool', '-L', binary).splitlines()[1:]:
            path = entry.strip().split(' (compatibility')[0]
            if path.startswith(('/System/Library/', '/usr/lib/')):
                continue
            if path.startswith('@rpath/') and (libs / path.removeprefix('@rpath/')).is_file():
                continue
            raise ValueError(f'Unresolved library in {binary}: {path}')
    for name in ('Resources/LuaIDE.icns', 'Resources/qt.conf', 'Resources/Licenses/THIRD_PARTY_NOTICES.md',
                 'Resources/Licenses/third_party/licenses/Lua-5.1-5.4.txt', 'Resources/Licenses/Code/3rdParty/lua/LICENSE.txt',
                 'Resources/Licenses/Qt/LGPL-3.0-only.txt', 'Resources/Licenses/third_party/licenses/GPL-3.0.txt'):
        if not (contents / name).is_file():
            raise ValueError(f'Missing {name}')
    run('codesign', '--verify', '--deep', '--strict', app)
    print('Verified six Qt frameworks, six plugins, library paths, internal symlinks, notices and code signatures')
    for executable in executables:
        print(executable.name, executable.stat().st_size, 'bytes')


def sign(item):
    run('codesign', '--force', '--sign', '-', '--timestamp=none', item)


def package(source, qt, destination):
    version = plistlib.loads((source / 'Contents/Info.plist').read_bytes())['CFBundleShortVersionString']
    name = f'LuaIDE-{version}-macOS-arm64'
    destination.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='package-', dir=destination) as work:
        folder = Path(work) / name
        app = folder / 'LuaIDE.app'
        contents = app / 'Contents'
        resources = contents / 'Resources'
        folder.mkdir()
        # Copy the release deliverables explicitly to exclude stale build or test files.
        for file in ('Info.plist', 'Resources/LuaIDE.icns', *('MacOS/' + binary for binary in EXECUTABLES)):
            (contents / file).parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(source / 'Contents' / file, contents / file)
        run(qt / 'bin/macdeployqt', app, '-no-plugins', '-no-codesign')
        for plugin in PLUGINS:
            relative = plugin + '.dylib'
            target = contents / 'PlugIns' / relative
            target.parent.mkdir(exist_ok=True, parents=True)
            shutil.copy2(qt / 'plugins' / relative, target)
            for path in runtimes(target):
                if path == '@loader_path/../../lib':
                    run('install_name_tool', '-rpath', path, '@loader_path/../../Frameworks', target)
            sign(target)
        (resources / 'qt.conf').write_text('[Paths]\nPlugins = PlugIns\n')
        copy_notices(resources / 'Licenses', qt)
        for framework in (contents / 'Frameworks').glob('*.framework'):
            sign(framework)
        for binary in RUNNERS:
            runner = contents / 'MacOS' / binary
            run('strip', '-x', runner)
            sign(runner)
        sign(app)
        check_bundle(app)
        shutil.copytree(ROOT / 'examples', folder / 'examples')
        shutil.copyfile(ROOT / 'docs/quick-start.md', folder / 'Getting Started.md')
        archive = Path(work) / (name + '.zip')
        run('ditto', '-c', '-k', '--keepParent', '--norsrc', folder, archive)
        digest = sha256(archive.read_bytes()).hexdigest()
        target = destination / archive.name
        archive.replace(target)
        (destination / (target.name + '.sha256')).write_text(f'{digest}  {target.name}\n')
        print(target, target.stat().st_size, 'bytes', digest)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('app', type=Path)
    parser.add_argument('qt', type=Path)
    parser.add_argument('output', type=Path)
    args = parser.parse_args()
    package(args.app.resolve(), args.qt.resolve(), args.output.resolve())
