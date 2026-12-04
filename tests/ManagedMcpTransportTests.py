"""Exercise the actual managed worker with the existing isolated OpenDAW Bridge."""
import argparse
from contextlib import closing, contextmanager
import http.client
import json
import os
from pathlib import Path
import queue
import secrets
import socket
import ssl
import subprocess
import tempfile
import threading
from urllib.parse import urlsplit

from McpHttpsTests import HttpsClient, SecretAudit, collect, control, file_result, tool, wait_for
from McpProtocolTests import Client


ENDPOINT = '/qa/streamable-mcp'


def configuration(**changes):
    return dict({'version': 1, 'enabled': True, 'autoStart': False, 'mode': 1,
                 'transport': 2, 'port': 48160, 'address': '127.0.0.1', 'serverName': '',
                 'authentication': False, 'writable': False, 'certificate': '', 'key': ''}, **changes)


def free_port(host):
    with socket.socket() as sock:
        sock.bind((host, 0))
        return sock.getsockname()[1]


class NetworkClient(HttpsClient):
    def request(self, method='POST', value=None, headers=None, raw=None):
        actual = {'Accept': 'application/json, text/event-stream', 'Content-Type': 'application/json'}
        if self.token is not None:
            actual['Authorization'] = f'Bearer {self.token}'
        if self.session:
            actual.update({'Mcp-Session-Id': self.session, 'MCP-Protocol-Version': '2025-11-25'})
        actual.update(headers or {})
        body = raw if raw is not None else (json.dumps(value).encode() if value is not None else None)
        connection = (http.client.HTTPSConnection(self.url.hostname, self.url.port,
                       context=self.tls, timeout=8) if self.tls else
                      http.client.HTTPConnection(self.url.hostname, self.url.port, timeout=8))
        with closing(connection):
            connection.request(method, self.url.path, body, actual)
            result = connection.getresponse()
            payload = result.read()
            self.audit.inspect(str(result.headers).encode() + payload)
            self.audit.verify()
            return result.status, result.headers, json.loads(payload) if payload else None


@contextmanager
def worker(server, env, settings, epoch, token=None, *, validate=False, audit=None, proof=None):
    audit = audit or SecretAudit()
    event = queue.Queue()
    boot = {'settings': settings, 'epoch': epoch, 'validateOnly': validate}
    if token is not None:
        boot['token'] = token
    if proof is not None:
        boot['bridgeProof'] = proof
    with subprocess.Popen([server, '--managed'], env=env, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                          stderr=subprocess.PIPE) as process:
        readers = [threading.Thread(target=audit.drain, args=(process.stdout, event), daemon=True),
                   threading.Thread(target=audit.drain, args=(process.stderr,), daemon=True)]
        for reader in readers:
            reader.start()
        try:
            process.stdin.write((json.dumps(boot)+'\n').encode())
            process.stdin.flush()
            first = event.get(timeout=15).strip()
            yield first, process
        finally:
            process.stdin.close()
            try:
                process.wait(timeout=12)
            except subprocess.TimeoutExpired:
                process.kill()
                process.wait(timeout=8)
                raise AssertionError('Managed child did not exit after EOF')
            for reader in readers:
                reader.join(2)
            audit.verify()


def get_epoch(executable, env):
    client = Client(executable, env=env)
    try:
        client.initialize()
        return wait_for(lambda: tool(client, 'get_application_info').get('data', {}).get('bridge_epoch'))
    finally:
        client.close()


def url(settings, tls=False):
    return f'{"https" if tls else "http"}://{settings["address"]}:{settings["port"]}{ENDPOINT}'


def exercise(args, workspace, env):
    project = workspace / 'project'
    project.mkdir()
    with subprocess.Popen([args.host, 'serve_https_qa', project], env=env,
                          stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL) as host:
        try:
            wait_for(lambda: (project/'ready.txt').exists())
            return cases(args, workspace, env)
        finally:
            if host.poll() is None:
                try:
                    control(project, 'stop')
                    host.wait(timeout=10)
                finally:
                    if host.poll() is None:
                        host.kill()
                        host.wait(timeout=5)


def cases(args, workspace, env):
    # The legacy worker still reaches the same Bridge and exact schema catalogue.
    epoch = get_epoch(args.server, env)
    token = secrets.token_hex(32)
    unwanted = secrets.token_hex(32)
    audit = SecretAudit(token, unwanted)
    endpoint = configuration(port=free_port('127.0.0.1'))
    baseline = json.loads(args.baseline.read_bytes())
    indexed = lambda rows: {item['name']: item for item in rows}
    for _ in range(3):
        with worker(args.server, env, endpoint, epoch, audit=audit) as (state, process):
            assert state == 'READY -', state
            client = NetworkClient(url(endpoint), None, None, audit)
            assert client.request(headers={'Host':'elsewhere.invalid'})[0] == 403
            assert client.request(headers={'Origin':'https://browser.invalid'})[0] == 403
            client.initialize()
            listing = collect(client)
            assert indexed(listing[:len(baseline)]) == indexed(baseline) and len(listing) == 419
            assert tool(client, 'get_project_info')['ok']
            app = tool(client, 'get_application_info')
            assert app['ok'] and not app['data']['access']['edit']
            denied = tool(client, 'create_midi_track', {'name': 'readonly', 'request_id': 'readonly',
                          'expected_revision': '0', 'bridge_epoch': epoch})
            assert not denied['ok'] and denied['reason'] == 'transport_read_only'
            assert process.poll() is None
        assert process.returncode == 0
    loopback_writes(args, workspace/'project', env, epoch, token, unwanted, audit)
    with closing(socket.socket()) as busy:
        if os.name == 'nt':
            busy.setsockopt(socket.SOL_SOCKET, socket.SO_EXCLUSIVEADDRUSE, 1)
        busy.bind(('127.0.0.1', 0))
        busy.listen()
        conflict = configuration(port=busy.getsockname()[1])
        with worker(args.server, env, conflict, epoch, audit=audit) as (state, attempted):
            assert state == 'ERROR PORT_BUSY', state
        with socket.create_connection(busy.getsockname(), timeout=2):
            pass
        assert attempted.returncode == 2

    for config, secret, identity, code in [
        (configuration(mode=2, address='192.168.10.11'), None, epoch, 'AUTH_REQUIRED'),
        (configuration(mode=3, address='192.168.10.11', authentication=True), token, epoch, 'TLS_REQUIRED'),
        (configuration(authentication=True), 'bad', epoch, 'TOKEN'),
        (configuration(port=free_port('127.0.0.1')), None, '1234567890abcdef1234567890abcdef', 'IPC'),
        (configuration(mode=2, authentication=True, address='192.168.10.11', writable=True), token, epoch, 'WRITES_TLS'),
    ]:
        with worker(args.server, env, config, identity, secret, audit=audit) as (state, _):
            assert state == 'ERROR ' + code, state

    cert = workspace / 'cert.pem'
    key = workspace / 'key.pem'
    subprocess.run([args.openssl, 'req', '-new', '-x509', '-newkey', 'ec',
                    '-pkeyopt', 'ec_paramgen_curve:prime256v1', '-noenc', '-days', '1',
                    '-subj', '/CN=OpenDAW managed QA', '-addext', 'subjectAltName=IP:127.0.0.1',
                    '-out', cert, '-keyout', key], env=dict(os.environ, MSYS2_ARG_CONV_EXCL='*'),
                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=True, timeout=20)
    audit = SecretAudit(token, unwanted, *key.read_text().splitlines()[1:-1])
    protected = configuration(transport=3, authentication=True, port=free_port('127.0.0.1'),
                              certificate=str(cert), key=str(key))
    with worker(args.server, env, dict(protected, certificate=str(workspace/'missing.pem')),
                epoch, validate=True, audit=audit) as (state, _):
        assert state == 'ERROR CERT_LOAD', state
    with worker(args.server, env, dict(protected, serverName='wrong.invalid'),
                epoch, validate=True, audit=audit) as (state, _):
        assert state == 'ERROR CERT_NAME', state
    with worker(args.server, env, protected, epoch, validate=True, audit=audit) as (state, _):
        assert state.startswith('CERT_OK ') and state.endswith('Z')
    with worker(args.server, env, protected, epoch, token, audit=audit) as (state, _):
        assert state.startswith('READY ') and state.endswith('Z')
        tls = ssl.create_default_context(cafile=str(cert))
        assert NetworkClient(url(protected, True), tls, unwanted, audit).request()[0] == 401
        client = NetworkClient(url(protected, True), tls, token, audit)
        client.initialize()
        assert tool(client, 'get_application_info')['ok']
        assert client.request('DELETE')[0] == 204

    private_http = False
    if args.lan_address:
        lan = configuration(mode=2, authentication=True, address=args.lan_address,
                            port=free_port(args.lan_address))
        with worker(args.server, env, lan, epoch, token, audit=audit) as (state, _):
            assert state == 'READY -', state
            assert NetworkClient(url(lan), None, None, audit).request()[0] == 401
            assert NetworkClient(url(lan), None, unwanted, audit).request()[0] == 401
            client = NetworkClient(url(lan), None, token, audit)
            client.initialize()
            assert len(collect(client)) == 419 and tool(client, 'get_project_info')['ok']
            info = tool(client, 'get_application_info')
            denied = tool(client, 'create_midi_track', dict(name='LAN must remain read-only',
                          request_id='lan-readonly', expected_revision=info['revision'], bridge_epoch=epoch))
            assert denied.get('reason') == 'transport_read_only', denied
        private_http = True
    return {'stdio_bridge': True, 'tokenless_http_loopback': True, 'private_ipv4_http_same_host': private_http,
            'physical_lan_run': False, 'https_with_ca': True, 'bad_token_rejected': True, 'cert_validation': True,
            'wrong_bridge_epoch_rejected': True, 'occupied_port_rejected_without_stopping_other_listener': True,
            'reused_same_port_three_times': True, 'original_catalog_entries': 401, 'tool_catalog_size': 419, 'tool_call': True,
            'default_http_write_rejected': True, 'loopback_exact_and_token_groups': True, 'credential_canaries_absent': True}


def loopback_writes(args, project, env, epoch, token, replacement, audit):
    def edit(client, tool_name, request_id, **arguments):
        info = tool(client, 'get_application_info')
        return tool(client, tool_name, dict(arguments, request_id=request_id,
                    expected_revision=info['revision'], bridge_epoch=info['data']['bridge_epoch']))

    endpoint = configuration(port=free_port('127.0.0.1'), writable=True)
    with worker(args.server, env, endpoint, epoch, audit=audit) as (state, _):
        assert state == 'READY -'
        first = NetworkClient(url(endpoint), None, None, audit)
        second = NetworkClient(url(endpoint), None, None, audit)
        assert first.request(headers={'X-Forwarded-For': '127.0.0.1'})[0] == 403
        first.initialize()
        second.initialize()
        info = tool(first, 'get_application_info')
        permissions = info['data']['mcp_permissions']
        assert permissions['http_transport'] == 'loopback-http-session'
        assert permissions['confirmation_required'] and not permissions['transport_read_only']
        assert not permissions['write_authorized'] and permissions['groups'] == 0
        control(project, 'reject_group_grant', permissions['session_id'])

        name = 'MCP-Test'
        pending = edit(first, 'create_midi_track', 'once', name=name)
        assert pending['code'] == 'approval_required', pending
        assert tool(first, 'get_project_info')['revision'] == info['revision']
        control(project, 'approval', pending['approval_id'])
        foreign = edit(second, 'create_midi_track', 'once', name=name)
        assert foreign['code'] == 'approval_required' and foreign['approval_id'] != pending['approval_id']
        changed = edit(first, 'create_midi_track', 'once', name='different action')
        assert changed['code'] == 'approval_required' and changed['approval_id'] != pending['approval_id']

        request = dict(name=name, request_id='once', expected_revision=info['revision'], bridge_epoch=epoch)
        created = tool(first, 'create_midi_track', request)
        assert created['ok'], created
        assert tool(first, 'create_midi_track', request)['data']['id'] == created['data']['id']
        assert tool(first, 'get_project_info')['revision'] == created['revision']
        new_write = edit(first, 'create_midi_track', 'next', name='Requires another approval')
        assert new_write['code'] == 'approval_required'
        control(project, 'reject', new_write['approval_id'])
        assert edit(first, 'create_midi_track', 'next', name='Requires another approval')['code'] == 'permission_denied'

        reset = edit(first, 'new_project', 'no-destructive')
        assert reset['code'] == 'approval_required', reset
        control(project, 'reject', reset['approval_id'])
        assert edit(first, 'new_project', 'no-destructive')['code'] == 'permission_denied'
        outside = edit(first, 'save_project_as', 'outside', path=str(project/'outside.opendaw'))
        assert outside['code'] == 'approval_required'
        control(project, 'approval', outside['approval_id'])
        rejected = file_result(first, edit(first, 'save_project_as', 'outside', path=str(project/'outside.opendaw')))
        assert rejected['code'] == 'path_denied' and not (project/'outside.opendaw').exists(), rejected

        pending = edit(first, 'create_midi_track', 'revoked', name='Revoked')
        control(project, 'approval', pending['approval_id'])
        control(project, 'revoke_session', permissions['session_id'])
        new_pending = edit(first, 'create_midi_track', 'revoked', name='Revoked')
        assert new_pending['code'] == 'approval_required' and new_pending['approval_id'] != pending['approval_id']
        control(project, 'approval', new_pending['approval_id'])
        assert first.request('DELETE')[0] == 204
        assert first.request('DELETE')[0] == 404
        fresh = NetworkClient(url(endpoint), None, None, audit)
        fresh.initialize()
        assert edit(fresh, 'create_midi_track', 'revoked', name='Revoked')['code'] == 'approval_required'

    endpoint.update(authentication=True)
    with worker(args.server, env, endpoint, epoch, token, audit=audit) as (state, _):
        assert state == 'READY -'
        assert NetworkClient(url(endpoint), None, None, audit).request()[0] == 401
        first = NetworkClient(url(endpoint), None, token, audit)
        second = NetworkClient(url(endpoint), None, token, audit)
        first.initialize()
        second.initialize()
        permissions = tool(first, 'get_application_info')['data']['mcp_permissions']
        assert permissions['http_transport'] == 'loopback-http-token'
        assert not permissions['write_authorized']
        assert edit(first, 'create_midi_track', 'no-groups', name='Denied')['code'] == 'permission_denied'
        control(project, 'grant_music', permissions['session_id'])
        track = edit(first, 'create_midi_track', 'track', name='Authenticated MIDI')
        assert track['ok'], track
        clip = edit(first, 'create_midi_clip', 'clip', track_id=track['data']['id'], name='QA', bar=1, length_ticks=3840)
        assert clip['ok'], clip
        note = edit(first, 'add_midi_note', 'note', clip_id=clip['data']['id'], pitch=60, start_tick=0, length_ticks=480, velocity=100)
        assert note['ok'], note
        assert edit(first, 'save_project_as', 'no-file-group', path=str(project/'approved'/'denied.opendaw'))['code'] == 'permission_denied'
        control(project, 'revoke_session', permissions['session_id'])
        assert edit(first, 'create_midi_track', 'after-revoke', name='Denied')['code'] == 'permission_denied'
        assert edit(second, 'create_midi_track', 'another-session', name='Denied')['code'] == 'permission_denied'
        assert first.request('DELETE')[0] == 204
        old_id = second.session

    with worker(args.server, env, endpoint, epoch, replacement, audit=audit) as (state, _):
        assert state == 'READY -'
        assert second.request('DELETE')[0] == 401
        rotated = NetworkClient(url(endpoint), None, replacement, audit)
        assert rotated.request('DELETE', headers={'Mcp-Session-Id': old_id})[0] == 404
        rotated.initialize()
        permissions = tool(rotated, 'get_application_info')['data']['mcp_permissions']
        assert permissions['groups'] == 0 and not permissions['write_authorized']


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('server', type=lambda p: str(Path(p).resolve(strict=True)))
    parser.add_argument('host', type=lambda p: str(Path(p).resolve(strict=True)))
    parser.add_argument('openssl')
    parser.add_argument('--baseline', type=Path, default=Path(__file__).parent/'fixtures/mcp-worker-permission-baseline-401.json')
    parser.add_argument('--lan-address')
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix='od-managed-mcp-') as name:
        workspace = Path(name)
        env = dict(os.environ, OPENDAW_AI_PIPE_SUFFIX='managed-qa-'+secrets.token_hex(8))
        env.pop('OPENDAW_MCP_READ_ONLY', None)
        env.pop('OPENDAW_MCP_HTTP_TOKEN', None)
        if os.name != 'nt':
            runtime = workspace/'ipc'
            runtime.mkdir(mode=0o700)
            env['XDG_RUNTIME_DIR'] = str(runtime)
        result = exercise(args, workspace, env)
    print(json.dumps(result, indent=2))


if __name__ == '__main__':
    main()
