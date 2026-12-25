"""Install and update a disposable dpkg root with running package binaries."""
import argparse
import errno
import json
import os
from pathlib import Path
import signal
import subprocess
import tarfile
import tempfile
import time

from McpProtocolTests import Client


def install(root, package, authorized=False, background=False):
    env = os.environ | {'OPENDAW_STOP_PROCESSES': str(int(authorized))}
    command = ['fakeroot', 'dpkg', f'--root={root}', '--force-script-chrootless',
               '--force-depends', '-i', str(package)]
    if background:
        return subprocess.Popen(command, env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                start_new_session=True, text=True)
    return subprocess.run(command, env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                          start_new_session=True, text=True, timeout=90)


def check_install(root, version):
    payload = root / 'opt/opendaw'
    assert json.loads((payload / 'BUILD_INFO.json').read_text())['productVersion'] == version
    assert not (payload / '.opendaw-update').exists()
    assert os.access(payload / 'OpenDAW-MCP-Server', os.X_OK)
    subprocess.run(['sha256sum', '--quiet', '--strict', '-c', 'SHA256SUMS.txt'], cwd=payload, check=True)
    return payload


def initialize_db(root):
    state = root / 'var/lib/dpkg'
    state.mkdir(parents=True)
    (state / 'status').touch()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('baseline', type=Path)
    parser.add_argument('full', type=Path)
    parser.add_argument('update', type=Path)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix='opendaw-dpkg-update-') as name:
        temporary = Path(name)
        clean, upgrade = temporary / 'clean', temporary / 'upgrade'
        for root in (clean, upgrade):
            initialize_db(root)
        with tarfile.open(args.update.resolve()) as archive:
            archive.extractall(temporary / 'update', filter='data')
        update, = (temporary / 'update').rglob('opendaw_1.0.1_amd64.deb')

        installed = install(clean, args.full.resolve())
        assert installed.returncode == 0, installed.stdout
        unrelated = check_install(clean, '1.0.1')
        installed = install(upgrade, args.baseline.resolve())
        assert installed.returncode == 0, installed.stdout
        payload = check_install(upgrade, '1.0.0')
        (payload / 'local-user.keep').write_text('private test data')

        server = payload / 'OpenDAW-MCP-Server'
        first, second, foreign = Client(server), Client(server), Client(unrelated / server.name)
        scanner = None
        try:
            for client in (first, second, foreign):
                client.initialize()
            rejected = install(upgrade, update)
            assert rejected.returncode and 'no interactive confirmation' in rejected.stdout, rejected.stdout
            assert first.call('ping')['result'] == {}
            assert second.call('ping')['result'] == {}
            check_install(upgrade, '1.0.0')

            scanner = subprocess.Popen([payload / 'OpenDAWPluginScanner', str(temporary / 'missing.vst3'),
                                        str(temporary / 'scanner-result.xml'), 'update-qa'],
                                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            # Keep the actual scanner alive even if its discovery would finish
            # before dpkg reaches the update barrier.
            scanner.send_signal(signal.SIGSTOP)
            pending = install(upgrade, update, authorized=True, background=True)
            blocked = False
            try:
                deadline = time.monotonic() + 15
                while pending.poll() is None and time.monotonic() < deadline:
                    if (payload / '.opendaw-update').is_dir():
                        try:
                            subprocess.run([server, '--version'], capture_output=True, timeout=3)
                        except PermissionError as error:
                            assert error.errno == errno.EACCES
                            blocked = True
                            break
                    time.sleep(.025)
                output, _ = pending.communicate(timeout=90)
                assert pending.returncode == 0, output
            finally:
                if pending.poll() is None:
                    pending.kill()
                    pending.wait()
            check_install(upgrade, '1.0.1')
            assert blocked, 'The legacy binary never encountered the execution barrier.'
            assert first.process.poll() is not None and second.process.poll() is not None
            assert scanner.wait(5) == -signal.SIGKILL
            assert (payload / 'local-user.keep').read_text() == 'private test data'
            assert foreign.call('ping')['result'] == {}
            print('PASS Linux legacy upgrade with two MCP helpers and a blocked scanner, refusal without consent, restart lock and separate installation')

            restarted = Client(server)
            try:
                restarted.initialize()
                repaired = install(upgrade, args.full.resolve(), authorized=True)
                assert repaired.returncode == 0, repaired.stdout
                assert restarted.process.wait(8) == 0
                check_install(upgrade, '1.0.1')
                print('PASS Linux full-package repair with current MCP helper')
            finally:
                restarted.close()
        finally:
            if scanner is not None and scanner.poll() is None:
                scanner.kill()
                scanner.wait()
            foreign.close()
            for client in (first, second):
                client.process.stdin.close()
                client.process.wait(8)
                client.reader.join(2)
                client.error_reader.join(2)

        gate = payload / '.opendaw-update'
        gate.mkdir()
        (gate / 'modes.json').write_text('{}')
        restored = install(upgrade, args.baseline.resolve())
        assert restored.returncode == 0, restored.stdout
        check_install(upgrade, '1.0.0')
        assert (payload / 'local-user.keep').read_text() == 'private test data'
        print('PASS Linux rollback to original 1.0.0 package')


if __name__ == '__main__':
    main()
