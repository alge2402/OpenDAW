"""Verify persistent per-client authorization across real HTTP and DAW processes."""
from contextlib import contextmanager
import hashlib
import json
import os
from pathlib import Path
import queue
import secrets
import subprocess
import sys
import tempfile
import threading

from ManagedMcpTransportTests import NetworkClient, configuration, free_port, get_epoch, url, worker
from McpHttpsTests import SecretAudit, collect, control, file_result, tool, wait_for


class Client(NetworkClient):
    def __init__(self, endpoint, bearer, audit, key=None):
        super().__init__(endpoint, None, bearer, audit)
        self.key = key

    def request(self, method='POST', value=None, headers=None, raw=None):
        credential = {'X-OpenDAW-Client-Key': self.key} if self.key else {}
        return super().request(method, value, dict(credential, **(headers or {})), raw)

    def info(self):
        reply = tool(self, 'get_application_info')
        assert reply['ok'], reply
        return reply['data']['mcp_permissions']

    def write(self, name, request_id, /, **arguments):
        info = tool(self, 'get_application_info')
        return tool(self, name, dict(arguments, request_id=request_id, expected_revision=info['revision'],
                                     bridge_epoch=info['data']['bridge_epoch']))


@contextmanager
def fixture(exe, directory, env, reference, audit, issue_action='issue'):
    with subprocess.Popen([exe, 'serve_http_durable_qa', directory],
                          env=dict(env, OPENDAW_QA_HTTP_REFERENCE=reference),
                          stdout=subprocess.PIPE, stderr=subprocess.PIPE) as process:
        events = queue.Queue()

        def replies():
            for line in process.stdout:
                marker, _, value = line.decode().strip().partition(' ')
                if marker in ('READY', 'KEY'):
                    events.put((marker, value))
                else:
                    audit.inspect(line)

        threads = [threading.Thread(target=replies, daemon=True),
                   threading.Thread(target=audit.drain, args=(process.stderr,), daemon=True)]
        for thread in threads:
            thread.start()

        def issue():
            upload = directory/'new-key-command.txt'
            upload.write_text(issue_action + '\n', encoding='ascii')
            upload.replace(directory/'control.txt')
            event, key = events.get(timeout=10)
            assert event == 'KEY' and len(key) == 64
            audit.markers += (key.encode(),)
            return key

        try:
            event, proof = events.get(timeout=12)
            assert event == 'READY' and len(proof) == 64
            audit.markers += (proof.encode(),)
            yield proof, issue
        finally:
            if process.poll() is None:
                try:
                    control(directory, 'stop')
                    assert process.wait(timeout=10) == 0
                finally:
                    if process.poll() is None:
                        process.kill()
                        process.wait(timeout=5)
            for thread in threads:
                thread.join(2)
            audit.verify()


@contextmanager
def listener(server, env, proof, reference, bearer, audit):
    settings = configuration(port=free_port('127.0.0.1'), writable=True,
                             authentication=bool(bearer), tokenReference=reference)
    with worker(server, env, settings, get_epoch(server, env), bearer, proof=proof, audit=audit) as (state, _):
        assert state == 'READY -', state
        yield url(settings)


def exercise(server, host, root, env):
    bearer, rotated = secrets.token_hex(32), secrets.token_hex(32)
    reference, new_reference = ('token-' + secrets.token_hex(16) for _ in range(2))
    audit = SecretAudit(bearer, rotated)
    with fixture(host, root, env, reference, audit) as (proof, issue):
        key, other_key = issue(), issue()
        with listener(server, env, proof, reference, bearer, audit) as endpoint:
            client = Client(endpoint, bearer, audit, key)
            client.initialize()
            info = client.info()
            assert info['http_credential_state'] == 'pending' and not info['write_authorized']
            assert client.write('create_midi_track', 'initial', name='Denied')['code'] == 'permission_denied'
            identity = info['http_client_id']
            control(root, 'forged', hashlib.sha256(key.encode()).hexdigest())
            control(root, 'save', info['session_id'])
            assert client.info()['write_authorized']
            track = client.write('create_midi_track', 'enrolled', name='MCP-Dauerfreigabe-Test')
            assert track['ok'], track
            assert client.write('track_delete', 'destructive', track_id=track['data']['id'])['code'] == 'permission_denied'
            same = Client(endpoint, bearer, audit, key)
            same.initialize()
            assert same.info()['http_client_id'] == identity
            assert same.write('create_midi_track', 'another-session', name='Same key')['ok']
            for credential in (None, other_key, secrets.token_hex(32)):
                other = Client(endpoint, bearer, audit, credential)
                other.initialize()
                assert other.info()['http_client_id'] != identity and not other.info()['write_authorized']
                assert not other.write('create_midi_track', 'wrong-identity', name='Denied')['ok']
                assert other.request('DELETE', headers={'Mcp-Session-Id':client.session})[0] == 403
            assert len(collect(client)) == 419
    with fixture(host, root, env, reference, audit) as (proof, issue):
        with listener(server, env, proof, reference, bearer, audit) as endpoint:
            client = Client(endpoint, bearer, audit, key)
            client.initialize()
            info = client.info()
            assert info['http_client_id'] == identity and info['groups'] == 3
            track = client.write('create_midi_track', 'after-daw-restart', name='Restored')
            assert track['ok'], track
            control(root, 'edit', info['session_id'])
            assert client.info()['groups'] == 2
            assert client.write('create_midi_track', 'edited-away', name='Denied')['code'] == 'permission_denied'
            assert client.write('create_midi_clip','clip',track_id=track['data']['id'],
                                name='MIDI group remains',bar=1,length_ticks=3840)['ok']
            control(root, 'mixer_scope', info['session_id'])
            rejected_effect = client.write('host_edit_batch', 'batch-effect', host_id='local',
                host_revision='0', host_generation='0', song_id='',
                operations=[dict(tool='effect_reorder', arguments=dict(channel_id='1', effect_id='1', index=0))])
            assert rejected_effect.get('missing_group') == 'effects_and_plugin_parameters', rejected_effect
            control(root, 'file_scope', info['session_id'])
            destination = str(root/'outside.opendaw')
            rejected = client.write('save_project_as','outside',path=destination)
            assert rejected['missing_group'] == 'destination_inside_this_clients_approved_folders', rejected
            assert not Path(destination).exists()
            inside = str(root/'approved/client.opendaw')
            result = client.write('save_project_as','inside',path=inside)
            assert result['code'] == 'approval_required', result
            control(root, 'approval', result['approval_id'])
            assert file_result(client,client.write('save_project_as','inside',path=inside))['ok']
            assert Path(inside).exists()
            saved_bytes = Path(inside).read_bytes()
            overwrite = client.write('save_project_as','overwrite',path=inside)
            assert overwrite.get('missing_group') == 'overwrite_existing_files', overwrite
            assert Path(inside).read_bytes() == saved_bytes
        control(root, 'reference', new_reference)
        with listener(server, env, proof, new_reference, rotated, audit) as endpoint:
            assert Client(endpoint,bearer,audit,key).request()[0] == 401
            lost = Client(endpoint,rotated,audit,key)
            lost.initialize()
            assert lost.info()['http_credential_state'] == 'rotated'
            assert lost.write('create_midi_track','old-key',name='Denied')['code'] == 'http_client_credential_invalid'
            renewed_key = issue()
            renewed = Client(endpoint,rotated,audit,renewed_key)
            renewed.initialize()
            assert not renewed.info()['write_authorized']
            control(root, 'save', renewed.info()['session_id'])
            assert renewed.write('create_midi_track','renewed',name='Reauthorized')['ok']
            control(root, 'revoke', renewed.info()['http_client_id'])
            assert renewed.info()['http_credential_state'] == 'revoked'
            assert renewed.write('create_midi_track','revoked',name='Denied')['code'] == 'http_client_credential_invalid'
        with listener(server, env, proof, new_reference, None, audit) as endpoint:
            assert Client(endpoint,None,audit,key).request()[0] == 403
            anonymous = Client(endpoint,None,audit)
            anonymous.initialize()
            assert anonymous.info()['http_client_id'] == '' and not anonymous.info()['write_authorized']
    with fixture(host, root, env, new_reference, audit) as (proof, _):
        with listener(server, env, proof, new_reference, rotated, audit) as endpoint:
            renewed = Client(endpoint,rotated,audit,renewed_key)
            renewed.initialize()
            assert renewed.info()['http_credential_state'] == 'revoked'
            assert not renewed.info()['write_authorized']
    stored = (root/'cluster-c1/mcp-http-trust.dat').read_bytes()
    assert all(value.encode() not in stored for value in (key,other_key,bearer,rotated,renewed_key))
    if os.name == 'nt':
        assert b'"clients"' not in stored
    else:
        assert (root/'cluster-c1/mcp-http-trust.dat').stat().st_mode & 0o777 == 0o600


if __name__ == '__main__':
    worker_exe, host_exe = (Path(arg).resolve(strict=True) for arg in sys.argv[1:])
    with tempfile.TemporaryDirectory(prefix='od-durable-http-') as name:
        root = Path(name)
        env = dict(os.environ, OPENDAW_AI_PIPE_SUFFIX='durable-http-' + secrets.token_hex(8))
        env.pop('OPENDAW_MCP_READ_ONLY', None)
        if os.name != 'nt':
            ipc = root/'ipc'
            ipc.mkdir(mode=0o700)
            env['XDG_RUNTIME_DIR'] = str(ipc)
        exercise(worker_exe, host_exe, root, env)
    print('PASS durable HTTP authorization, scope, process restart, rotation and revocation')
