"""Verify the Kontakt catalogue and permission gates without requiring a licensed plugin."""
import os
from pathlib import Path
import secrets
import sys
import tempfile

from McpDurableHttpTests import fixture
from McpDurableStdioTests import worker
from McpHttpsTests import SecretAudit, collect, control, tool, wait_for


def verify_registration(client):
    catalogue = collect(client)
    assert len(catalogue) == len({row['name'] for row in catalogue}) == 419
    cases = {
        'kontakt8_find_plugin': ('unexpected', {'unexpected': True}),
        'kontakt8_attach': ('track_id', {'track_id': True}),
        'kontakt8_get_status': ('track_id', {}),
        'kontakt8_search_instruments': ('root', {}),
        'kontakt8_list_snapshots': ('instrument_id', {'instrument_id': 7}),
        'kontakt8_prepare_load': ('instrument_id', {'track_id': '1'}),
        'kontakt8_finish_load': ('operation_id', {'track_id': '1'}),
    }
    registered = {row['name'] for row in catalogue if row['name'].startswith('kontakt8_')}
    assert registered == set(cases), registered
    info = tool(client, 'get_application_info')
    for name, (field, arguments) in cases.items():
        if name in ('kontakt8_attach', 'kontakt8_prepare_load', 'kontakt8_finish_load'):
            arguments.update(request_id='malformed-'+name, expected_revision=info['revision'],
                             bridge_epoch=info['data']['bridge_epoch'])
        error = client.call('tools/call', {'name': name, 'arguments': arguments})['error']
        assert error['code'] == -32602 and field in error['message'], (name, error)


def exercise(server, host, root, env):
    audit = SecretAudit()
    with fixture(host, root, env, 'token-' + secrets.token_hex(16), audit):
        approved = root/'approved'
        library = approved/'The Grandeur Library'
        for folder in ('Instruments', 'Snapshots/The Grandeur', 'Snapshots/Different Piano', 'Samples'):
            (library/folder).mkdir(parents=True)
        instrument = library/'Instruments'/'The Grandeur.nki'
        instrument.touch()
        (library/'Snapshots'/'The Grandeur'/'Concert Hall.nksn').touch()
        (library/'Snapshots'/'Different Piano'/'Misleading.nksn').touch()
        (library/'Samples'/'Unlisted.nki').touch()
        (library/'Only a registration marker.nicnt').touch()
        outsider = root/'not-approved'
        outsider.mkdir()

        with worker(server, env, audit) as client:
            verify_registration(client)
            assert tool(client, 'kontakt8_search_instruments', {'root': str(outsider)})['code'] == 'path_denied'

            unavailable = 'plugin_host_unavailable' if os.name == 'nt' else 'kontakt_platform_unavailable'
            assert tool(client, 'kontakt8_find_plugin')['code'] == unavailable
            assert tool(client, 'kontakt8_get_status', {'track_id': '1'})['code'] == unavailable

            def search(root_path, query, **filters):
                reply = tool(client, 'kontakt8_search_instruments',
                             dict(root=str(root_path), query=query, **filters))
                assert reply['ok'], reply
                return reply['data'] if reply['data']['state'] == 'ready' else None

            rows = wait_for(lambda: search(approved, 'piano', category='acoustic piano'))['items']
            assert len(rows) == 1, rows
            item = rows[0]
            assert item['name'] == 'The Grandeur' and item['library'] == 'The Grandeur'
            assert item['format'] == 'nki' and item['availability'] == 'file_present'
            assert wait_for(lambda: search(approved, 'Unlisted'))['items'] == []
            args = {'instrument_id': item['instrument_id']}
            snapshots = tool(client, 'kontakt8_list_snapshots', args)
            assert [row['name'] for row in snapshots['data']['items']] == ['Concert Hall'], snapshots
            assert client.write('kontakt8_attach', 'unauthorized', track_id='1')['code'] == 'permission_denied'
            prepare = dict(track_id='1', instrument_id=item['instrument_id'],
                           snapshot_id=snapshots['data']['items'][0]['snapshot_id'])
            finish = dict(track_id='1', operation_id='0'*32)
            assert client.write('kontakt8_prepare_load', 'prepare-denied', **prepare)['code'] == 'permission_denied'
            assert client.write('kontakt8_finish_load', 'finish-denied', **finish)['code'] == 'permission_denied'
            session = client.info()['session_id']
            control(root, 'grant_kontakt_attach', session)
            assert client.write('kontakt8_attach', 'attach-allowed', track_id='1')['code'] == unavailable
            assert client.write('kontakt8_prepare_load', 'prepare-still-denied', **prepare)['code'] == 'permission_denied'
            control(root, 'grant_kontakt_edit', session)
            assert client.write('kontakt8_prepare_load', 'prepare-allowed', **prepare)['code'] == unavailable
            assert client.write('kontakt8_finish_load', 'finish-allowed', **finish)['code'] == unavailable
            instrument.unlink()
            assert tool(client, 'kontakt8_list_snapshots', args)['code'] == 'instrument_unavailable'


if __name__ == '__main__':
    with tempfile.TemporaryDirectory(prefix='od-kontakt8-mcp-') as name:
        root = Path(name)
        env = dict(os.environ, OPENDAW_AI_PIPE_SUFFIX='kontakt8-' + secrets.token_hex(8))
        if os.name != 'nt':
            sockets = root/'ipc'
            sockets.mkdir(mode=0o700)
            env['XDG_RUNTIME_DIR'] = str(sockets)
        exercise(*sys.argv[1:], root, env)
    print('PASS Kontakt handshake, paginated registration, invalid arguments, catalogue and two write groups')
