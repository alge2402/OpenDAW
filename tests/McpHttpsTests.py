"""Loopback acceptance for the TLS gateway and the actual OpenDAW Bridge."""
import argparse
from concurrent.futures import ThreadPoolExecutor
from contextlib import closing, contextmanager
import http.client
import hashlib
import itertools
import json
import os
from pathlib import Path
import queue
import secrets
import signal
import socket
import ssl
import subprocess
import tempfile
import threading
import time
from urllib.parse import urlsplit

from McpProtocolTests import Client


VERSION = '2025-11-25'
INITIALIZE = {'protocolVersion': VERSION, 'capabilities': {},
              'clientInfo': {'name': 'OpenDAW HTTPS acceptance', 'version': '1'}}
ACCEPT = 'application/json, text/event-stream'


class SecretAudit:
    def __init__(self, *values):
        self.markers = tuple(value.encode('ascii') for value in values)
        self.disclosed = threading.Event()

    def inspect(self, data):
        if any(marker in data for marker in self.markers):
            self.disclosed.set()
            return False
        return True

    def drain(self, stream, ready=None):
        for line in stream:
            clean = self.inspect(line)
            if ready is not None:
                ready.put(line.decode('utf8', errors='replace') if clean else '')
                ready = None

    def verify(self):
        assert not self.disclosed.is_set(), 'Credential canary appeared in diagnostic output or an MCP response'


class HttpsClient:
    def __init__(self, url, tls, token, audit=None):
        self.url = urlsplit(url)
        self.tls = tls
        self.token = token
        self.audit = audit
        self.session = None
        self.sequence = itertools.count(1)

    def request(self, method='POST', value=None, headers=None, raw=None):
        actual = {'Authorization': f'Bearer {self.token}', 'Accept': ACCEPT,
                  'Content-Type': 'application/json'}
        if self.session:
            actual.update({'Mcp-Session-Id': self.session, 'MCP-Protocol-Version': VERSION})
        actual.update(headers or {})
        body = raw if raw is not None else (json.dumps(value).encode() if value is not None else None)
        with closing(http.client.HTTPSConnection(self.url.hostname, self.url.port,
                                                timeout=12, context=self.tls)) as connection:
            connection.request(method, self.url.path, body, actual)
            response = connection.getresponse()
            payload = response.read()
            if self.audit:
                headers = str(response.headers).encode('utf8') + str(response.reason).encode('utf8')
                self.audit.inspect(headers + payload)
                self.audit.verify()
            return response.status, response.headers, json.loads(payload) if payload else None

    def call(self, method, params=None):
        request_id = next(self.sequence)
        status, _, value = self.request(value={'jsonrpc': '2.0', 'id': request_id,
                                               'method': method, 'params': params or {}})
        assert status == 200 and value['id'] == request_id, (status, method, value)
        return value

    def initialize(self):
        status, headers, reply = self.request(value={'jsonrpc': '2.0', 'id': next(self.sequence),
                                                     'method': 'initialize', 'params': INITIALIZE})
        assert status == 200 and reply['result']['protocolVersion'] == VERSION
        self.session = headers['Mcp-Session-Id']
        assert len(self.session) == 64
        assert self.call('tools/list')['error']['code'] == -32600
        assert self.request(value={'jsonrpc': '2.0', 'method': 'notifications/initialized'})[0] == 202
        assert self.request('GET')[0] == 405


def collect(client):
    rows = []
    cursor = None
    while True:
        page = client.call('tools/list', {'cursor': cursor} if cursor else {})['result']
        rows.extend(page['tools'])
        cursor = page.get('nextCursor')
        if not cursor:
            return rows


def tool(client, name, arguments=None):
    value = client.call('tools/call', {'name': name, 'arguments': arguments or {}})['result']
    return value['structuredContent']


def wait_for(check, seconds=12):
    deadline = time.monotonic() + seconds
    while time.monotonic() < deadline:
        if result := check():
            return result
        time.sleep(.025)
    raise AssertionError('QA readiness deadline')


def file_result(client, started):
    assert started['ok'], started
    operation = started['data']['operation_id']

    def completed():
        state = tool(client, 'get_operation', {'operation_id': operation})
        assert state['ok'], state
        return state['data']['result'] if state['data']['status'] == 'completed' else None

    return wait_for(completed)


def control(directory, action, identifier=''):
    pending = directory / 'incoming.tmp'
    pending.write_text(f'{action} {identifier}\n', encoding='ascii')
    def publish():
        try:
            pending.replace(directory / 'control.txt')
            return True
        except PermissionError:
            return False

    wait_for(publish)
    if action != 'stop':
        response = directory / 'control-result.txt'
        def receive():
            try:
                status = response.read_text()
                response.unlink()
                return status
            except (FileNotFoundError, PermissionError):
                return None

        assert wait_for(receive) == 'ok', action


@contextmanager
def gateway(args, env, ssl_dir, allow_writes, audit=None):
    command = [args.server, '--https', '--path', '/qa/streamable-mcp', '--port', '0',
               '--cert', str(ssl_dir / 'certificate.pem'), '--key', str(ssl_dir / 'private.pem')]
    if allow_writes:
        command.append('--allow-writes')
    options = {'creationflags': subprocess.CREATE_NEW_PROCESS_GROUP} if os.name == 'nt' else {}
    with subprocess.Popen(command, env=env, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                          **options) as process:
        lines = queue.Queue()
        if audit:
            readers = [threading.Thread(target=audit.drain, args=(process.stdout, lines), daemon=True),
                       threading.Thread(target=audit.drain, args=(process.stderr,), daemon=True)]
        else:
            readers = [threading.Thread(target=lambda: lines.put(process.stdout.readline().decode('utf8')),
                                        daemon=True)]
        for reader in readers:
            reader.start()
        try:
            url = lines.get(timeout=12).strip()
            assert url.startswith('https://127.0.0.1:'), 'Gateway failed to bind loopback'
            yield url
        finally:
            if process.poll() is None:
                try:
                    process.send_signal(signal.CTRL_BREAK_EVENT if os.name == 'nt' else signal.SIGTERM)
                    process.wait(timeout=12)
                finally:
                    if process.poll() is None:
                        process.kill()
                        process.wait(timeout=5)
        for reader in readers:
            reader.join(2)
        if audit:
            audit.verify()
        assert process.returncode == 0, 'QA gateway failed to shut down normally'
    parsed = urlsplit(url)
    with socket.socket() as sock:
        sock.settimeout(2)
        assert sock.connect_ex((parsed.hostname, parsed.port)) != 0, 'QA listener still open'


def acceptance(args, root):
    credentials = root / 'tls'
    credentials.mkdir(mode=0o700)
    subprocess.run([args.openssl, 'req', '-new', '-x509', '-newkey', 'ec',
                    '-pkeyopt', 'ec_paramgen_curve:prime256v1', '-noenc', '-days', '1',
                    '-subj', '/CN=OpenDAW loopback QA',
                    '-addext', 'subjectAltName=IP:127.0.0.1',
                    '-keyout', str(credentials / 'private.pem'),
                    '-out', str(credentials / 'certificate.pem')],
                   env=dict(os.environ, MSYS2_ARG_CONV_EXCL='*'),
                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=True, timeout=15)
    certificate = credentials / 'certificate.pem'
    tls = ssl.create_default_context(cafile=str(certificate))
    token = secrets.token_hex(32)
    rejected_token = secrets.token_hex(32)
    password = 'opendaw-qa-' + secrets.token_hex(24)
    key_lines = (credentials / 'private.pem').read_text(encoding='ascii').splitlines()[1:-1]
    audit = SecretAudit(token, rejected_token, password, *key_lines)
    env = dict(os.environ, OPENDAW_AI_PIPE_SUFFIX='https-qa-' + secrets.token_hex(8))
    env.pop('OPENDAW_MCP_READ_ONLY', None)
    gateway_env = dict(env, OPENDAW_MCP_HTTP_TOKEN=token, OPENDAW_QA_SECRET_CANARY=password)
    if os.name != 'nt':
        runtime = root / 'ipc'
        runtime.mkdir(mode=0o700)
        env['XDG_RUNTIME_DIR'] = gateway_env['XDG_RUNTIME_DIR'] = str(runtime)
    project = root / 'project'
    project.mkdir()
    fingerprint = hashlib.sha256(ssl.PEM_cert_to_DER_cert(certificate.read_text())).hexdigest()
    transcript = {'mcp_version': VERSION, 'certificate_sha256': fingerprint}
    with subprocess.Popen([args.host, 'serve_https_qa', str(project)], env=env,
                          stdout=subprocess.PIPE, stderr=subprocess.PIPE) as host:
        host_readers = [threading.Thread(target=audit.drain, args=(stream,), daemon=True)
                        for stream in (host.stdout, host.stderr)]
        for reader in host_readers:
            reader.start()
        try:
            wait_for(lambda: (project / 'ready.txt').exists())
            with gateway(args, gateway_env, credentials, False, audit) as url:
                client = HttpsClient(url, tls, token, audit)
                client.initialize()
                control(project, 'idle_minutes', '1')
                access = tool(client, 'mcp_access_ping')
                assert access['ok'] and access['data']['dialog_requested'] and access['data']['session_registered'], access
                assert access['data']['session_idle_minutes'] == 1, access
                permission = tool(client, 'get_application_info')['data']['mcp_permissions']
                assert permission['transport_read_only'] and not permission['write_authorized'], permission
                assert permission['session_id'] == access['data']['session_id'] and permission['groups'] == 0
                assert tool(client, 'get_cpu_topology')['ok']
                denied = tool(client, 'reset_dsp_performance_counters', {
                    'request_id': 'dsp-readonly', 'expected_revision': '0', 'bridge_epoch': '0'})
                assert not denied['ok'] and denied['reason'] == 'transport_read_only', denied
                control(project, 'idle_minutes', '5')
                assert tool(client, 'create_midi_track', {'name': 'readonly', 'request_id': 'readonly',
                                                         'expected_revision': '0', 'bridge_epoch': '0'})[
                    'reason'] == 'transport_read_only'
            with gateway(args, gateway_env, credentials, True, audit) as url:
                client = HttpsClient(url, tls, token, audit)
                ping = {'jsonrpc': '2.0', 'id': 42, 'method': 'ping'}
                assert client.request(value=ping, headers={'Authorization': 'Bearer ' + rejected_token})[0] == 401
                assert client.request(value=ping, headers={'Origin': 'https://browser.invalid'})[0] == 403
                assert client.request(value=ping, headers={'Host': 'other.invalid'})[0] == 403
                assert client.request(value=ping)[0] == 400
                try:
                    HttpsClient(url, ssl.create_default_context(), token).request(value=ping)
                except ssl.SSLCertVerificationError:
                    pass
                else:
                    raise AssertionError('Untrusted QA certificate was accepted')
                client.initialize()
                assert client.request(value=ping, headers={'Authorization': ''})[0] == 401
                assert client.request(value=ping, headers={'MCP-Protocol-Version': '1900-01-01'})[0] == 400
                assert client.request(raw=b'{"invalid":')[2]['error']['code'] == -32700
                malformed = ('{"password":"' + password + '"').encode('ascii')
                assert client.request(raw=malformed)[2]['error']['code'] == -32700
                assert client.request(raw=b' ' * 65537)[0] == 413
                assert client.request(value=ping, headers={'Accept': 'application/json'})[0] == 406
                listing = collect(client)
                # The stdio client starts without any HTTPS-specific environment or arguments.
                local = Client(args.server)
                try:
                    local.initialize()
                    assert local.call('ping')['result'] == {}
                    assert collect(local) == listing
                finally:
                    local.close()
                audit.inspect(local.stderr)
                audit.verify()
                baseline = json.loads((Path(__file__).parent / 'fixtures' /
                                       'mcp-worker-permission-baseline-401.json').read_text(encoding='utf8'))
                assert {row['name']: row['inputSchema'] for row in listing[:len(baseline)]} == {
                    row['name']: row['inputSchema'] for row in baseline}
                assert len(baseline) == 401 and len(listing) >= 419
                with ThreadPoolExecutor(max_workers=4) as pool:
                    assert list(pool.map(lambda _: client.call('ping')['result'], range(16))) == [{}] * 16
                tls_versions = []
                for version in (ssl.TLSVersion.TLSv1_2, ssl.TLSVersion.TLSv1_3):
                    explicit_tls = ssl.create_default_context(cafile=str(certificate))
                    explicit_tls.minimum_version = explicit_tls.maximum_version = version
                    compatible = HttpsClient(url, explicit_tls, token, audit)
                    compatible.initialize()
                    assert compatible.call('ping')['result'] == {}
                    assert compatible.request('DELETE')[0] == 204
                    tls_versions.append(version.name)

                def edit_args(request_id, **kwargs):
                    info = tool(client, 'get_application_info')['data']
                    revision = tool(client, 'get_project_info')['revision']
                    return dict(kwargs, request_id=request_id, expected_revision=revision,
                                bridge_epoch=info['bridge_epoch'])

                initial = tool(client, 'get_project_info')
                assert initial['ok']
                info = tool(client, 'get_application_info')['data']
                permissions = info['mcp_permissions']
                session = permissions['session_id']
                assert session and not permissions['transport_read_only'], (
                    'Writable gateway did not obtain a verified local IPC session')
                create = edit_args('create', name='OpenDAW HTTPS QA')
                assert tool(client, 'create_midi_track', create)['code'] == 'permission_denied'
                assert tool(client, 'get_project_info')['revision'] == initial['revision']
                control(project, 'grant', session)
                created = tool(client, 'create_midi_track', create)
                assert created['ok'], created
                assert tool(client, 'get_project_info')['revision'] != initial['revision']
                dsp = tool(client, 'get_dsp_settings')
                assert dsp['ok'] and dsp['data']['realtime']['mode'] == 'SERIAL'
                reset = edit_args('dsp-reset')
                pending_reset = tool(client, 'reset_dsp_performance_counters', reset)
                assert pending_reset['code'] == 'approval_required', pending_reset
                control(project, 'approval', pending_reset['approval_id'])
                assert tool(client, 'reset_dsp_performance_counters', reset)['ok']

                file = project / 'approved' / 'HTTPS.opendaw'
                save = edit_args('save', path=str(file))
                pending = tool(client, 'save_project_as', save)
                assert pending['code'] == 'approval_required', pending
                assert not file.exists()
                control(project, 'approval', pending['approval_id'])
                result = file_result(client, tool(client, 'save_project_as', save))
                assert result['ok'] and file.is_file(), result
                outside = project / 'outside.opendaw'
                rejected = edit_args('outside', path=str(outside))
                pending = tool(client, 'save_project_as', rejected)
                assert pending['code'] == 'approval_required', pending
                control(project, 'approval', pending['approval_id'])
                result = file_result(client, tool(client, 'save_project_as', rejected))
                assert result['code'] == 'path_denied', result
                assert not outside.exists()
                control(project, 'revoke', session)
                denied = edit_args('revoked', name='Forbidden track')
                assert tool(client, 'create_midi_track', denied)['code'] == 'permission_denied'
                assert client.request('DELETE')[0] == 204
                assert client.request(value=ping)[0] == 404
                old = client.session
                client.session = None
                client.initialize()
                assert client.session != old
                assert tool(client, 'create_midi_track', denied)['code'] == 'permission_denied'

                transcript.update(url=url, tools=len(listing), stdio_definition_equality=True,
                                  frozen_input_schemas=True, tls_and_bearer=True, origin_and_host_checks=True,
                                  read_and_write=True, denied_before_grant=True, individual_file_confirmation=True,
                                  outside_directory_denied=True, revoked=True, reconnect=True, parallel_requests=16,
                                  explicit_tls_versions=tls_versions)
            transcript['listener_closed'] = True
        finally:
            if host.poll() is None:
                control(project, 'stop')
                try:
                    host.wait(timeout=12)
                finally:
                    if host.poll() is None:
                        host.kill()
                        host.wait(timeout=5)
        assert host.returncode == 0
        for reader in host_readers:
            reader.join(2)
        audit.verify()
    transcript['qa_host_closed_and_permissions_revoked'] = True
    transcript['credential_canaries_absent_from_diagnostics_and_http_responses'] = True
    return transcript


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('server', type=lambda path: str(Path(path).resolve()))
    parser.add_argument('host', type=lambda path: str(Path(path).resolve()))
    parser.add_argument('openssl')
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix='od-https-') as temporary:
        result = acceptance(args, Path(temporary))
    result['temporary_certificate_key_and_project_removed'] = True
    print(json.dumps(result, indent=2))
