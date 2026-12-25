"""Exercise update guards with disposable copies of the real executables."""
import argparse
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import time
import uuid

from McpProtocolTests import Client


def fixture(source, destination):
    destination.mkdir()
    copied = destination / source.name
    shutil.copy2(source, copied)
    if os.name == 'nt':
        for binary in source.parent.glob('*.dll'):
            shutil.copy2(binary, destination / binary.name)
    return copied


def await_file(path, process):
    deadline = time.monotonic() + 15
    while not path.is_file() and time.monotonic() < deadline:
        assert process.poll() is None, (path, process.returncode)
        time.sleep(.05)
    assert path.is_file(), path


def test_mcp(server, root):
    primary = fixture(server, root / 'first')
    separate = fixture(server, root / 'second')
    clients = [Client(primary), Client(primary), Client(separate)]
    try:
        for client in clients:
            client.initialize()
        gate = primary.parent / '.opendaw-update'
        gate.mkdir()
        for client in clients[:2]:
            assert client.process.wait(8) == 0
        denied = subprocess.run([primary], capture_output=True, timeout=5)
        assert denied.returncode == 75
        assert b'updated' in denied.stderr
        assert clients[2].call('ping')['result'] == {}
        gate.rmdir()
        restarted = Client(primary)
        try:
            restarted.initialize()
        finally:
            restarted.close()
        print('PASS two MCP connections close on the update gate, other installation stays online, restart succeeds')
    finally:
        for client in clients:
            client.close()


def test_gui(app, root):
    executable = fixture(app, root / 'gui')
    gate = executable.parent / '.opendaw-update'
    for mode in ('saved', 'song', 'soundfont'):
        profile = root / mode
        profile.mkdir()
        env = os.environ | {'OPENDAW_PROFILE_DIRECTORY': str(profile),
                            'OPENDAW_AI_PIPE_SUFFIX': 'update-test-' + uuid.uuid4().hex}
        with subprocess.Popen([executable, '--update-shutdown-test', mode], env=env) as process:
            try:
                await_file(profile / 'ready', process)
                gate.mkdir()
                if mode != 'saved':
                    time.sleep(2)
                    assert process.poll() is None, f'The app closed with a dirty {mode} project.'
                    (profile / 'save').touch()
                assert process.wait(12) == 0, mode
                extension = 'odsfproj' if mode == 'soundfont' else 'opendaw'
                assert (profile / f'qa.{extension}').stat().st_size > 0
                print(f'PASS application update shutdown with {mode} project')
            finally:
                if process.poll() is None:
                    process.kill()
                if gate.is_dir():
                    gate.rmdir()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--server', type=Path, required=True)
    parser.add_argument('--app', type=Path)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix='opendaw-update-') as name:
        root = Path(name)
        test_mcp(args.server.resolve(), root)
        if args.app:
            test_gui(args.app.resolve(), root)


if __name__ == '__main__':
    main()
