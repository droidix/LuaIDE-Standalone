"""Run GUI checks with fresh application state, leaving installed settings alone."""
import os
from pathlib import Path
import shutil
import signal
import socket
import subprocess
import sys
import tempfile


def launch(fixture, env):
    folders = [fixture.parent / 'scripts'] if env['LUAIDE_TEST_MODE'] == 'editor' else []
    with subprocess.Popen([sys.argv[1], *folders, str(fixture), '--forcestart'], env=env, cwd=fixture.parent,
                          start_new_session=True) as process:
        try:
            if process.wait(timeout=60):
                sys.exit(f'GUI executable exited with {process.returncode}')
        finally:
            if process.returncode != 0:
                try:
                    os.killpg(process.pid, signal.SIGKILL)
                except ProcessLookupError:
                    pass


with tempfile.TemporaryDirectory(prefix='LuaIDE GUI ') as folder:
    fixture = Path(folder) / 'Mixed Case (1).lua'
    examples = Path(__file__).resolve().parents[1] / 'examples'
    shutil.copyfile(examples / 'hello.lua', fixture)
    shutil.copytree(examples, Path(folder) / 'scripts')
    shutil.copyfile(Path(__file__).with_name('inspection.lua'), Path(folder) / 'scripts/inspection.lua')
    workspace = Path(folder) / 'working dir'
    workspace.mkdir()
    (workspace / 'marker').write_text('from working directory')
    (workspace / 'relative.lua').write_text('local answer = 41\nreturn answer + 1\n')
    (Path(folder) / 'scripts/chunks.lua').write_text(r'''local run = assert(load("local x = 4\nreturn x + 1", "=snippet"))
local n = dofile("relative.lua")
local value = run()
print(n, value)
''')
    (Path(folder) / 'scripts' / 'arguments.lua').write_text("""
local marker <close> = assert(io.open('marker'))
print(marker:read('a'), ...)
io.stderr:write('stderr from Lua')
""")
    env = dict(os.environ, HOME=folder, CFFIXED_USER_HOME=folder, LUAIDE_TEST_SCRIPT=str(fixture))
    env.setdefault('QT_QPA_PLATFORM', 'offscreen')
    env['LUAIDE_TEST_MODE'] = sys.argv[2] if len(sys.argv) > 2 else 'editor'
    if env['LUAIDE_TEST_MODE'] == 'busy':
        listener = socket.socket()
        listener.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        listener.bind(('127.0.0.1', 6777))
        listener.listen(1)
        listener.setblocking(False)
    launch(fixture, env)
    if env['LUAIDE_TEST_MODE'] == 'persistence':
        launch(fixture, dict(env, LUAIDE_TEST_MODE='restored'))
    if env['LUAIDE_TEST_MODE'] == 'busy':
        with listener:
            try:
                listener.accept()
            except BlockingIOError:
                pass
            else:
                raise AssertionError('Runner attempted to contact the other listener')
