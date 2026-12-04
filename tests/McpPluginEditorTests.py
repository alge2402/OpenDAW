"""Round-trip a simulated editor through the real MCP stdio worker and local IPC."""
import base64
import json
import os
from pathlib import Path
import secrets
import sys
import tempfile
import time

from McpDurableHttpTests import fixture
from McpDurableStdioTests import worker
from McpHttpsTests import SecretAudit, control, tool


GET_FRAME = 'plugin_remote_window_get_frame'
# An 8×8 JPEG with a blue pixel. Pad its comment segment to exercise a response
# larger than the normal IPC budget without inflating the decoded dimensions.
JPEG = base64.b64decode(
    '/9j/4AAQSkZJRgABAQEAYABgAAD/2wBDAAMCAgMCAgMDAwMEAwMEBQgFBQQEBQoHBwYIDAoMDAsKCwsNDhIQDQ4RDgsLEBYQERMUFRUVDA8XGBYUGBIUFRT/2wBDAQMEBAUEBQkFBQkUDQsNFBQUFBQUFBQUFBQUFBQUFBQUFBQUFBQUFBQUFBQUFBQUFBQUFBQUFBQUFBQUFBQUFBT/wAARCAAIAAgDASIAAhEBAxEB/8QAHwAAAQUBAQEBAQEAAAAAAAAAAAECAwQFBgcICQoL/8QAtRAAAgEDAwIEAwUFBAQAAAF9AQIDAAQRBRIhMUEGE1FhByJxFDKBkaEII0KxwRVS0fAkM2JyggkKFhcYGRolJicoKSo0NTY3ODk6Q0RFRkdISUpTVFVWV1hZWmNkZWZnaGlqc3R1dnd4eXqDhIWGh4iJipKTlJWWl5iZmqKjpKWmp6ipqrKztLW2t7i5usLDxMXGx8jJytLT1NXW19jZ2uHi4+Tl5ufo6erx8vP09fb3+Pn6/8QAHwEAAwEBAQEBAQEBAQAAAAAAAAECAwQFBgcICQoL/8QAtREAAgECBAQDBAcFBAQAAQJ3AAECAxEEBSExBhJBUQdhcRMiMoEIFEKRobHBCSMzUvAVYnLRChYkNOEl8RcYGRomJygpKjU2Nzg5OkNERUZHSElKU1RVVldYWVpjZGVmZ2hpanN0dXZ3eHl6goOEhYaHiImKkpOUlZaXmJmaoqOkpaanqKmqsrO0tba3uLm6wsPExcbHyMnK0tPU1dbX2Nna4uPk5ebn6Onq8vP09fb3+Pn6/9oADAMBAAIRAxEAPwD8q3dpGLMSzE5JJySaKKKbbk227tgf/9k='
)
JPEG = JPEG[:2] + b'\xff\xfe' + (60002).to_bytes(2, 'big') + b'x' * 60000 + JPEG[2:]


def checked(reply):
    assert reply['ok'], reply
    return reply['data']


def test(server, host, root, env):
    image_file = root / 'editor-fixture.jpg'
    image_file.write_bytes(JPEG)
    audit = SecretAudit()
    with fixture(host, root, env, 'token-' + secrets.token_hex(16), audit):
        with worker(server, env, audit) as client, worker(server, env, audit) as other, \
                worker(server, env, audit, read_only=True) as reader:
            node = checked(tool(client, 'plugin_list_hosts'))['local_node']
            hosts = {'host_id': node}
            rows = checked(tool(client, 'plugin_get_state', hosts))['rows']
            assert len(rows) == 1, rows
            slot = rows[0]

            def target():
                scope = checked(tool(client, 'cluster_list_tracks', hosts))
                return dict(hosts, host_revision=scope['revision'],
                            host_generation=scope['projectGeneration'], song_id=scope['song'],
                            track_id=slot['channel'], slot_id=slot['id'])

            open_tool = 'plugin_request_remote_window'
            frame_info = 'plugin_remote_window_frame_info'
            input_tool = 'plugin_remote_window_input'
            status = 'plugin_get_remote_window_status'
            close = 'plugin_close_remote_window'
            assert client.write(open_tool, 'unauthorized', **target())['code'] == 'permission_denied'
            session = client.info()['session_id']
            control(root, 'grant_kontakt_attach', session)
            assert client.write(open_tool, 'wrong-track', **dict(target(), track_id='999'))['code'] == 'plugin_not_found'
            remote = client.write(open_tool, 'wrong-host', **dict(target(), host_id='other'))
            assert remote['code'] == 'host_unavailable', remote
            op = {'operation_id': checked(client.write(open_tool, 'open', **target()))['operation_id']}
            assert checked(tool(client, status, op))['status'] == 'approval_required'
            assert tool(client, GET_FRAME, op)['code'] == 'approval_required'
            assert tool(other, GET_FRAME, op)['code'] == 'not_found'
            assert tool(reader, GET_FRAME, op)['code'] == 'permission_denied'

            control(root, 'publish_editor')
            initial = client.call('tools/call', {'name': GET_FRAME, 'arguments': op})['result']
            assert not initial['isError'] and len(initial['content']) == 2, initial.keys()
            metadata, image = initial['content']
            value = initial['structuredContent']
            assert json.loads(metadata['text']) == value and '_editor_jpeg' not in value, value
            assert image['type'] == 'image' and image['mimeType'] == 'image/jpeg'
            assert base64.b64decode(image['data'], validate=True) == JPEG
            assert len(image['data']) > 65536
            frame = checked(value)
            assert (frame['width'], frame['height'], frame['image_width'], frame['image_height']) == (8, 8, 8, 8)
            assert tool(client, GET_FRAME, dict(op, after_frame_id=frame['frame_id']))['code'] == 'frame_unchanged'
            pointer = dict(op, frame_id=frame['frame_id'], action='down', x=4, y=4, button=1)
            control(root, 'grant_kontakt_attach', other.info()['session_id'])
            assert other.write(input_tool, 'competing', **pointer)['code'] == 'writer_conflict'
            control(root, 'publish_editor')
            pointer['frame_id'] = checked(tool(client, frame_info, op))['frame_id']
            reject = client.write(input_tool, 'bad-xy', **dict(pointer, x=8))
            assert reject['code'] == 'invalid_arguments', reject
            reject = client.write(input_tool, 'bad-frame', **dict(pointer, frame_id='999'))
            assert reject['code'] == 'stale_frame', reject
            control(root, 'block_editor_input', 'on')
            reject = client.write(input_tool, 'modal', **pointer)
            assert (reject['code'], reject['status'], reject['reason']) == (
                'window_input_rejected', 'rejected', 'modal_dialog_blocking')
            assert reject['window_active'] and reject['input_authorized']
            info = checked(tool(client, frame_info, op))
            assert info['input_status'] == 'rejected' and info['input_reason'] == 'modal_dialog_blocking'
            assert info['submitted_input_sequence'] == reject['input_sequence']
            assert info['delivered_input_sequence'] == info['input_sequence'] == '0'
            time.sleep(.035)
            control(root, 'block_editor_input', 'off')
            for index, event in enumerate((
                dict(action='move', x=4, y=4), dict(action='down', x=4, y=4, button=1),
                dict(action='up', x=4, y=4, button=1), dict(action='wheel', x=4, y=4, wheel_y=1),
                dict(action='key_down', key=65, text='a'), dict(action='key_up', key=65),
                dict(action='release'),
            )):
                if index:
                    # The policy also rate-limits already delivered input.
                    time.sleep(.035)
                control(root, 'publish_editor')
                info = checked(tool(client, frame_info, op))
                action = dict(op, frame_id=info['frame_id'], **event)
                queued = checked(client.write(input_tool, f'input-{index}', **action))
                assert queued['status'] == 'queued' and not queued['acknowledged'], queued
                updated = checked(tool(client, frame_info, op))
                assert updated['input_status'] == 'delivered'
                assert queued['input_sequence'] == updated['delivered_input_sequence'] == updated['input_sequence']

            def complete(command, rid, **args):
                pending = checked(client.write(command, rid, **dict(target(), **args)))
                result = checked(tool(client, 'cluster_get_operation', {'operation_id': pending['operation_id']}))
                assert result['status'] == 'completed', result
                return result['result']

            capture = complete('plugin_capture_state', 'capture')
            assert capture['state_captured'] and capture['state_bytes'] == 10, capture
            preset = complete('plugin_save_preset', 'save', name='C311 fixture state')
            listed = checked(tool(client, 'plugin_list_presets', hosts))
            assert any(row['id'] == preset['preset'] for row in listed['rows'])
            restored = complete('plugin_set_preset', 'load', preset_id=preset['preset'])
            assert restored['state_crc'] == capture['state_crc']

            control(root, 'expire_editor')
            assert tool(client, GET_FRAME, op)['code'] == 'frame_unavailable'
            image_file.write_bytes(JPEG + b'x' * 6000)
            control(root, 'publish_editor')
            assert tool(client, GET_FRAME, op)['code'] == 'invalid_frame'
            assert checked(client.write(close, 'close', **op))['plugin_retained']
            assert tool(client, GET_FRAME, op)['code'] == 'window_closed'
            assert len(checked(tool(client, 'plugin_get_state', hosts))['rows']) == 1

            op = {'operation_id': checked(client.write(open_tool, 'reopen', **target()))['operation_id']}
            image_file.write_bytes(JPEG)
            control(root, 'publish_editor')
            checked(tool(client, GET_FRAME, op))
            control(root, 'revoke_editor_client', session)
            assert tool(client, GET_FRAME, op)['code'] in ('not_found', 'permission_denied', 'window_closed')


if __name__ == '__main__':
    with tempfile.TemporaryDirectory(prefix='od-editor-mcp-') as name:
        root = Path(name)
        env = dict(os.environ, OPENDAW_AI_PIPE_SUFFIX='editor-' + secrets.token_hex(8))
        if os.name != 'nt':
            sockets = root / 'ipc'
            sockets.mkdir(mode=0o700)
            env['XDG_RUNTIME_DIR'] = str(sockets)
        test(*sys.argv[1:], root, env)
