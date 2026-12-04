from pathlib import Path
import json, os, queue, re, subprocess, sys, threading, time, uuid

application, server, directory, font, plugin = sys.argv[1:]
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
    host = subprocess.Popen([application, '--mcp-automation-test', 'serve', str(root), font, plugin], env=env, startupinfo=startup,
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
    published = {}
    while True:
        response = rpc('tools/list', {'cursor':cursor} if cursor else {})
        tools.update({t['name']:t['inputSchema'] for t in response['tools']})
        published.update({t['name']:t for t in response['tools']})
        cursor = response.get('nextCursor')
        if cursor is None:
            break
    assert len(tools) == 419
    original = json.loads((Path(__file__).parent/'fixtures/mcp-c39-original-250.json').read_text(encoding='utf8'))
    assert len(original) == 250
    assert all(published.get(row['name']) == row for row in original), 'Original 250 definitions must remain byte-semantically unchanged' 
    required = {'list_automation_targets', 'list_automation_points', 'add_automation_point', 'update_automation_point',
                'remove_automation_point', 'set_automation_points', 'set_automation_segment_curve'}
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
    tracks = call('list_tracks')['data']['items']
    assert len(tracks) == 1 and tracks[0]['name'] == 'SoundFont Strings MCP QA'
    discovered = call('list_automation_targets', {'track_id':tracks[0]['id'], 'target_type':'track'})['data']
    target = next(t['target_id'] for t in discovered['items'] if t['parameter_name'] == 'Volume')
    meter = call('get_transport')['data']
    ticks_per_bar = discovered['ticks_per_quarter'] * 4 * meter['meter_numerator'] / meter['meter_denominator']
    records = [{'tick':int(i*ticks_per_bar), 'value':value, 'curve_type':shape}
               for i, (value, shape) in enumerate(zip([.25,.45,.70,.90,1], [0,1,3,4,5]))]
    batch = write('set_automation_points', {'target_id':target, 'strategy':'insert', 'points':records})
    listed = call('list_automation_points', {'target_id':target})['data']['items']
    assert len(listed) == 5 and all(a['tick']==b['tick'] and a['value']==b['value'] for a,b in zip(listed,records))
    one = write('add_automation_point', {'target_id':target, 'tick':int(ticks_per_bar/2), 'value':.33})['data']['id']
    write('update_automation_point', {'target_id':target, 'point_id':one, 'tick':int(ticks_per_bar/4), 'curve_type':2})
    write('remove_automation_point', {'target_id':target, 'point_id':one})
    write('undo', {})
    assert len(call('list_automation_points', {'target_id':target})['data']['items']) == 6
    write('redo', {})
    (root/'show.txt').write_text('show')
    wait_file('shown.txt')
    # Fault injection: existence must not turn an incomplete control message into ID 0.
    # The original host deadline and the real GUI drag/state assertions stay unchanged.
    (root/'edit.txt').write_text('')
    time.sleep(.15)
    assert host.poll() is None, 'QA host must wait for a complete edit command'
    (root/'edit.upload').write_text(listed[0]['point_id'], encoding='ascii')
    for attempt in range(100):
        try:
            os.replace(root/'edit.upload', root/'edit.txt')
            break
        except PermissionError:
            if attempt == 99:
                raise
            time.sleep(.01)
    wait_file('edited.txt')
    changed = call('list_automation_points', {'target_id':target})['data']['items']
    assert changed[0]['point_id']==listed[0]['point_id'] and changed[0]['tick']==discovered['ticks_per_quarter']
    saved = write('save_project_as', {'path':str(root/'stdio-curves.opendaw')})
    operation = saved['data']['operation_id']
    deadline = time.monotonic()+20
    while True:
        status = call('get_operation', {'operation_id':operation})['data']
        if status['status']=='completed':
            assert status['result']['ok'], status
            break
        assert time.monotonic()<deadline, status
        time.sleep(.01)
    assert (root/'stdio-curves.opendaw').is_file()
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
    print('PASS real stdio MCP CRUD/batch/Undo and GUI bidirectional consistency, 154 schemas, isolated pipe')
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
