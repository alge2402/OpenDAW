from TestSubprocess import hidden_startup
"""Real MCP stdio/native host, with explicitly simulated four-output callback.
Physical hardware and human hearing are separate desktop acceptance evidence.
"""
from pathlib import Path
import json, math, os, queue, struct, subprocess, sys, threading, time, uuid, wave

app, server, directory = sys.argv[1:]
root = Path(directory).resolve() / str(time.time_ns())
root.mkdir(parents=True)
env = os.environ.copy()
env['OPENDAW_AI_PIPE_SUFFIX'] = 'dj-stdio-qa-' + uuid.uuid4().hex
startup = hidden_startup()
host = client = None
transcript = []
serial = 0


def wait_file(name, timeout=60):
    deadline = time.monotonic() + timeout
    while not (root/name).exists():
        assert host.poll() is None, (root/'host.stderr.log').read_text(errors='replace')
        assert time.monotonic() < deadline, name
        time.sleep(.01)


def start():
    global host, client, messages
    for name in ('ready.txt', 'stop.txt', 'finished.txt', 'capture.txt', 'captured.txt'):
        (root/name).unlink(missing_ok=True)
    host = subprocess.Popen([app, '--dj-gui-test', 'serve', str(root)], env=env, startupinfo=startup,
                            stdout=(root/'host.stdout.log').open('ab'), stderr=(root/'host.stderr.log').open('ab'))
    wait_file('ready.txt')
    client = subprocess.Popen([server], env=env, startupinfo=startup, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                              stderr=(root/'server.stderr.log').open('ab'), text=True, encoding='utf8')
    messages = queue.Queue()
    stream = client.stdout
    def reader():
        for line in stream:
            try:
                messages.put(json.loads(line))
            except Exception as error:
                messages.put(error)
    threading.Thread(target=reader, daemon=True).start()
    rpc('initialize', {'protocolVersion': '2025-11-25', 'clientInfo': {'name': 'DJ QA', 'version': '1'}, 'capabilities': {}})
    send({'jsonrpc': '2.0', 'method': 'notifications/initialized', 'params': {}})


def send(value):
    client.stdin.write(json.dumps(value, ensure_ascii=False)+'\n')
    client.stdin.flush()


def rpc(method, params):
    global serial
    serial += 1
    send({'jsonrpc': '2.0', 'id': serial, 'method': method, 'params': params})
    value = messages.get(timeout=15)
    assert isinstance(value, dict) and value.get('id') == serial and 'error' not in value, value
    return value['result']


def call(name, args=None, expect=True):
    result = rpc('tools/call', {'name': name, 'arguments': args or {}})
    value = result.get('structuredContent') or json.loads(result['content'][0]['text'])
    transcript.append({'tool': name, 'arguments': args or {}, 'result': value})
    if expect:
        assert value.get('ok'), value
    return value


def write(name, args=None):
    for _ in range(5):
        status = call('get_dj_status')
        values = dict(args or {}, request_id=uuid.uuid4().hex, expected_revision=status['revision'],
                      expected_dj_revision=status['dj_revision'], bridge_epoch=status['bridge_epoch'])
        result = call(name, values, expect=False)
        if result.get('code') != 'stale_dj_revision':
            assert result.get('ok'), result
            return result
    raise AssertionError('DJ settings did not settle')


def until(callback, timeout=30):
    deadline = time.monotonic()+timeout
    while True:
        value = callback()
        if value:
            return value
        assert time.monotonic() < deadline, 'DJ completion timeout'
        time.sleep(.02)


def job():
    value = until(lambda: (s if (s := call('dj_get_workspace_status')['data'])['phase'] != 1 else None))
    assert value['phase'] == 2, value
    return value


def deck_ready(deck):
    return until(lambda: (s if (s := call('get_dj_deck', {'deck': deck})['data'])['phase'] == 2 and s['analysis'] else None))


def finish():
    global host, client
    client.stdin.close()
    client.wait(timeout=10)
    client = None
    (root/'stop.txt').write_text('STOP', encoding='utf8')
    host.wait(timeout=20)
    assert host.returncode == 0 and (root/'finished.txt').exists()
    host = None


try:
    for name, frequency in [('Titel Ä.wav', 440), ('Titel 雨.wav', 880)]:
        with wave.open(str(root/name), 'wb') as output:
            output.setparams((2, 2, 48000, 0, 'NONE', 'not compressed'))
            frames = bytearray()
            for n in range(48000*8):
                x = int(6000*math.sin(2*math.pi*frequency*n/48000))
                frames += struct.pack('<hh', x, x)
            output.writeframes(frames)
    start()
    catalog = {}
    cursor = None
    while True:
        page = rpc('tools/list', {'cursor': cursor} if cursor else {})
        catalog.update({tool['name']: tool['inputSchema'] for tool in page['tools']})
        cursor = page.get('nextCursor')
        if cursor is None:
            break
    assert len(catalog) == 419
    baseline = json.loads((Path(__file__).parent/'fixtures/mcp-pre-dj-schemas.json').read_text(encoding='utf8'))
    assert len(baseline) == 154 and all(catalog[name] == schema for name, schema in baseline.items())
    before = call('get_project_info')['data']
    write('set_dj_mode', {'enabled': True})
    for deck, name in enumerate(('Titel Ä.wav', 'Titel 雨.wav')):
        write('load_dj_deck', {'deck': deck, 'path': str(root/name)})
        deck_ready(deck)
    write('dj_add_library_folder', {'path': str(root)})
    until(lambda: not call('list_dj_library')['data']['scanning'])
    assert len(call('list_dj_library')['data']['items']) == 2
    write('dj_set_bpm', {'deck': 0, 'bpm': 120})
    write('dj_set_bpm', {'deck': 1, 'bpm': 128})
    write('dj_set_hot_cue', {'deck': 0, 'slot': 7, 'seconds': 1.25, 'name': 'Übergang 雨', 'colour': 4281558681})
    write('dj_add_fx', {'deck': 0, 'kind': 'filter'})
    effects = until(lambda: (s if (s := call('list_dj_fx', {'deck': 0})['data'])['items'] and s['items'][0]['available'] else None))
    slot = effects['items'][0]['slot_id']
    controls = call('get_dj_fx_parameters', {'deck': 0, 'slot_id': slot})['data']['items']
    assert {p['id'] for p in controls} == {'cutoff', 'highpass', 'mix'}
    write('dj_set_fx_parameter', {'deck': 0, 'slot_id': slot, 'parameter': 'cutoff', 'value': 1})
    write('dj_set_headphone_cue', {'deck': 1, 'enabled': True})
    write('dj_set_crossfader', {'value': 0, 'curve': 'linear'})
    write('dj_set_master', {'value': 1})
    write('dj_start_recording', {'path': str(root/'Actual Master.wav')})
    write('dj_play', {'deck': 0})
    write('dj_play', {'deck': 1})
    time.sleep(.55)
    for value in (.25, .5, .75, 1):
        write('dj_set_crossfader', {'value': value})
        time.sleep(.18)
    time.sleep(.45)
    write('dj_stop_recording')
    record = until(lambda: (s if (s := call('dj_get_recording_status')['data'])['phase'] == 5 else None))
    assert record['error'] == 0 and int(record['written_frames']) > 48000
    recorded = (root/'Actual Master.wav').read_bytes()
    assert recorded[:4] == b'RIFF' and recorded[8:12] == b'WAVE'
    offset = 12
    pcm = None
    while offset+8 <= len(recorded):
        chunk, size = struct.unpack_from('<4sI', recorded, offset)
        if chunk == b'fmt ':
            encoding, channels, rate = struct.unpack_from('<HHI', recorded, offset+8)
            assert (encoding, channels, rate) == (3, 2, 48000)
        if chunk == b'data':
            pcm = struct.unpack_from('<'+'f'*(size//4), recorded, offset+8)[::2]
            break
        offset += 8+size+(size & 1)
    assert pcm and len(pcm) == int(record['written_frames'])
    first = next(n for n, x in enumerate(pcm) if abs(x) > .0001)
    def amplitude(samples, frequency):
        real = sum(x*math.cos(2*math.pi*frequency*n/48000) for n, x in enumerate(samples))
        imaginary = sum(x*math.sin(2*math.pi*frequency*n/48000) for n, x in enumerate(samples))
        return 2*math.hypot(real, imaginary)/len(samples)
    early, late = pcm[first+4800:first+14400], pcm[-14400:-4800]
    levels = {'early_a': amplitude(early, 440), 'early_b': amplitude(early, 880),
              'late_a': amplitude(late, 440), 'late_b': amplitude(late, 880)}
    assert levels['early_a'] > .12 and levels['early_b'] < .005, levels
    assert levels['late_b'] > .12 and levels['late_a'] < .005, levels
    assert all(math.isfinite(x) for x in pcm) and max(map(abs, pcm)) < .3
    for deck in (0, 1):
        write('dj_pause', {'deck': deck})
    for extension in ('flac', 'mp3'):
        write('dj_export_mix', {'source': str(root/'Actual Master.wav'), 'path': str(root/('Mix.'+extension)), 'format': extension})
        job()
        write('load_dj_deck', {'deck': 1, 'path': str(root/('Mix.'+extension))})
        imported = deck_ready(1)
        assert imported['duration'] > 1 and imported['load_failed'] is False
    write('load_dj_deck', {'deck': 1, 'path': str(root/'Actual Master.wav')})
    imported = deck_ready(1)
    assert abs(imported['duration'] - int(record['written_frames'])/48000) < .001
    write('dj_seek', {'deck': 0, 'seconds': .75})
    write('dj_set_loop', {'deck': 0, 'action': 'set', 'in_seconds': .5, 'out_seconds': 1.5})
    write('dj_set_midi_crossfader', {'channel': 2, 'controller': 10})
    write('dj_save_session', {'path': str(root/'Native DJ.odj')})
    assert not job()['dirty']
    (root/'capture.txt').write_text('capture', encoding='utf8')
    wait_file('captured.txt')
    after = call('get_project_info')['data']
    assert before['revision'] == after['revision'] and before['modified'] == after['modified']
    finish()
    # A physically new app process restores the independent .odj state.
    start()
    write('set_dj_mode', {'enabled': True})
    write('dj_open_session', {'path': str(root/'Native DJ.odj')})
    assert not job()['dirty']
    restored = deck_ready(0)
    assert restored['hot_cues'][7]['name'] == 'Übergang 雨' and restored['loop']['enabled'] and not restored['playing']
    assert restored['position_seconds'] == .75
    state = call('get_dj_status')['data']
    assert state['midi_channel'] == 2 and state['midi_controller'] == 10
    assert call('list_dj_fx', {'deck': 0})['data']['items'][0]['kind'] == 0
    finish()
    (root/'result.json').write_text(json.dumps({'passed': True, 'tools': 228, 'old_schemas': 154,
        'native_process_restart': True, 'recorded_frames': record['written_frames'], 'master_levels': levels, 'hardware_simulated': True,
        'human_hearing_test': False, 'physical_multichannel_test': False, 'calls': len(transcript)}, indent=2), encoding='utf8')
    print('DJ STDIO PASS:', root)
finally:
    (root/'transcript.json').write_text(json.dumps(transcript, ensure_ascii=False, indent=2), encoding='utf8')
    for process in (client, host):
        if process and process.poll() is None:
            process.terminate()
            try:
                process.wait(timeout=10)
            except subprocess.TimeoutExpired:
                process.kill()
