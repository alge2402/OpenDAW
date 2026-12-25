"""Opt-in Windows load test against the isolated native host and real MCP stdio worker."""
import argparse
from collections import Counter
import ctypes
import csv
from ctypes import wintypes
import json
import math
import os
from pathlib import Path
import shutil
import statistics
import struct
import subprocess
import time
import uuid
import wave

from McpProtocolTests import Client


def wait(get, predicate=bool, timeout=180):
    until = time.monotonic() + timeout
    while time.monotonic() < until:
        result = get()
        if predicate(result):
            return result
        time.sleep(0.1)
    raise RuntimeError(f"Timed out. Last status: {result!r}")


def read_json(path):
    try:
        return json.loads(path.read_bytes())
    except (OSError, ValueError):
        return {}


def process_usage(process):
    class Memory(ctypes.Structure):
        _fields_ = [('cb', wintypes.DWORD), ('faults', wintypes.DWORD)] + [
            (field, ctypes.c_size_t) for field in ('peak', 'working', 'peak_paged', 'paged',
            'peak_nonpaged', 'nonpaged', 'pagefile', 'peak_pagefile', 'private')]
    handle = wintypes.HANDLE(int(process._handle))
    created, stopped, kernel, user = (ctypes.c_ulonglong() for _ in range(4))
    if not ctypes.windll.kernel32.GetProcessTimes(handle, ctypes.byref(created), ctypes.byref(stopped),
            ctypes.byref(kernel), ctypes.byref(user)):
        raise ctypes.WinError()
    mem = Memory()
    mem.cb = ctypes.sizeof(mem)
    if not ctypes.windll.psapi.GetProcessMemoryInfo(handle, ctypes.byref(mem), mem.cb):
        raise ctypes.WinError()
    return dict(cpu_seconds=(kernel.value + user.value) * 1e-7, working_bytes=mem.working,
                peak_working_bytes=mem.peak, private_bytes=mem.private)


class Daw:
    def __init__(self, client):
        self.client = client
        self.revision = None
        self.epoch = None
        self.calls = []
        self.checked('get_project_info')

    def request(self, name, args=None, write=False, identity=None):
        args = dict(args or {})
        if write:
            args.update(identity or self.identity())
        start = time.perf_counter()
        reply = self.client.call('tools/call', {'name': name, 'arguments': args})['result']
        self.calls.append((name, round((time.perf_counter() - start) * 1000, 3)))
        response = json.loads(reply['content'][0]['text'])
        self.revision = response.get('revision', self.revision)
        self.epoch = response.get('bridge_epoch', self.epoch)
        return response

    def identity(self):
        return dict(request_id=uuid.uuid4().hex, expected_revision=self.revision, bridge_epoch=self.epoch)

    def checked(self, name, args=None, write=False, identity=None):
        reply = self.request(name, args, write, identity)
        assert reply['ok'], (name, reply)
        return reply['data']

    def write(self, tool, **args):
        return self.checked(tool, args, True)

    def file(self, name, **args):
        operation = self.write(name, **args)['operation_id']
        return wait(lambda: self.checked('get_operation', {'operation_id': operation}),
                    lambda row: row['status'] == 'completed')

    def editor(self):
        return self.checked('get_soundfont_editor')

    def sf(self, tool, **args):
        return self.write(tool, expected_editor_revision=self.editor()['editor_revision'], **args)

    def sf_job(self, tool, **args):
        job = self.sf(tool, **args)['job_id']
        row = wait(self.editor, lambda state: not state['busy'] and state['last_job_id'] == job)
        assert row['job_state'] == 'completed', row
        return row


def sounds(work):
    library = work / 'qa-samples'
    library.mkdir()
    paths = []
    for index in range(6):
        path = library / f'Percussion {index + 1}.wav'
        with wave.open(str(path), 'wb') as sound:
            sound.setparams((1, 2, 48000, 0, 'NONE', 'not compressed'))
            sound.writeframes(b''.join(struct.pack('<h', int(18000 * math.exp(-n / (950 + index * 190))
                * math.sin(2 * math.pi * (55 + index * 97) * n / 48000))) for n in range(9600)))
        paths.append(str(path))
    account = subprocess.check_output(['whoami', '/user', '/fo', 'csv', '/nh'], text=True).strip()
    sid = next(csv.reader([account]))[1]
    subprocess.run(['icacls', str(library), '/deny', f'*{sid}:(WD,AD)'], check=True, stdout=subprocess.DEVNULL)
    try:
        (library / 'write-probe.tmp').touch(exist_ok=False)
    except PermissionError:
        return paths
    raise AssertionError('The fixture sample directory must disallow creating files')


def project(daw, work, process):
    def health(track):
        return daw.checked('get_track', {'track_id': track})['plugins']

    def settled():
        return wait(lambda: read_json(work / 'host-status.json'), lambda status: status.get('active_revision') == daw.revision
                    and status.get('revision') == daw.revision and not status.get('pending') and not status.get('building'))

    def attach(track, name):
        options = daw.checked('list_vst3_instruments', {'query': name, 'limit': 32})['items']
        matches = [row for row in options if row['name'].casefold() == name.casefold() and row['available']]
        assert len(matches) == 1, (name, options)
        row = matches[0]
        return daw.write('attach_vst3_instrument', track_id=track, **{
            key: row[key] for key in ('plugin_key', 'class_id', 'version')})

    def add_effect(track, query):
        rows = daw.checked('list_available_fx_plugins', {'search': query})['items']
        row = next(item for item in rows if query.casefold() in item['name'].casefold())
        return daw.write('add_track_fx', track_id=track, plugin_class_id=row['plugin_class_id'])

    def measure(label, source, seconds=3):
        start = time.monotonic()
        before = process_usage(process)
        daw.write('set_song_position', tick=0)
        daw.write('play')
        until = time.monotonic() + seconds
        while time.monotonic() < until:
            daw.checked('get_transport')
            time.sleep(.1)
        daw.write('stop')
        end = process_usage(process)
        return dict(label=label, seconds=time.monotonic()-start, cpu_seconds=end['cpu_seconds']-before['cpu_seconds'],
                    active_tracks=source, **{key: value for key, value in end.items() if key != 'cpu_seconds'},
                    audio=read_json(work / 'host-status.json'))

    paths = sounds(work)
    daw.write('set_tempo', bpm=128)
    drums = daw.write('edit_submix', action='create', name='Drum Bus')['id']
    synths = daw.write('edit_submix', action='create', name='Synth Bus')['id']
    names = ['Kick Sampler', 'Percussion Sampler', 'SoundFont Drums', 'Massive', 'Absynth 6', 'Massive X', 'Kontakt 8']
    tracks = {name: daw.write('create_midi_track', name=name)['id'] for name in names}
    for index, name in enumerate(names):
        daw.write('edit_submix', action='assign', track_id=tracks[name], group_id=drums if index < 3 else synths)
        daw.write('set_track_volume', track_id=tracks[name], value=.3)
    for name in names[:2]:
        track = tracks[name]
        daw.write('assign_sampler_instrument', track_id=track)
        daw.write('set_sampler_settings', track_id=track, drumkit=True, voices=16)
        result = daw.file('load_sampler_samples', track_id=track, paths=paths, first_note=36, one_shot=True)
        assert result['outcome'] == 'succeeded', result

    # Exercise both editor entry points against precisely the same WAVs.
    daw.sf('edit_soundfont_editor', scope='project', action='new', name='EDM percussion')
    daw.sf_job('soundfont_file', action='import', path=paths[0])
    daw.sf('edit_soundfont_editor', scope='project', action='new', name='EDM percussion', discard=True)
    daw.sf_job('soundfont_import_samples', paths=paths, first_note=36)
    preset = daw.checked('get_soundfont_editor', {'section': 'presets'})['items'][0]
    daw.sf('edit_soundfont_editor', scope='preset', action='put', id=preset['id'], bank=128, program=9)
    daw.sf_job('soundfont_file', action='export', path=str(work / 'EDM Drums.sf2'))

    node = daw.checked('get_application_info')['cluster_readiness']['local_node']['nodeId']
    def target():
        catalog = daw.checked('cluster_list_tracks', {'host_id': node})
        return dict(host_id=node, host_revision=catalog['revision'], host_generation=catalog['projectGeneration'],
                    song_id=catalog['song'])
    daw.write('soundfont_scan_library', **target())
    font = wait(lambda: daw.checked('soundfont_search_presets', {'host_id': node, 'bank': 128, 'program': 9})['rows'])[0]
    operation = daw.write('soundfont_assign_to_track', **target(), track_id=tracks[names[2]],
                          sha256=font['sha256'], bank=128, program=9)['operation_id']
    result = wait(lambda: daw.checked('cluster_get_operation', {'operation_id': operation}),
                  lambda row: row['status'] == 'completed')
    assert result.get('outcome', 'succeeded') == 'succeeded', result
    inserts = [add_effect(drums, 'VSTi-FX Compressor'), add_effect(synths, 'VSTi-FX Chorus')]
    for name in names[3:5]:
        attach(tracks[name], name)
    initial = settled()
    healthy_before = {name: health(tracks[name]) for name in names[3:5]}
    for name in names[5:]:
        attach(tracks[name], name)
    overlap_start = time.time_ns() // 1_000_000
    clips = []
    for index in range(120):
        name = names[index % len(names)]
        clip = daw.write('create_midi_clip', track_id=tracks[name], name=f'{name} {index+1:03}',
                         bar=1 + (index // len(names)) * 2, length_ticks=7680)['id']
        notes = [dict(pitch=(36 + ((step + index) % 6) if name in names[:3] else
                       43 + ((step * 5 + index) % 24)), start_tick=step * 240, length_ticks=120 + step % 3 * 20,
                       velocity=75 + step % 5 * 6, channel=10 if name == names[2] else 1) for step in range(32)]
        daw.write('midi_create_notes', clip_id=clip, notes=notes)
        clips.append(clip)
    during = read_json(work / 'host-status.json')
    after = settled()
    health_all = {name: health(tracks[name]) for name in names[3:]}
    for name, slots in healthy_before.items():
        if slots and slots[0].get('loaded'):
            assert health_all[name][0]['load']['operation_id'] == slots[0]['load']['operation_id'], name
    scope_start = time.time_ns() // 1_000_000
    for i, clip in enumerate(clips[:28]):
        identity = daw.identity()
        args = dict(clip_id=clip, pitch=46, start_tick=123, length_ticks=80, velocity=100)
        one = daw.checked('add_midi_note', args, True, identity)
        if i == 0:
            committed = daw.revision
            assert daw.checked('add_midi_note', args, True, identity) == one
            assert daw.revision == committed
    targets = daw.checked('list_automation_targets')['items']
    wanted = {tracks[names[0]], tracks[names[2]], tracks[names[3]], drums, synths}
    automated = 0
    for lane in targets:
        if str(lane.get('track_id', lane.get('channel_id'))) not in wanted:
            continue
        if lane.get('parameter_kind') not in ('volume', 'pan'):
            continue
        for tick in (0, 1920, 3840, 7680):
            daw.write('add_automation_point', target_id=lane['target_id'], tick=tick,
                      value=.35 if tick % 3840 else .7)
            automated += 1
    assert automated > 0, targets[:8]
    after_edits = settled()
    scope_end = time.time_ns() // 1_000_000
    def identity(slots):
        return [(slot['id'], slot.get('loaded'), slot.get('host_pid'), slot.get('load', {}).get('operation_id'))
                for slot in slots]
    assert all(identity(health(tracks[name])) == identity(health_all[name]) for name in names[3:])
    playback = measure('EDM', len(tracks))
    saved = work / 'OpenDAW-MCP-EDM-Stress.opendaw'
    status = daw.file('save_project_as', path=str(saved))
    assert status['outcome'] == 'succeeded' and saved.is_file(), status
    reopen = daw.file('open_project', path=str(saved))
    assert reopen['outcome'] == 'succeeded', reopen
    after_reopen = settled()
    listed = [row for track in tracks.values() for row in
              daw.checked('list_midi_clips', {'track_id': track, 'limit': 64})['items']]
    assert len(listed) == 120 and sum(row['notes'] for row in listed) == 3868
    render = daw.write('export_audio', path=str(work / 'Full Mix.wav'), sample_rate=48000, bits=16,
                       tail_seconds=0.25, realtime_pacing=False)
    def export_status(op):
        return wait(lambda: daw.checked('get_export_status', {'operation_id': op}),
                    lambda row: row['status'] != 'running')
    render = export_status(render['operation_id'])
    if render['status'] != 'completed':
        stem = daw.write('export_stems', path=str(work / 'Native Stems'), track_ids=[tracks[names[0]], tracks[names[1]], tracks[names[2]]],
                         processing='dry', sample_rate=48000, bits=16, tail_seconds=.25, realtime_pacing=False)
        stem = export_status(stem['operation_id'])
    else:
        stem = None
    rendered = list((work / 'Native Stems').glob('*.wav')) if stem is not None else [work / 'Full Mix.wav']
    def wave_info(path):
        with wave.open(str(path), 'rb') as audio:
            return dict(name=path.name, frames=audio.getnframes(), rate=audio.getframerate(), channels=audio.getnchannels())
    pcm = [wave_info(path) for path in sorted(rendered)]
    assert pcm and all(item['frames'] > 0 and item['rate'] == 48000 for item in pcm), (stem, render, pcm)
    recovery = {}
    isolated = {module.casefold() for module in read_json(work / 'plan.json').get('isolate', [])}
    if 'massive x.vst3' in isolated:
        track = tracks['Massive X']
        slot = health(track)[0]
        assert slot.get('host_state') == 'running', slot
        identity = daw.identity()
        stop = daw.checked('stop_isolated_plugin', {'slot_id': slot['id']}, True, identity)
        assert daw.checked('stop_isolated_plugin', {'slot_id': slot['id']}, True, identity) == stop
        stopped = wait(lambda: health(track)[0], lambda row: row['host_state'] == 'stopped', timeout=12)
        assert stopped['host_pid'] == slot['host_pid'] and not stopped['loaded'], stopped
        daw.write('add_midi_note', clip_id=clips[0], pitch=40, start_tick=130, length_ticks=80, velocity=100)
        settled()
        assert health(track)[0]['host_pid'] == slot['host_pid'] and not health(track)[0]['loaded']
        stopped_save = daw.file('save_project_as', path=str(work / 'EDM stopped-slot copy.opendaw'))
        assert stopped_save['outcome'] == 'succeeded', stopped_save
        daw.write('retry_plugin_slot', slot_id=slot['id'])
        restarted = wait(lambda: health(track)[0], lambda row: row.get('host_state') == 'running'
                         and row['host_pid'] != slot['host_pid'], timeout=30)
        settled()
        recovery.update(stopped=stopped, restarted=restarted, stopped_save=stopped_save)
        # Keep the original with its failed slot. Render a second private copy
        # with just that known unavailable track deliberately removed.
        if not health(tracks['Kontakt 8'])[0]['loaded']:
            daw.write('track_delete', track_id=tracks['Kontakt 8'])
            settled()
            mix = daw.write('export_audio', path=str(work / 'Isolated Mix.wav'), sample_rate=48000, bits=16,
                            tail_seconds=.25, realtime_pacing=False)
            mix = export_status(mix['operation_id'])
            assert mix['status'] == 'completed' and mix['peak'] > .0001, mix
            recovery['isolated_mix'] = mix
    return dict(clip_count=len(listed), notes=sum(row['notes'] for row in listed), automation_points=automated,
                recovery=recovery,
                tracks=tracks, inserts=inserts, initial=initial, during=during, after=after, after_edits=after_edits,
                plugins=health_all, playback=playback, save=status, reopen=reopen, after_reopen=after_reopen,
                render=render, stem=stem, rendered_pcm=pcm, overlap_start=overlap_start, edit_interval_ms=[scope_start, scope_end])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('work', 'host', 'server', 'scanner', 'registry', 'modules'):
        parser.add_argument(f'--{name}', type=Path, required=True)
    parser.add_argument('--preflight-ms', type=int, help="Override the preflight budget for the private test fixture")
    parser.add_argument('--load-ms', type=int, help="Override the host load budget for the private fixture")
    parser.add_argument('--isolate', action='append', default=[], metavar='MODULE')
    args = parser.parse_args()
    roots = args.work.resolve()
    roots.mkdir(parents=True, exist_ok=False)
    (roots / 'plugins').mkdir()
    shutil.copyfile(args.registry, roots / 'plugins' / 'registry.xml')
    plan = dict(scanner=str(args.scanner.resolve()),
        modules=[str(args.modules / name) for name in ('Massive.vst3', 'Massive X.vst3', 'Kontakt 8.vst3', 'Absynth 6.vst3', 'VSTi-FX')])
    plan['isolate'] = args.isolate
    if args.load_ms is not None:
        plan['load_ms'] = args.load_ms
    if args.preflight_ms is not None:
        plan['preflight_ms'] = args.preflight_ms
    (roots / 'plan.json').write_text(json.dumps(plan))
    env = dict(os.environ, OPENDAW_AI_PIPE_SUFFIX='mcp-edm-' + uuid.uuid4().hex)
    started = time.monotonic()
    proof = {}
    daw = None
    with (roots / 'host.log').open('wb') as out:
        host = subprocess.Popen([str(args.host.resolve()), 'mcp_vst3_stress', str(roots)], env=env,
            stdout=out, stderr=subprocess.STDOUT, creationflags=subprocess.CREATE_NO_WINDOW)
        try:
            wait(lambda: (roots / 'ready.txt').exists(), timeout=20)
            wait(lambda: read_json(roots / 'host-status.json').get('scanner') == 3, timeout=420)
            client = Client(str(args.server.resolve()), env)
            try:
                client.initialize()
                daw = Daw(client)
                proof.update(project(daw, roots, host))
            finally:
                client.close()
        finally:
            (roots / 'stop.txt').touch()
            try:
                host.wait(timeout=25)
            except subprocess.TimeoutExpired:
                host.kill()
                host.wait(timeout=5)
            if daw and daw.calls:
                timings = sorted(elapsed for _, elapsed in daw.calls)
                proof.update(calls=len(timings), median_ms=statistics.median(timings),
                             p95_ms=timings[math.ceil(.95*len(timings))-1], maximum_ms=timings[-1])
                (roots / 'mcp-timings.json').write_text(json.dumps(daw.calls))
            proof['wall_seconds'] = time.monotonic() - started
            proof['host_exit'] = host.returncode
            diagnostic = roots / 'diagnostics' / 'diagnostics.jsonl'
            if diagnostic.exists():
                events = [json.loads(line) for line in diagnostic.read_bytes().splitlines()]
                proof['graph_reasons'] = dict(Counter(row['detail'].split('reason=')[-1] for row in events
                    if row['code'] == 'GRAPH_BUILD_BEGIN' and 'reason=' in row['detail']))
                proof['attempts'] = [row for row in events if row['code'] in
                    ('PLUGIN_SLOT_PREPARING', 'PLUGIN_RESTORE_FAILED', 'PREFLIGHT_FAILED')]
                if 'edit_interval_ms' in proof:
                    low, high = proof['edit_interval_ms']
                    proof['new_slot_loads_during_edits'] = sum(row['code'] == 'PLUGIN_SLOT_PREPARING' and
                        low <= row['time_ms'] <= high for row in events)
            (roots / 'results.json').write_text(json.dumps(proof, indent=2))
    print(json.dumps({key: value for key, value in proof.items() if key != 'attempts'}, indent=2))
    assert proof['host_exit'] == 0 and proof['new_slot_loads_during_edits'] == 0


if __name__ == '__main__':
    main()
