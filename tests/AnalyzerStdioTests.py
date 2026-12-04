from TestSubprocess import hidden_startup
from pathlib import Path
import json, math, os, queue, struct, subprocess, sys, threading, time, uuid

app, server, destination, font = sys.argv[1:5]
root=Path(destination)/str(time.time_ns());root.mkdir(parents=True)
env=os.environ.copy();env['OPENDAW_AI_PIPE_SUFFIX']='analyzer-stdio-qa-'+uuid.uuid4().hex
startup = hidden_startup()
host=None;client=None;transcript=[]
def wait_file(name,seconds=120):
    deadline=time.monotonic()+seconds
    while not (root/name).exists():
        assert host.poll() is None, 'Analyzer QA host exited'
        assert time.monotonic()<deadline, name
        time.sleep(.01)
try:
    host=subprocess.Popen([app,'--analyzer-test','serve',str(root),font],env=env,startupinfo=startup,
                          stdout=(root/'host.stdout.log').open('wb'),stderr=(root/'host.stderr.log').open('wb'))
    wait_file('ready.txt')
    client=subprocess.Popen([server],env=env,startupinfo=startup,stdin=subprocess.PIPE,stdout=subprocess.PIPE,
                            stderr=(root/'server.stderr.log').open('wb'),text=True,encoding='utf8')
    messages=queue.Queue()
    def reader():
        for line in client.stdout:
            try: messages.put(json.loads(line))
            except Exception as error: messages.put(error)
    threading.Thread(target=reader,daemon=True).start()
    serial=0
    def send(value):
        client.stdin.write(json.dumps(value,ensure_ascii=False)+'\n');client.stdin.flush()
    def rpc(method,params):
        global serial
        serial+=1;send({'jsonrpc':'2.0','id':serial,'method':method,'params':params})
        value=messages.get(timeout=15);assert isinstance(value,dict) and value.get('id')==serial and 'error' not in value,value
        return value['result']
    rpc('initialize',{'protocolVersion':'2025-11-25','clientInfo':{'name':'Analyzer QA','version':'1'},'capabilities':{}})
    send({'jsonrpc':'2.0','method':'notifications/initialized','params':{}})
    catalog={};cursor=None
    while True:
        page=rpc('tools/list',{'cursor':cursor} if cursor else {})
        catalog.update({t['name']:t['inputSchema'] for t in page['tools']})
        cursor=page.get('nextCursor')
        if cursor is None:break
    assert len(catalog) == 419
    frozen=json.loads((Path(__file__).parent/'fixtures/mcp-pre-analyzer-schemas.json').read_text(encoding='utf8'))
    assert all(catalog[t['name']]==t['inputSchema'] for t in frozen)
    def call(name,args=None,expect=True):
        response=rpc('tools/call',{'name':name,'arguments':args or {}})
        value=response.get('structuredContent') or json.loads(response['content'][0]['text'])
        transcript.append({'tool':name,'arguments':args or {},'result':value})
        if expect:assert value.get('ok'),value
        return value
    before=call('get_project_info')['data'];info=call('get_application_info')['data']
    capabilities=call('get_analyzer_capabilities')['data'];assert capabilities['read_only'] and capabilities['max_parallel_jobs']==1
    tracks=call('list_tracks')['data']['items'];assert len(tracks)==8
    track=next(t for t in tracks if t['name']=='Violinen')
    selected=[t['id'] for t in tracks if t['name'] in ['Violinen','Brass Ensemble','Bass','Drums']]
    def terminal(analysis):
        deadline=time.monotonic()+120
        while True:
            status=call('get_analysis_status',{'analysis_id':analysis})['data']
            if status['status']!='running':
                assert status['status']=='completed',status
                return status
            assert time.monotonic()<deadline
            time.sleep(.02)
    started=call('start_combined_analysis',{'revision':before['revision'],'track_ids':selected,'master':True,'key_root':0})['data']
    analysis=started['analysis_id'];terminal(analysis)
    summary=call('get_analysis_summary',{'analysis_id':analysis})['data'];assert not summary['stale'] and not summary['project_changes'] and len(summary['audio'])==5
    assert call('list_analysis_findings',{'analysis_id':analysis,'revision':'0'},expect=False)['code']=='stale_revision'
    master_findings=call('list_analysis_findings',{'analysis_id':analysis,'track_id':'0'})['data']['items']
    assert all(f['track_id']=='0' for f in master_findings), 'Unset other-track IDs must not match master track 0'
    findings=[];offset=0
    while True:
        page=call('list_analysis_findings',{'analysis_id':analysis,'offset':offset,'limit':2})['data'];findings+=page['items']
        offset=page['next_offset']
        if offset is None:break
    chromatic=[f for f in findings if f['code']=='outside_key'];assert chromatic and all(not f['objective'] for f in chromatic)
    finding=call('get_analysis_finding',{'analysis_id':analysis,'finding_id':chromatic[0]['finding_id']})['data'];assert finding['track_id']==track['id'] and finding['note_id']!='0' and finding['reason']
    assert call('get_harmony_analysis',{'analysis_id':analysis,'limit':2})['data']['items']
    call('get_frequency_conflicts',{'analysis_id':analysis,'limit':2})
    metrics=call('get_track_audio_metrics',{'analysis_id':analysis,'track_id':track['id']})['data'];assert metrics['processing']=='track_pre_master' and metrics['integrated_lufs'] is not None
    master=call('get_track_audio_metrics',{'analysis_id':analysis,'track_id':'0'})['data'];assert master['processing']=='master_mix'
    series=call('get_analysis_series',{'analysis_id':analysis,'track_id':track['id'],'limit':2})['data'];assert len(series['items'])==2 and series['next_offset']==2
    (root/'show.txt').write_text('show');wait_file('shown.txt')
    after=call('get_project_info')['data'];assert after['revision']==before['revision'] and after['modified']==before['modified']
    assert call('start_midi_analysis',{'revision':'0'},expect=False)['code']=='stale_revision'
    # Existing edits remain separately authorized, revision/epoch protected.
    changed=call('rename_track',{'track_id':track['id'],'name':'Violinen QA renamed','request_id':uuid.uuid4().hex,'expected_revision':before['revision'],'bridge_epoch':info['bridge_epoch']})
    assert call('get_analysis_summary',{'analysis_id':analysis})['data']['stale']
    undo=call('undo',{'request_id':uuid.uuid4().hex,'expected_revision':changed['revision'],'bridge_epoch':info['bridge_epoch']})
    # Cancel is a read-only job-control operation and never enters Undo history.
    pending=call('start_audio_analysis',{'track_ids':selected,'master':True})['data']['analysis_id']
    call('cancel_analysis',{'analysis_id':pending})
    deadline=time.monotonic()+10
    while True:
        status=call('get_analysis_status',{'analysis_id':pending})['data']
        if status['status']!='running':break
        assert time.monotonic()<deadline;time.sleep(.01)
    assert status['status']=='cancelled',status
    # An existing external file is measured without importing or changing it.
    wave=root/'controlled-clipping.wav';samples=[max(-1.,min(1.,1.5*math.sin(2*math.pi*1000*i/48000))) for i in range(48000)]
    data=struct.pack('<'+'f'*len(samples),*samples)
    wave.write_bytes(b'RIFF'+struct.pack('<I',36+len(data))+b'WAVEfmt '+struct.pack('<IHHIIHH',16,3,1,48000,192000,4,32)+b'data'+struct.pack('<I',len(data))+data)
    original=wave.read_bytes();external=call('start_audio_analysis',{'path':str(wave)})['data']['analysis_id'];terminal(external)
    measured=call('get_track_audio_metrics',{'analysis_id':external,'track_id':'0'})['data'];assert int(measured['full_scale_samples'])>1000 and measured['processing']=='external_read_only' and wave.read_bytes()==original
    assert call('get_project_info')['data']['revision']==undo['revision']
    (root/'analysis-summary.json').write_text(json.dumps(summary,indent=2),encoding='utf8')
    (root/'musical-findings.json').write_text(json.dumps(findings,indent=2),encoding='utf8')
    (root/'stop.txt').write_text('stop');assert host.wait(timeout=15)==0
    stderr=(root/'host.stderr.log').read_text(errors='replace');assert 'JUCE Assertion failure' not in stderr and 'Leaked objects detected:' not in stderr
    client.stdin.close();assert client.wait(timeout=10)==0
    print('PASS analyzer actual stdio MCP, 154 schemas, rendered tracks/master, traceable uncertain findings, GUI navigation, stale revision, cancellation and external read-only analysis')
finally:
    (root/'transcript.json').write_text(json.dumps(transcript,indent=2,ensure_ascii=False),encoding='utf8')
    (root/'stop.txt').write_text('stop')
    for process in [client,host]:
        if process is not None and process.poll() is None:
            process.terminate()
            try:process.wait(timeout=10)
            except subprocess.TimeoutExpired:process.kill();process.wait()
