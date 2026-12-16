"""Run GUI checks with fresh application state, leaving installed settings alone."""
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

with tempfile.TemporaryDirectory(prefix='LuaIDE GUI ') as folder:
    fixture = Path(folder) / 'Mixed Case.lua'
    shutil.copyfile(Path(__file__).resolve().parents[1] / 'examples/hello.lua', fixture)
    env = dict(os.environ, HOME=folder, CFFIXED_USER_HOME=folder, LUAIDE_TEST_SCRIPT=str(fixture))
    env.setdefault('QT_QPA_PLATFORM', 'offscreen')
    result = subprocess.run([sys.argv[1], str(fixture), '--forcestart'], env=env, cwd=folder, timeout=30)
    if result.returncode:
        sys.exit(f'GUI executable exited with {result.returncode}')
