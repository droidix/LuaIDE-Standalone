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
    if env['LUAIDE_TEST_MODE'] == 'version_debug':
        fixture.write_text(fixture.read_text() + 'local change = 3\nprint(change, _VERSION)\n')
    if env['LUAIDE_TEST_MODE'] == 'output':
        scripts = Path(folder) / 'scripts'
        (scripts / 'trace.lua').write_text('-- entry\n\ndofile("Caller ü.lua")\n')
        # Lua abbreviates the whole parent directory out of a long chunk name.
        module = 'modules/' + 'nested/' * 9 + 'broken.lua'
        (scripts / module).parent.mkdir(parents=True)
        (scripts / module).write_text('''local function ready()
  return false
end
return function()
  if not ready() then
    error("module failed")
  end
end
''')
        (workspace / 'broken.lua').write_text('-- unrelated file with the same name\n')
        (workspace / 'Caller ü.lua').write_text(
            f'local fail = require("{module[:-4].replace("/", ".")}")\n\n\nfail()\n')
        env['LUAIDE_TEST_MODULE'] = 'scripts/' + module
        (scripts / 'import.lua').write_text('require("modules.invalid")\n')
        (scripts / 'modules/invalid.lua').write_text('-- bad module\nlocal n = )\n')
        (workspace / 'gone.lua').write_text('-- moved after the run\n')
        (scripts / 'gone.lua').write_text('-- same name in the new workspace\n')
        (scripts / 'stream.lua').write_text(r'''io.write(string.rep("ordinary text\n", 5100))
local _, message = pcall(dofile, (arg[0]:gsub("stream.lua$", "modules/invalid.lua")))
print(message)
io.write('missing.lua:3: unavailable\n[string "chunk"]:4: in main chunk\n')
io.write("gone.lua:1: in main chunk\n")
io.write("Caller ")
local deadline = os.clock() + 5
repeat
  local f = io.open("continue")
  if f then f:close() break end
until os.clock() >= deadline
io.write("ü.lua:4: in main chunk\n")
''')
    if env['LUAIDE_TEST_MODE'] == 'workspace':
        def step(name, *paths):
            print('Workspace check', name, flush=True)
            # Neither the process directory nor HOME is the loose script's directory.
            launch(dict(env, LUAIDE_WORKSPACE_STEP=name), home / 'scripts', *paths)

        home = Path(folder)
        project = home / 'one/Map'
        (project / 'src/lib').mkdir(parents=True)
        (project / 'src/lib/init.lua').write_text('return 1\n')
        (project / 'entry.lua').write_text('print("project", ...)\n')
        (home / 'alias').symlink_to(project, target_is_directory=True)
        loose = workspace / 'loose.lua'
        loose.write_text('local f = assert(io.open("marker"))\nprint(f:read("*a"), #arg)\n')
        step('fresh')
        step('switch')
        step('restored')
        project.rename(home / 'offline')
        step('unavailable', loose)
        step('cleared')
        step('closed')
        step('no-restore')
        step('explicit', project, loose)
        step('no-tabs')
        sys.exit(0)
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

        def open_dialog(expected, script='', *, argument=None, recent='', root=''):
            options = dict(env, LUAIDE_TEST_OPEN_DIR=str(expected), LUAIDE_TEST_SCRIPT=str(script),
                           LUAIDE_TEST_RECENT=str(recent), LUAIDE_TEST_PROJECT=str(root))
            launch(options, '/', *([argument] if argument else []))

        open_dialog(folder)
        settings.write_text(f'[workspace]\nfolder={workspace}\n')
        open_dialog(folder, fixture)
        open_dialog(folder, workspace / 'relative.lua')
        open_dialog(workspace)
        open_dialog(folder, argument=fixture)
        open_dialog(workspace, recent=workspace / 'relative.lua')
        project = fixture.parent / 'scripts'
        # Upgrade an explicit projectFolder and normalize its history entry.
        alias = fixture.parent / 'project alias'
        alias.symlink_to(project, target_is_directory=True)
        settings.write_text(f'[workspace]\nprojectFolder={alias}\n')
        open_dialog(project, fixture, root=project)
        open_dialog(project, root=project)
        # An intentional selection of / still counts as a project.
        open_dialog('/', fixture, argument='/', root='/')
        open_dialog('/', root='/')
        sys.exit(0)
    folders = []
    if env['LUAIDE_TEST_MODE'] == 'editor':
        folders.append(fixture.parent / 'scripts')
    elif env['LUAIDE_TEST_MODE'] in ('execution', 'output', 'program', 'persistence', 'chunks'):
        # These cases configure project-relative entries and working directories.
        folders.append(fixture.parent)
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
