"""Run GUI checks with fresh application state, leaving installed settings alone."""
import os
from pathlib import Path
import shutil
import signal
import socket
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET


def application_profile(home):
    return Path(home) / 'Library/Application Support/LuaIDE' / (Path(sys.argv[1]).name + '_app.xml')


def launch(env, cwd, *paths):
    with subprocess.Popen([sys.argv[1], *paths], env=env, cwd=cwd,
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
    # A secondary instance can exit successfully without ever running the GUI checks.
    if not application_profile(env['HOME']).is_file():
        sys.exit('LuaIDE exited without creating its application profile')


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
    env = dict(os.environ, HOME=folder, CFFIXED_USER_HOME=folder, TMPDIR=folder + '/', LUAIDE_TEST_SCRIPT=str(fixture))
    env.setdefault('QT_QPA_PLATFORM', 'offscreen')
    env['LUAIDE_TEST_MODE'] = sys.argv[2] if len(sys.argv) > 2 else 'editor'
    if env['LUAIDE_TEST_MODE'] == 'busy':
        listener = socket.socket()
        listener.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        listener.bind(('127.0.0.1', 6777))
        listener.listen(1)
        listener.setblocking(False)
    if env['LUAIDE_TEST_MODE'] == 'folders':
        # Earlier Finder launches saved the process working directory as a project.
        settings = Path(folder) / 'Library/Application Support/LuaIDE/O3DE/LuaIDE.ini'
        settings.parent.mkdir(parents=True)
        settings.write_text('[workspace]\nfolder=/\n')

        def open_dialog(expected, script='', *, argument=None, recent=''):
            options = dict(env, LUAIDE_TEST_OPEN_DIR=str(expected), LUAIDE_TEST_SCRIPT=str(script),
                           LUAIDE_TEST_RECENT=str(recent))
            launch(options, '/', *([argument] if argument else []))

        open_dialog(folder, fixture)
        open_dialog(folder, workspace / 'relative.lua')
        open_dialog(workspace)
        open_dialog(folder, argument=fixture)
        open_dialog(workspace, recent=workspace / 'relative.lua')
        project = fixture.parent / 'scripts'
        open_dialog(project, fixture, argument=project)
        open_dialog(project)
        # An intentional selection of / still counts as a project.
        open_dialog('/', fixture, argument='/')
        open_dialog('/')
        sys.exit(0)
    folders = [fixture.parent / 'scripts'] if env['LUAIDE_TEST_MODE'] == 'editor' else []
    launch(env, fixture.parent, *folders, fixture)
    if env['LUAIDE_TEST_MODE'] == 'persistence':
        # Older profiles serialized the entire application entity, including
        # engine services that the standalone editor no longer creates.
        profile = application_profile(folder)
        entity = ET.parse(profile)
        components = entity.find(".//Class[@field='Components']")
        legacy = {
            'AssetManagerComponent': '{D5A73BCC-0098-4D1E-8FE4-C86101E374AC}',
            'StreamerComponent': '{DA47D715-2710-49E2-BC94-EF81C311D89C}',
            'AZ::TaskGraphSystemComponent': '{5D56B829-1FEB-43D5-A0BD-E33C0497EFE2}',
            'AZ::JobManagerComponent': '{CAE3A025-FAC9-4537-B39E-0A800A2326DF}',
            'LocalFileSCComponent': '{5AE6565F-046D-42F4-8E95-77C163A98420}',
        }
        for name, type_id in legacy.items():
            ET.SubElement(components, 'Class', name=name, field='element', type=type_id,
                          version='0' if name == 'LocalFileSCComponent' else '1')
        entity.write(profile, encoding='utf-8')
        launch(dict(env, LUAIDE_TEST_MODE='restored'), fixture.parent, fixture)
        saved = {item.get('type') for item in ET.parse(profile).find(".//Class[@field='Components']")}
        if saved.intersection(legacy.values()):
            raise AssertionError('Obsolete services persisted after upgrade')
    if env['LUAIDE_TEST_MODE'] == 'busy':
        with listener:
            try:
                listener.accept()
            except BlockingIOError:
                pass
            else:
                raise AssertionError('Runner attempted to contact the other listener')
