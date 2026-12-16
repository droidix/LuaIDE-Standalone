"""Run GUI checks with fresh application state, leaving installed settings alone."""
import os
from pathlib import Path
import shutil
import signal
import subprocess
import sys
import tempfile

with tempfile.TemporaryDirectory(prefix='LuaIDE GUI ') as folder:
    fixture = Path(folder) / 'Mixed Case (1).lua'
    examples = Path(__file__).resolve().parents[1] / 'examples'
    shutil.copyfile(examples / 'hello.lua', fixture)
    shutil.copytree(examples, Path(folder) / 'scripts')
    workspace = Path(folder) / 'working dir'
    workspace.mkdir()
    (workspace / 'marker').write_text('from working directory')
    (Path(folder) / 'scripts' / 'arguments.lua').write_text("""
local marker <close> = assert(io.open('marker'))
print(marker:read('a'), ...)
io.stderr:write('stderr from Lua')
""")
    env = dict(os.environ, HOME=folder, CFFIXED_USER_HOME=folder, LUAIDE_TEST_SCRIPT=str(fixture))
    env.setdefault('QT_QPA_PLATFORM', 'offscreen')
    env['LUAIDE_TEST_MODE'] = sys.argv[2] if len(sys.argv) > 2 else 'editor'
    with subprocess.Popen([sys.argv[1], str(fixture), '--forcestart'], env=env, cwd=folder,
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
