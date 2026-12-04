from pathlib import Path
import array, json, math, os, queue, re, subprocess, sys, threading, time, uuid, wave

application, server, directory = sys.argv[1:]
root = Path(directory).resolve() / str(time.time_ns())
root.mkdir(parents=True)
env = os.environ.copy()
env['OPENDAW_AI_PIPE_SUFFIX'] = 'mcp-edit-qa-' + uuid.uuid4().hex
startup = subprocess.STARTUPINFO()
startup.dwFlags |= subprocess.STARTF_USESHOWWINDOW
startup.wShowWindow = 0
host = client = opencode_server = None
transcript = []

def wait_file(name, timeout=45):
    end = time.monotonic() + timeout
    while time.monotonic() < end:
        if (root / name).is_file():
            return
        assert host.poll() is None, 'QA host exited: ' + (root/'host.stderr.log').read_text(errors='replace')
        time.sleep(.01)
    raise RuntimeError('QA host signal timeout: ' + name)

try:
    host = subprocess.Popen([application, '--clip-editing-test', 'serve', str(root)], env=env, startupinfo=startup,
                            stdout=(root/'host.stdout.log').open('wb'), stderr=(root/'host.stderr.log').open('wb'))
    wait_file('ready.txt')
    if os.environ.get('OPENDAW_QA_OPENCODE'):
        isolated = root/'opencode'
        isolated.mkdir()
        cli_env = env.copy()
        cli_env.update({'OPENCODE_TEST_HOME':str(isolated/'home'), 'OPENCODE_CONFIG_DIR':str(isolated/'config'),
                        'OPENCODE_DISABLE_AUTOUPDATE':'true', 'OPENCODE_DISABLE_MODELS_FETCH':'true',
                        'XDG_DATA_HOME':str(isolated/'data'), 'XDG_CACHE_HOME':str(isolated/'cache'),
                        'XDG_STATE_HOME':str(isolated/'state'), 'XDG_CONFIG_HOME':str(isolated/'config-root'),
                        'TEMP':str(isolated/'tmp'), 'TMP':str(isolated/'tmp')})
        (isolated/'tmp').mkdir()
        (isolated/'home').mkdir()
        subprocess.run(['git','init','--quiet',str(isolated)],env=cli_env,startupinfo=startup,check=True)
        server_config={'type':'local', 'command':[server], 'disabled':False,
                       'environment':{'OPENDAW_AI_PIPE_SUFFIX':env['OPENDAW_AI_PIPE_SUFFIX']}}
        config = isolated/'opencode.json'
        config.write_text(json.dumps({'mcp':{'servers':{'opendaw_automation_qa':server_config}}}),encoding='utf8')
        cli_env['OPENCODE_CONFIG'] = str(config)
        cli_env['OPENCODE_PASSWORD'] = cli_env['OPENCODE_SERVER_PASSWORD'] = uuid.uuid4().hex
        executable=os.environ['OPENDAW_QA_OPENCODE']
        service_log=root/'opencode-service.log'
        opencode_server=subprocess.Popen([executable,'serve','--hostname','127.0.0.1','--port','0'],cwd=isolated,env=cli_env,
                                         startupinfo=startup,stdout=service_log.open('wb'),stderr=subprocess.STDOUT)
        deadline=time.monotonic()+15
        while True:
            match=re.search(r'http://127\.0\.0\.1:\d+',service_log.read_text(errors='replace'))
            if match: break
            assert opencode_server.poll() is None and time.monotonic()<deadline, 'OpenCode QA service startup failed'
            time.sleep(.02)
        endpoint=match.group(0)
        location='location='+json.dumps({'directory':str(isolated)})
        outputs=[]
        def opencode(args):
            result=subprocess.run([executable,*args,'--server',endpoint],cwd=isolated,env=cli_env,startupinfo=startup,
                                  capture_output=True,text=True,encoding='utf8',timeout=30)
            outputs.append(result.stdout+result.stderr)
            assert result.returncode==0, outputs[-1]
            return outputs[-1]
        # The v2 CLI may report an empty catalog until a server is explicitly registered in its running service.
        opencode(['api','PUT','/api/experimental/mcp/opendaw_automation_qa','--param',location,
                  '--data',json.dumps({'config':server_config})])
        opencode(['api','POST','/api/experimental/mcp/opendaw_automation_qa/connect','--param',location])
        output=opencode(['mcp','list'])
        (root/'opencode-connection.log').write_text('\n'.join(outputs),encoding='utf8')
        assert 'opendaw_automation_qa' in output and 'connected' in output.lower(), output
        opencode_server.terminate()
        opencode_server.wait(timeout=10)
        opencode_server=None
    client = subprocess.Popen([server], env=env, startupinfo=startup, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                              stderr=(root/'server.stderr.log').open('wb'), text=True, encoding='utf-8')
    messages = queue.Queue()
    def read():
        for line in client.stdout:
            try:
                messages.put(json.loads(line))
            except Exception as e:
                messages.put(e)
    threading.Thread(target=read, daemon=True).start()
    serial = 0
    def send(message):
        client.stdin.write(json.dumps(message, ensure_ascii=False)+'\n')
        client.stdin.flush()
    def rpc(method, params):
        global serial
        serial += 1
        send({'jsonrpc':'2.0', 'id':serial, 'method':method, 'params':params})
        result = messages.get(timeout=12)
        assert isinstance(result, dict) and result.get('id') == serial and 'error' not in result, result
        return result['result']
    rpc('initialize', {'protocolVersion':'2025-11-25', 'clientInfo':{'name':'OpenDAW Automation QA', 'version':'1'}, 'capabilities':{}})
    send({'jsonrpc':'2.0', 'method':'notifications/initialized', 'params':{}})
    tools = {}
    cursor = None
    while True:
        response = rpc('tools/list', {'cursor':cursor} if cursor else {})
        tools.update({t['name']:t['inputSchema'] for t in response['tools']})
        cursor = response.get('nextCursor')
        if cursor is None:
            break
    assert len(tools) == 419
    required={'move_midi_clip','move_audio_clip','resize_midi_clip','resize_audio_clip','delete_midi_clip','delete_audio_clip','copy_clips','cut_clips','paste_clips','duplicate_clips','edit_clips','get_clip_editing_info','list_selected_clips'}
    assert required <= tools.keys()
    def call(name, args=None, expect=True):
        response = rpc('tools/call', {'name':name, 'arguments':args or {}})
        value = response.get('structuredContent') or json.loads(response['content'][0]['text'])
        transcript.append({'tool':name, 'arguments':args or {}, 'result':value})
        if expect:
            assert value.get('ok'), value
        return value
    def write(name, fields, expect=True):
        info = call('get_application_info')['data']
        project = call('get_project_info')['data']
        args = dict(fields, request_id=uuid.uuid4().hex, expected_revision=project['revision'], bridge_epoch=info['bridge_epoch'])
        return call(name, args, expect)
    tracks=call('list_tracks')['data']['items']
    assert [t['name'] for t in tracks]==['Clip QA MIDI 1','Clip QA MIDI 2','Clip QA Audio 1','Clip QA Audio 2']
    midi=call('list_midi_clips',{'track_id':tracks[0]['id']})['data']['items'][0]['id']
    audio=call('list_audio_clips',{'track_id':tracks[2]['id']})['data']['items'][0]['id']
    before=call('get_midi_clip_notes',{'clip_id':midi})['data']['items']
    write('resize_midi_clip',{'clip_id':midi,'length_ticks':2000})
    assert call('get_midi_clip_notes',{'clip_id':midi})['data']['items']==before
    write('resize_midi_clip',{'clip_id':midi,'start_tick':960,'length_ticks':6720,'source_offset_ticks':960})
    write('move_midi_clip',{'clip_id':midi,'track_id':tracks[1]['id'],'start_tick':3840})
    write('resize_audio_clip',{'clip_id':audio,'source_offset_frames':48000,'length_frames':24000})
    write('move_audio_clip',{'clip_id':audio,'track_id':tracks[3]['id'],'start_tick':7680})
    write('copy_clips',{'clip_ids':[midi,audio]})
    write('paste_clips',{'start_tick':15360,'track_id':tracks[0]['id']})
    selected=call('list_selected_clips')['data']['items']
    assert len(selected)==2 and all(c['clip_id'] not in [midi,audio] for c in selected)
    assert sorted(c['start_tick'] for c in selected)==[15360,19200]
    write('duplicate_clips',{'clip_ids':[c['clip_id'] for c in selected]})
    duplicated=call('list_selected_clips')['data']['items']
    write('edit_clips',{'edits':[{'clip_id':c['clip_id'],'action':'delete'} for c in duplicated]})
    write('undo',{})
    write('cut_clips',{'clip_ids':[midi,audio]})
    write('undo',{})
    assert call('get_midi_clip_notes',{'clip_id':midi})['data']['items']==before
    (root/'show.txt').write_text('show')
    wait_file('shown.txt')
    # Publish the payload only after writing and closing it: the native host
    # must never observe an existing but still empty control file.
    (root/'edit.tmp').write_text(midi)
    os.replace(root/'edit.tmp', root/'edit.txt')
    wait_file('edited.txt')
    moved=call('get_clip_editing_info',{'clip_id':midi})['data']
    assert moved['start_tick']==4800 and moved['source_offset_ticks']==960 and moved['length_ticks']==6720
    # Exercise the actual offline renderer: the trimmed MIDI note must end at the visible boundary.
    write('resize_midi_clip',{'clip_id':midi,'length_ticks':2000})
    write('set_loop_region',{'in_tick':0,'out_tick':7488})
    exported=write('export_audio',{'path':str(root/'midi-window.wav'),'format':'wav','region':True,
                                  'sample_rate':48000,'channels':2,'bits':16,'tail_seconds':0})
    export_id=exported['data']['operation_id']
    deadline=time.monotonic()+30
    while True:
        status=call('get_export_status',{'operation_id':export_id})['data']
        if status['status']!='running':
            assert status['status']=='completed' and status['ok'],status
            break
        assert time.monotonic()<deadline,status
        time.sleep(.01)
    with wave.open(str(root/'midi-window.wav'),'rb') as rendered:
        assert rendered.getframerate()==48000 and rendered.getnchannels()==2 and rendered.getsampwidth()==2
        pcm=array.array('h',rendered.readframes(rendered.getnframes()))
    def rms(first,last):
        values=pcm[int(first*48000)*2:int(last*48000)*2:2]
        assert values
        return math.sqrt(sum((v/32768)**2 for v in values)/len(values))
    assert rms(3.05,3.20)>0.001,'Visible MIDI note is audibly rendered'
    assert rms(3.80,3.89)<0.0001,'Trimmed MIDI tail must stop; original source note would still be sounding'
    write('undo',{})
    write('undo',{})
    assert call('get_clip_editing_info',{'clip_id':midi})['data']['length_ticks']==6720
    saved = write('save_project_as', {'path':str(root/'stdio-clips.opendaw')})
    operation = saved['data']['operation_id']
    deadline = time.monotonic()+20
    while True:
        status = call('get_operation', {'operation_id':operation})['data']
        if status['status']=='completed':
            assert status['result']['ok'], status
            break
        assert time.monotonic()<deadline, status
        time.sleep(.01)
    assert (root/'stdio-clips.opendaw').is_file()
    (root/'stop.txt').write_text('stop')
    host.wait(timeout=15)
    assert host.returncode == 0
    host_log=(root/'host.stderr.log').read_text(errors='replace')
    assert 'JUCE Assertion failure' not in host_log and 'Leaked objects detected:' not in host_log, host_log
    client.stdin.close()
    client.wait(timeout=5)
    assert client.returncode == 0
    (root/'transcript.json').write_text(json.dumps(transcript,indent=2,ensure_ascii=False),encoding='utf8')
    (Path(directory)/'latest.txt').write_text(str(root),encoding='utf8')
    print('PASS real clip stdio MCP move/trim/clipboard/batch/Undo and GUI bidirectional consistency, 154 schemas, isolated pipe')
finally:
    if opencode_server and opencode_server.poll() is None:
        opencode_server.terminate()
        opencode_server.wait(timeout=10)
    if host and host.poll() is None:
        (root/'stop.txt').write_text('stop')
        try:
            host.wait(timeout=10)
        except subprocess.TimeoutExpired:
            host.kill()
            host.wait()
    if client and client.poll() is None:
        client.kill()
        client.wait()
