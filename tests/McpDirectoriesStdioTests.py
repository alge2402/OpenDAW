"""Real Windows app, named pipe and stdio acceptance; only isolated QA files."""
import array
import json
import math
import os
from pathlib import Path
import struct
import subprocess
import sys
import time
import uuid
from McpProtocolTests import Client

app, server, destination, plugin, font = sys.argv[1:6]
root = Path(destination).resolve() / uuid.uuid4().hex
root.mkdir(parents=True)
os.environ['OPENDAW_AI_PIPE_SUFFIX'] = 'multiple-directories-' + uuid.uuid4().hex
startup = subprocess.STARTUPINFO()
startup.dwFlags |= subprocess.STARTF_USESHOWWINDOW
startup.wShowWindow = 0
host = client = None
transcript = []
serial = 0
session = 0


def start():
    global host, client, session
    session += 1
    for name in ('ready.txt', 'stop.txt'):
        (root/name).unlink(missing_ok=True)
    host = subprocess.Popen([app, '--track-fx-test', 'serve_mcp', str(root), plugin, font],
                            startupinfo=startup,
                            stdout=(root/f'host-{session}.stdout.log').open('wb'),
                            stderr=(root/f'host-{session}.stderr.log').open('wb'))
    deadline = time.monotonic()+120
    while not (root/'ready.txt').exists():
        assert host.poll() is None, 'QA application exited before readiness'
        assert time.monotonic() < deadline, 'QA application readiness deadline'
        time.sleep(.02)
    client = Client(server)
    client.initialize()


def stop():
    global client, host
    (root/'stop.txt').write_text('stop')
    assert host.wait(timeout=20) == 0
    client.close()
    client = None
    stderr = (root/f'host-{session}.stderr.log').read_text(errors='replace')
    assert 'JUCE Assertion failure' not in stderr and 'Leaked objects detected:' not in stderr
    host = None


def call(name, args=None, success=True):
    result = client.call('tools/call', {'name': name, 'arguments': args or {}})['result']
    value = result.get('structuredContent') or json.loads(result['content'][0]['text'])
    transcript.append({'session': session, 'tool': name, 'arguments': args or {}, 'result': value})
    if success:
        assert value.get('ok'), value
    return value


def write(name, args=None, success=True):
    global serial
    serial += 1
    info = call('get_application_info')['data']
    revision = call('get_project_info')['revision']
    values = dict(args or {}, request_id=f'mcp-directories-{serial}',
                  expected_revision=revision, bridge_epoch=info['bridge_epoch'])
    return call(name, values, success)


def wait_file(operation):
    deadline = time.monotonic()+30
    while True:
        state = call('get_operation', {'operation_id': operation})
        if state['data']['status'] == 'completed':
            assert state['data']['result']['ok'], state
            return
        assert time.monotonic() < deadline, state
        time.sleep(.01)


def export(path):
    started = write('export_audio', {'path': str(path), 'bits': 32, 'realtime_pacing': False})
    deadline = time.monotonic()+45
    while True:
        status = call('get_export_status', {'operation_id': started['data']['operation_id']})['data']
        if status['status'] != 'running':
            assert status['status'] == 'completed' and status['ok'], status
            return status
        assert time.monotonic() < deadline, status
        time.sleep(.02)


def pcm(path):
    data = path.read_bytes()
    assert data[:4] == b'RIFF' and data[8:12] == b'WAVE'
    at = 12
    while at+8 <= len(data):
        tag, size = struct.unpack_from('<4sI', data, at)
        if tag == b'fmt ':
            encoding, channels, rate = struct.unpack_from('<HHI', data, at+8)
            assert encoding == 3 and channels == 2 and rate == 48000
        if tag == b'data':
            result = array.array('f')
            result.frombytes(data[at+8:at+8+size])
            assert result and all(math.isfinite(x) for x in result)
            return result
        at += 8+size+(size & 1)
    raise AssertionError('WAV data chunk missing')


try:
    start()
    approved = call('list_approved_directories')['data']
    assert approved['count'] == 3 and approved['session_only']
    assert {Path(x['path']).name for x in approved['items']} == {'projects', 'fonts', 'exports'}
    assert all(x['available'] for x in approved['items'])
    info = call('get_application_info')['data']
    assert info['tool_count'] == 419 and info['active_tool_count'] == 415 and info['unsupported_tool_count'] == 4
    denied = write('export_audio', {'path': str(root/'outside.wav')}, False)
    assert denied['code'] == 'path_denied' and not (root/'outside.wav').exists()
    original = (root/'ready.txt').read_text().strip()
    write('set_track_mute', {'track_id': original, 'value': True})
    tracks = []
    for name, pitch in [('Violin', 60), ('Viola', 64), ('Cello', 67)]:
        track = write('create_midi_track', {'name': name})['data']['id']
        tracks.append(track)
        write('assign_soundfont_instrument', {'track_id': track, 'font_id': '0', 'bank': 0, 'program': 48})
        clip = write('create_midi_clip', {'track_id': track, 'name': name, 'bar': 1, 'length_ticks': 1920})['data']['id']
        write('add_midi_note', {'clip_id': clip, 'pitch': pitch, 'start_tick': 0, 'length_ticks': 1600, 'velocity': 90})
    group = write('create_submix_group', {'name': 'STRINGS', 'colour': 0xff55aa88, 'index': 0, 'track_ids': tracks})['data']['id']
    assert call('get_submix_group', {'group_id': group})['data']['member_ids'] == tracks
    write('update_submix_group', {'group_id': group, 'name': 'STREICHER 日本', 'volume': .5})
    half = root/'exports/strings-half.wav'
    half_status = export(half)
    write('set_track_volume', {'track_id': group, 'value': 1.0})
    full = root/'exports/strings-full.wav'
    full_status = export(full)
    a, b = pcm(half), pcm(full)
    assert len(a) == len(b)
    peak = max(abs(x) for x in b)
    error = max(abs(x-y*.5) for x, y in zip(a, b))
    assert peak > .001 and error < 2e-6, (peak, error)
    write('edit_submix', {'action': 'assign', 'track_id': tracks[1], 'group_id': '0'})
    assert len(call('get_submix_group', {'group_id': group})['data']['member_ids']) == 2
    write('undo')
    assert len(call('get_submix_group', {'group_id': group})['data']['member_ids']) == 3
    write('redo')
    assert len(call('get_submix_group', {'group_id': group})['data']['member_ids']) == 2
    for folder in ('projects', 'fonts', 'exports'):
        saved = write('save_project_as', {'path': str(root/folder/'STRINGS.opendaw')})
        wait_file(saved['data']['operation_id'])
    snapshot = call('get_submix_group', {'group_id': group})['data']
    stop()
    start()
    opened = write('open_project', {'path': str(root/'projects/STRINGS.opendaw')})
    wait_file(opened['data']['operation_id'])
    restored = call('get_submix_group', {'group_id': group})['data']
    assert restored == snapshot, (restored, snapshot)
    assert call('get_track', {'track_id': tracks[1]})['data']['submix_id'] == '0'
    stop()
    report = {'passed': True, 'real_named_pipe_and_stdio': True, 'independent_application_restart': True,
              'three_explicit_qa_grants': True, 'outside_rejected': True,
              'midi_tracks': tracks, 'group_id': group, 'full_scale_peak': peak,
              'half_fader_maximum_pcm_error': error, 'half_export': half_status,
              'full_export': full_status, 'human_listening': False}
    (root/'acceptance.json').write_text(json.dumps(report, indent=2, ensure_ascii=False), encoding='utf8')
    print('PASS real Windows app/stdio: three grants, rejected outside write, STRINGS with three MIDI/SoundFont tracks, fader PCM, membership, Undo/Redo, independent reopen')
finally:
    (root/'transcript.json').write_text(json.dumps(transcript, indent=2, ensure_ascii=False), encoding='utf8')
    (root/'stop.txt').write_text('stop')
    if client is not None and client.process.poll() is None:
        client.process.terminate()
        client.process.wait(timeout=10)
    if host is not None and host.poll() is None:
        host.terminate()
        host.wait(timeout=10)
