"""Exercise a real script context in the same process image that the IDE launches."""
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

runner = Path(sys.argv[1]).resolve()
examples = Path(__file__).resolve().parents[1] / 'examples'


def execute(*args, code=0, **kwargs):
    result = subprocess.run([runner, *args], text=True, capture_output=True, timeout=5, **kwargs)
    if result.returncode != code:
        raise AssertionError((args, result.returncode, result.stdout, result.stderr))
    return result


assert execute(examples / 'hello.lua', 'world!').stdout == 'Hello, world!!\n'
with tempfile.TemporaryDirectory(prefix='LuaIDE test ') as tmp:
    root = Path(tmp)
    entry = root / '-Mein Stück.lua'
    (root / 'input.txt').write_text('from cwd')
    entry.write_text("""#!/usr/bin/env LuaIDERunner
assert(_VERSION == "Lua 5.5" and os.execute and os.rename and package.loadlib)
assert(unknownGlobal == nil and arg[-1]:match('LuaIDERunner$'))
assert(arg[0]:match('Mein Stück.lua$') and arg[2] == '--debug')
assert(utf8.len(arg[1]) == 6 and select('#', ...) == 3 and select(3, ...) == '')
local f <close> = assert(io.open('input.txt'))
print(f:read('a'), ...)
io.stderr:write("stderr capture")
""")
    result = execute('--cwd', root, '--', entry.name, 'Él ise', '--debug', '')
    assert result.stdout == 'from cwd\tÉl ise\t--debug\t\n' and result.stderr == 'stderr capture', result
    assert execute(examples / 'program.lua', cwd=root).stdout == 'first\t24\t24\ncounter\t5\t7\n'
    if len(sys.argv) > 2:
        shutil.copy2(sys.argv[2], root / 'luaide_test.so')
        entry.write_text('print(require("luaide_test").add(17, 25))')
        assert execute(entry, cwd=examples).stdout == '42\n'
    execute('--cwd', root / 'missing', entry, code=2)
    execute(root / 'missing.lua', code=2)
    execute('--unknown', code=2)
    execute(code=2)
    entry.write_text('os.exit(7)')
    execute(entry, code=7)

    # Both Lua frames have identical short_src values. Keep their individual
    # paths and the caller after the tail-call and skipped-frame markers.
    shared = 'long module directory ' * 3 + 'name/fault.lua'
    left, right = (root / side / shared for side in ('left', 'right'))
    for file in (left, right):
        file.parent.mkdir(parents=True)
    left.write_text('return function(fn)\n  fn()\nend\n')
    right.write_text('return function()\n  error("nested failure")\nend\n')
    entry.write_text('''local left, right = dofile(arg[1]), dofile(arg[2])
local function recurse(n)
  if n == 0 then return left(right) end
  recurse(n-1)
end
recurse(35)
''')
    trace = execute(entry, left, right, code=1).stderr
    assert f'{right}:2: nested failure' in trace and f'{right}:2: in ' in trace, trace
    assert f'{left}:2: in ' in trace and 'tail calls' in trace and 'skipping' in trace, trace
    assert trace.rstrip().endswith(f'{entry}:6: in main chunk'), trace

syntax = execute(examples / 'syntax-error.lua', code=1)
assert 'syntax-error.lua:' in syntax.stderr and '<eof>' in syntax.stderr, syntax
runtime = execute(examples / 'runtime-error.lua', code=1)
assert 'intentional runtime error' in runtime.stderr and 'stack traceback:' in runtime.stderr, runtime
assert 'runtime-error.lua:2:' in runtime.stderr and 'runtime-error.lua:4:' in runtime.stderr, runtime
