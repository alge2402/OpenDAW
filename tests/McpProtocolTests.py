"""Bounded stdio black-box tests. This fixture is separate from real OpenCode validation."""
import hashlib
import hashlib
import json
from pathlib import Path
import queue
import subprocess
import sys
import threading


class Client:
    def __init__(self, executable, env=None):
        self.process = subprocess.Popen([executable], env=env, stdin=subprocess.PIPE,
                                        stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        self.messages = queue.Queue()
        self.sequence = 0
        self.stderr = bytearray()

        def reader():
            for line in self.process.stdout:
                try:
                    self.messages.put(json.loads(line.decode('utf8')))
                except Exception as error:
                    self.messages.put(error)

        def errors():
            for line in self.process.stderr:
                if len(self.stderr) < 65536:
                    self.stderr.extend(line)

        self.reader = threading.Thread(target=reader, daemon=True)
        self.error_reader = threading.Thread(target=errors, daemon=True)
        self.reader.start()
        self.error_reader.start()

    def send(self, value):
        self.process.stdin.write((json.dumps(value, ensure_ascii=False) + '\n').encode('utf8'))
        self.process.stdin.flush()

    def receive(self):
        result = self.messages.get(timeout=8)
        assert isinstance(result, dict), repr(result)
        assert result.get('jsonrpc') == '2.0' and ('result' in result) != ('error' in result), result
        return result

    def call(self, method, params=None, modern=False):
        self.sequence += 1
        params = dict(params or {})
        if modern:
            params['_meta'] = {'io.modelcontextprotocol/protocolVersion': '2026-07-28',
                               'io.modelcontextprotocol/clientInfo': {'name': 'OpenDAW QA Ä', 'version': '1'},
                               'io.modelcontextprotocol/clientCapabilities': {}}
        self.send({'jsonrpc': '2.0', 'id': self.sequence, 'method': method, 'params': params})
        result = self.receive()
        assert result['id'] == self.sequence, result
        return result

    def initialize(self, version='2025-11-25'):
        response = self.call('initialize', {'protocolVersion': version, 'capabilities': {}, 'clientInfo': {'name': 'QA', 'version': '1'}})
        assert response['result']['protocolVersion'] == version, response
        self.send({'jsonrpc': '2.0', 'method': 'notifications/initialized'})
        return response

    def close(self):
        self.process.stdin.close()
        assert self.process.wait(timeout=8) == 0
        self.reader.join(2)
        self.error_reader.join(2)
        assert b'JUCE Assertion failure' not in self.stderr and b'Leaked objects detected:' not in self.stderr, self.stderr.decode('utf8', errors='replace')


def run(executable, mode):
    c = Client(executable)
    try:
        if mode == 'legacy':
            c.initialize()
            assert c.call('ping')['result'] == {}
            tools = c.call('tools/list')['result']['tools']
            assert len(tools) >= 45 and any(t['name'] == 'create_midi_track' for t in tools)
            resources = c.call('resources/list')['result']['resources']
            assert len(resources) == 6
            api = c.call('resources/read', {'uri': 'opendaw://api'})['result']
            assert json.loads(api['contents'][0]['text'])['api_version'] == 1
            assert len(json.dumps(api, ensure_ascii=False).encode('utf8')) < 65536, 'Escaped API resource remains bounded'
        elif mode == 'modern':
            discover = c.call('server/discover', modern=True)['result']
            assert discover['resultType'] == 'complete' and '2026-07-28' in discover['supportedVersions']
            assert discover['ttlMs'] >= 0 and discover['cacheScope'] == 'public'
            listing = c.call('tools/list', modern=True)['result']
            assert listing['resultType'] == 'complete' and listing['cacheScope'] == 'private'
            assert c.call('ping', modern=True)['result']['resultType'] == 'complete'
            unsupported = c.call('tools/list', {'_meta': {'io.modelcontextprotocol/protocolVersion': '1900-01-01'}})
            assert unsupported['error']['code'] == -32022 and unsupported['error']['data']['requested'] == '1900-01-01'
            assert c.call('resources/read', {'uri': 'opendaw://unknown'}, modern=True)['error']['code'] == -32602
        elif mode == 'schemas':
            c.initialize()
            tools = c.call('tools/list')['result']['tools']
            page = c.call('tools/list')['result']
            tools = page['tools']
            while 'nextCursor' in page:
                page = c.call('tools/list', {'cursor': page['nextCursor']})['result']
                assert len(json.dumps(page).encode('utf8')) < 65536, 'Unchanged bounded wire messages'
                tools.extend(page['tools'])
            frozen = json.loads((Path(__file__).parent / 'fixtures' /
                                 'mcp-worker-permission-baseline-401.json').read_bytes())
            assert tools[:len(frozen)] == frozen
            assert len(tools) == 419
            prefix = json.dumps(tools[:417], sort_keys=True, separators=(',', ':'), ensure_ascii=True)
            assert hashlib.sha256(prefix.encode()).hexdigest() == '947a238f97bafbc865d4faf43109a1df64c6b55850fbb877204f52a5f2839a95'
            assert tools[-2]['name'] == 'plugin_remote_window_get_frame'
            assert tools[-1]['name'] == 'mcp_access_ping'
            assert tools[-1]['inputSchema']['properties'] == {}
            assert tools[-1]['annotations']['idempotentHint'] is False
            published = json.dumps(tools[:418], sort_keys=True, separators=(',', ':'), ensure_ascii=True)
            assert hashlib.sha256(published.encode()).hexdigest() == 'a6dafde7996aa0c3ecd1079bd1544fada2ad9b6491ba44d221ee73eaba58748e'
            prefix = json.dumps(tools[:408], sort_keys=True, separators=(',', ':'), ensure_ascii=True)
            assert hashlib.sha256(prefix.encode()).hexdigest() == '8a815e14cb0e8d122c07046143aa126738aed195bae8685259fc9090ad43d22b'
            assert all('_vst3_' in row['name'] for row in tools[408:417])
            retired = {'get_light_guide_status': {}, 'get_light_guide_colors': {},
                       'set_light_guide_enabled': {'enabled': True},
                       'set_light_guide_zone_colors': {'chord': 44, 'layer1': 24}}
            assert sum(t['description'].startswith('NOT SUPPORTED:') for t in tools) == 4
            for name, arguments in retired.items():
                if name.startswith('set_'):
                    arguments.update(request_id='retired-' + name, expected_revision='0', bridge_epoch='retired')
                response = c.call('tools/call', {'name': name, 'arguments': arguments})['result']
                value = json.loads(response['content'][0]['text'])
                assert response['isError'] and value['code'] == 'not_supported' and value['status'] == 'not_supported' and value['supported'] is False
            baseline = json.loads((Path(__file__).parent / 'fixtures' / 'mcp-089-schemas.json').read_text(encoding='utf8'))
            actual = {t['name']: t['inputSchema'] for t in tools}
            assert all(actual[name] == schema for name, schema in baseline.items()), 'All 89 original schemas unchanged'
            assert len(tools) == len({t['name'] for t in tools})
            for t in tools:
                schema = t['inputSchema']
                assert schema['type'] == 'object' and schema['additionalProperties'] is False
                assert set(schema['required']) <= schema['properties'].keys()
                if not t['annotations']['readOnlyHint']:
                    assert {'request_id', 'expected_revision', 'bridge_epoch'} <= set(schema['required'])
            assert c.call('tools/call', {'name': 'create_midi_track', 'arguments': {'name': 'Piano', 'approved': True}})['error']['code'] == -32602
            assert c.call('tools/call', {'name': 'get_track', 'arguments': {'track_id': 9007199254740993}})['error']['code'] == -32602
        elif mode == 'errors':
            assert c.call('tools/list')['error']['code'] == -32600
            c.initialize('2025-06-18')
            assert c.call('unknown/method')['error']['code'] == -32601
            assert c.call('tools/call', {'name': 'unknown'})['error']['code'] == -32602
            assert c.call('tools/call', {'name': 'set_tempo', 'arguments': {'bpm': -1}})['error']['code'] == -32602
            for raw in [b'{invalid}\n', b'\xff\n', b'{}\n']:
                c.process.stdin.write(raw)
                c.process.stdin.flush()
                assert 'error' in c.receive()
            assert c.call('ping')['result'] == {}
        elif mode == 'limits':
            c.initialize()
            for data in [b' ' * 65537 + b'\n', b'{"q":' * 40 + b'0' + b'}' * 40 + b'\n']:
                c.process.stdin.write(data)
                c.process.stdin.flush()
                assert c.receive()['error']['code'] == -32700
            assert c.call('ping')['result'] == {}, 'Recover after oversized/deep input'
        elif mode == 'lifecycle':
            c.initialize('2024-11-05')
            assert c.call('tools/list')['result']['tools']
            assert 'error' in c.call('initialize', {'protocolVersion': '2024-11-05', 'capabilities': {}, 'clientInfo': {}})
            c.send({'jsonrpc': '2.0', 'method': 'notifications/cancelled', 'params': {'requestId': 'unknown'}})
            assert c.call('ping')['result'] == {}, 'Unknown cancellation is harmless'
        else:
            raise AssertionError(mode)
    finally:
        c.close()
    print('PASS mcp.' + mode)


if __name__ == '__main__':
    assert len(sys.argv) == 3
    run(sys.argv[1], sys.argv[2])
