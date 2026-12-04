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
    for index, frequency in enumerate((440,660,880,1100)):
        with wave.open(str(root/f'Own synthetic {index}.wav'),'wb') as output:
            output.setparams((2,2,48000,0,'NONE','own synthetic'))
            output.writeframes(b''.join(struct.pack('<hh',int(5000*math.sin(2*math.pi*frequency*n/48000)),int(5000*math.sin(2*math.pi*frequency*n/48000))) for n in range(48000*6)))
    start()
    catalog={};cursor=None
    while True:
        page=rpc('tools/list',{'cursor':cursor} if cursor else {})
        catalog.update({t['name']:t['inputSchema'] for t in page['tools']});cursor=page.get('nextCursor')
        if not cursor:break
    frozen=json.loads((Path(__file__).parent/'fixtures/mcp-pre-dj-phase4-schemas.json').read_text(encoding='utf8'))
    assert len(catalog) == 419 and len(frozen)==203 and all(catalog[n]==s for n,s in frozen.items())
    before=call('get_project_info')['data']
    write('set_dj_mode',{'enabled':True})
    write('dj_add_library_folder',{'path':str(root)})
    library=until(lambda:(s if not (s:=call('list_dj_library')['data'])['scanning'] and len(s['items'])==4 else None))
    tracks=sorted(library['items'],key=lambda t:t['title'])
    playlist=write('dj_create_playlist',{'name':'Own Automix Ä 雨'})['data']['playlist_id']
    write('dj_playlist_add_tracks',{'playlist_id':playlist,'track_ids':[t['id'] for t in tracks]})
    first=call('get_dj_playlist',{'playlist_id':playlist,'limit':2})['data']
    assert len(first['items'])==2 and first['next_offset']==2
    write('dj_edit_automix_queue',{'action':'replace','playlist_id':playlist})
    write('dj_set_automix_settings',{'profile':'simple_fade','seconds_mode':True,'seconds':.5,'match_tempo':False})
    recording=root/'Own actual automix.wav'
    write('dj_start_recording',{'path':str(recording)})
    write('dj_start_automix')
    until(lambda:call('get_dj_automix_status')['data']['phase']==6,timeout=20)
    write('dj_pause_automix')
    paused=call('get_dj_status')['data'];time.sleep(.2)
    stable=call('get_dj_status')['data']
    assert paused['crossfader']==stable['crossfader'] and [d['position_seconds'] for d in paused['decks']]==[d['position_seconds'] for d in stable['decks']]
    write('dj_resume_automix')
    phase_history=[]
    def completion():
        state=call('get_dj_automix_status')['data']
        key=(state['phase'],state['cursor'],state['skipped_files'])
        if not phase_history or key!=tuple(phase_history[-1]['key']):
            phase_history.append(dict(key=key,automix=state,decks=call('get_dj_status')['data']))
            (root/'phase-history.json').write_text(json.dumps(phase_history,ensure_ascii=True,indent=2))
        return state if state['phase']==8 else None
    complete=until(completion,timeout=40)
    assert complete['completed_transitions']==3 and complete['skipped_files']==0, (complete,call('get_dj_status')['data'])
    write('dj_stop_recording')
    record=until(lambda:(s if (s:=call('dj_get_recording_status')['data'])['phase']==5 else None))
    assert record['error']==0 and int(record['written_frames'])>48000*20
    data=recording.read_bytes();offset=12;pcm=None
    while offset+8<=len(data):
        kind,size=struct.unpack_from('<4sI',data,offset)
        if kind==b'data':pcm=struct.unpack_from('<'+'f'*(size//4),data,offset+8)[::2];break
        offset+=8+size+(size&1)
    assert pcm and all(math.isfinite(x) for x in pcm)
    peak=max(map(abs,pcm));rms=math.sqrt(sum(x*x for x in pcm)/len(pcm))
    assert .05<peak<.3 and .02<rms<.15
    queue_state=call('get_dj_automix_queue')['data'];assert queue_state['cursor']==4 and len(queue_state['items'])==4
    assert all(t['mix_out'] is not None for t in queue_state['items'][:3]) and all(t['mix_in'] is not None for t in queue_state['items'][1:])
    for extension in ('flac','mp3'):
        write('dj_export_mix',{'source':str(recording),'path':str(root/f'Own automix.{extension}'),'format':extension});job()
    write('dj_save_session',{'path':str(root/'Own phase4 session.odj')});assert not job()['dirty']
    after=call('get_project_info')['data'];assert before['revision']==after['revision'] and before['modified']==after['modified']
    (root/'capture.txt').write_text('capture');wait_file('captured.txt')
    finish();start();write('set_dj_mode',{'enabled':True});write('dj_open_session',{'path':str(root/'Own phase4 session.odj')});assert not job()['dirty']
    restored=call('get_dj_automix_queue')['data'];settings=call('get_dj_automix_settings')['data']
    assert restored['items']==queue_state['items'] and restored['cursor']==4 and settings['seconds']==.5 and settings['profile']=='simple_fade'
    assert call('get_dj_automix_status')['data']['phase']==0 and not any(d['playing'] for d in call('get_dj_status')['data']['decks'])
    until(lambda:all(d['phase']==2 for d in call('get_dj_status')['data']['decks']))
    write('dj_start_automix')
    assert call('get_dj_automix_status')['data']['phase'] not in (7,9)
    write('dj_stop_automix')
    for deck in (0,1):write('dj_pause',{'deck':deck})
    finish()
    (root/'result.json').write_text(json.dumps(dict(passed=True,tools=419,unchanged_previous_schemas=203,transitions=3,recorded_seconds=len(pcm)/48000,peak=peak,rms=rms,session_restart=True,prepared_points_restored=True,hardware_simulated=True,human_hearing=False,calls=len(transcript)),indent=2),encoding='utf8')
    print('DJ PHASE4 STDIO PASS:',root)
finally:
    (root/'transcript.json').write_text(json.dumps(transcript,ensure_ascii=False,indent=2),encoding='utf8')
    for process in (client,host):
        if process and process.poll() is None:
            process.terminate()
            try:process.wait(timeout=10)
            except subprocess.TimeoutExpired:process.kill()
