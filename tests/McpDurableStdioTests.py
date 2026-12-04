"""Exercise credential-based grants via the real STDIO worker and local IPC."""
from contextlib import contextmanager
import os
from pathlib import Path
import secrets
import sys
import tempfile

from McpDurableHttpTests import fixture
from McpHttpsTests import SecretAudit, collect, control, file_result, tool
from McpProtocolTests import Client as StdioClient


KEY_VARIABLE = 'OPENDAW_MCP_STDIO_CLIENT_KEY'


class Client(StdioClient):
    def __init__(self, executable, env, audit):
        self.audit = audit
        super().__init__(executable, env)

    def call(self, *args, **kwargs):
        response = super().call(*args, **kwargs)
        self.audit.inspect(str(response).encode())
        self.audit.verify()
        return response

    def info(self):
        reply = tool(self, 'get_application_info')
        assert reply['ok'], reply
        return reply['data']['mcp_permissions']

    def write(self, name, request_id, /, **arguments):
        info = tool(self, 'get_application_info')
        return tool(self, name, dict(arguments, request_id=request_id, expected_revision=info['revision'],
                                     bridge_epoch=info['data']['bridge_epoch']))


@contextmanager
def worker(server, env, audit, key='', read_only=False):
    client = Client(server, dict(env, **{KEY_VARIABLE: key, 'OPENDAW_MCP_READ_ONLY': str(int(read_only))}), audit)
    try:
        client.initialize()
        yield client
    finally:
        if client.process.poll() is None:
            client.close()
        audit.inspect(client.stderr)
        audit.verify()


def exercise(server, host, root, env):
    audit = SecretAudit()
    reference = 'token-' + secrets.token_hex(16)
    with fixture(host, root, env, reference, audit, issue_action='issue_stdio') as (_, issue):
        key, other_key = issue(), issue()
        with worker(server, env, audit, key) as first:
            assert len(collect(first)) == 419
            initial = first.info()
            assert initial['stdio_credential_state'] == 'pending' and not initial['write_authorized'], initial
            assert first.write('create_midi_track', 'initial', name='Denied')['code'] == 'permission_denied'
            identity = initial['stdio_client_id']
            assert identity
            control(root, 'save_stdio', initial['session_id'])
            assert first.info()['groups'] == 1
            assert first.write('create_midi_track', 'enrolled', name='STDIO QA')['ok']
            pid = first.process.pid
        with worker(server, env, audit, key) as second:
            restored = second.info()
            assert second.process.pid != pid
            assert restored['session_id'] != initial['session_id']
            assert restored['stdio_client_id'] == identity and restored['write_authorized']
            track = second.write('create_midi_track', 'after-worker-restart', name='Restored')
            assert track['ok'], track
            for credential in ('', other_key, 'invalid', secrets.token_hex(32)):
                with worker(server, env, audit, credential) as other:
                    status = other.info()
                    assert status['stdio_client_id'] != identity and not status['write_authorized']
                    denied = other.write('create_midi_track', 'foreign', name='Denied')
                    assert not denied['ok']
                    if credential in ('invalid',) or (credential and credential != other_key):
                        assert denied['code'] == 'stdio_client_credential_invalid'
            with worker(server, env, audit, key, read_only=True) as reader:
                status = reader.info()
                assert status['transport_read_only'] and not status['write_authorized']
            control(root, 'edit_stdio', restored['session_id'])
            assert second.info()['groups'] == 2
            assert second.write('create_midi_track', 'edited-away', name='Denied')['code'] == 'permission_denied'
            clip = second.write('create_midi_clip','clip',track_id=track['data']['id'],
                                name='MIDI group remains',bar=1,length_ticks=3840)
            assert clip['ok'], clip

        # A forced termination cannot open a new identity, and a fresh worker
        # presenting the same key can still use the already approved group.
        with worker(server, env, audit, key) as killed:
            assert killed.info()['groups'] == 2
            killed.process.kill()
            killed.process.wait(timeout=5)
        with worker(server, env, audit, key) as replacement:
            assert replacement.info()['stdio_client_id'] == identity
            assert replacement.info()['groups'] == 2

    with fixture(host, root, env, reference, audit, issue_action='issue_stdio'):
        with worker(server, env, audit, key) as restored:
            status = restored.info()
            assert status['stdio_client_id'] == identity and status['groups'] == 2
            control(root, 'scope_stdio', status['session_id'])
            track = restored.write('create_midi_track', 'after-daw-restart', name='Restored DAW')
            assert track['ok'], track
            critical = restored.write('track_delete', 'critical', track_id=track['data']['id'])
            assert critical['code'] == 'approval_required', critical
            outside = root/'outside.opendaw'
            rejected = restored.write('save_project_as','outside',path=str(outside))
            assert rejected.get('missing_group') == 'destination_inside_this_clients_approved_folders', rejected
            assert not outside.exists()
            inside = root/'approved'/'client.opendaw'
            pending = restored.write('save_project_as','inside',path=str(inside))
            assert pending['code'] == 'approval_required', pending
            control(root, 'approval', pending['approval_id'])
            assert file_result(restored, restored.write('save_project_as','inside',path=str(inside)))['ok']
            assert inside.is_file()
            control(root, 'revoke_stdio', identity)
            assert restored.info()['stdio_credential_state'] == 'revoked'
            assert restored.write('create_midi_track','revoked-live',name='Denied')['code'] == 'stdio_client_credential_invalid'
        with worker(server, env, audit, key) as revoked:
            assert revoked.info()['stdio_credential_state'] == 'revoked'
            assert revoked.write('create_midi_track','revoked-new',name='Denied')['code'] == 'stdio_client_credential_invalid'

    stored = root/'cluster-c1'/'mcp-stdio-trust.dat'
    encoded = stored.read_bytes()
    assert all(value.encode() not in encoded for value in (key,other_key))
    if os.name == 'nt':
        assert b'"clients"' not in encoded
    else:
        assert stored.stat().st_mode & 0o777 == 0o600


if __name__ == '__main__':
    with tempfile.TemporaryDirectory(prefix='od-durable-stdio-') as name:
        root = Path(name)
        env = dict(os.environ, OPENDAW_AI_PIPE_SUFFIX='durable-stdio-' + secrets.token_hex(8))
        if os.name != 'nt':
            sockets = root/'ipc'
            sockets.mkdir(mode=0o700)
            env['XDG_RUNTIME_DIR'] = str(sockets)
        exercise(*sys.argv[1:], root, env)
    print('PASS durable STDIO authorization, process restart, scoped access and revocation')
