#!/usr/bin/env python3
"""Index the dependency files and Apple linker maps from an actual Ninja build."""
from collections import Counter, defaultdict
from pathlib import Path
import argparse
import csv
import json
import re
import subprocess
import xml.etree.ElementTree as ET

from package_macos import EXECUTABLES

ROOT = Path(__file__).resolve().parents[1]
SYSTEM = ('/Applications/Xcode', '/Library/Developer/', '/System/Library/', '/usr/lib/', '/usr/include/')


def link_objects(path):
    objects = set()
    with path.open(errors='replace') as source:
        for line in source:
            if line.startswith('# Sections:'):
                break
            if match := re.match(r'^\[ *\d+\] (.*)$', line):
                objects.add(match[1])
    return objects


def collect(build, report):
    maps = {target: link_objects(build / (target + '.map')) for target in EXECUTABLES}
    for target, objects in maps.items():
        archives = Counter(o.split('.a(')[0] for o in objects if '.a(' in o)
        print(target, 'archive members', dict(sorted(archives.items())))
    commands = json.loads((build / 'compile_commands.json').read_text())
    compiled = defaultdict(set)
    units = {}
    users = defaultdict(set)
    inputs = defaultdict(set)
    unexpected = set()
    source_root, build_root = str(ROOT) + '/', str(build) + '/'

    def classify(filename):
        if filename.startswith(build_root):
            return '$build/' + filename[len(build_root):]
        if filename.startswith(source_root):
            return filename[len(source_root):]
        if not filename.startswith(SYSTEM):
            unexpected.add(filename)
        return ''

    for command in commands:
        obj = command['output']
        target = obj.split('.dir/')[0].split('/')[-1]
        name = classify(command['file'])
        archive = f'lib{target}.a({Path(obj).name})'
        compiled[name].update(app for app in EXECUTABLES if obj in maps[app] or archive in maps[app])
        units[obj] = (target, name)

    # Filter stale entries for previous build configurations using compile_commands.
    with subprocess.Popen(['ninja', '-C', build, '-t', 'deps'], stdout=subprocess.PIPE, text=True) as ninja:
        current = None
        for line in ninja.stdout:
            if not line.startswith('    '):
                current = units.get(line.partition(': #deps ')[0])
            elif current:
                target, unit = current
                file = line.strip()
                if not file.startswith('/'):
                    file = str((build / file).resolve())
                name = classify(file)
                if name:
                    users[name].add(target)
                    inputs[unit].add(name)
    if ninja.returncode or not users:
        raise SystemExit('Expected a populated Ninja dependency log')
    if missing := set(compiled) - set(inputs):
        raise SystemExit('Missing compiler dependency records\n' + '\n'.join(sorted(missing)))
    if unexpected:
        raise SystemExit('Unexpected compiler input(s)\n' + '\n'.join(sorted(unexpected)))
    print(len(commands), 'compilations,', len(users), 'distinct project, generated and external inputs')
    with (build / 'compiler-inputs.json').open('w') as out:
        json.dump({key: sorted(value) for key, value in sorted(inputs.items())}, out, indent=1)
        out.write('\n')

    with (ROOT / 'docs/upstream-files.tsv').open() as source:
        names = [row['path'] for row in csv.DictReader(source, delimiter='\t')]
    resources = defaultdict(set)
    resources['Code/Tools/LuaIDE/Source/Editor/hex_lua.ico'].add('LuaIDE.icns')
    for name in names:
        path = ROOT / name
        if path.suffix == '.qrc':
            for node in ET.parse(path).iter('file'):
                item = (path.parent / node.text).resolve()
                if not item.is_file():
                    raise SystemExit(f'Missing resource {item}')
                resources[item.relative_to(ROOT).as_posix()].add(path.name)

    categories = Counter()
    with report.open('w', newline='') as out:
        rows = csv.writer(out, delimiter='\t', lineterminator='\n')
        rows.writerow(('path', 'role', 'consumers', 'link_map'))
        for name in names:
            path = Path(name)
            consumers = users[name]
            if name in compiled:
                role = 'compiled'
            elif consumers:
                role = 'included'
            elif name in resources:
                role = 'resource'
                consumers = resources[name]
            elif path.suffix in ('.ui', '.qrc'):
                role = 'Qt generator'
            elif path.suffix in ('.jinja', '.xml', '.py'):
                role = 'packet generator'
            elif path.name.startswith(('LICENSE', 'PackageInfo')):
                role = 'attribution'
            elif any(word in name.lower() for word in ('/linux/', '/windows/', '_win.', '_linux.', '_sse.', '_scalar.', '/unimplemented/', '.rc', '.ico', '.natvis')):
                role = 'other platform'
            elif path.suffix == '.cmake':
                role = 'build manifest'
            else:
                role = 'unobserved'
            categories[role] += 1
            rows.writerow((name, role, ','.join(sorted(consumers)) or '-', ','.join(sorted(compiled.get(name, ()))) or '-'))
    print(len(names), 'imported paths', dict(sorted(categories.items())))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('build', type=Path)
    parser.add_argument('--report', type=Path, help='TSV output, defaults to the build directory')
    args = parser.parse_args()
    collect(args.build.resolve(), args.report or args.build / 'dependency-files.tsv')
