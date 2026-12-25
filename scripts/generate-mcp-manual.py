"""Generate the editable bilingual MCP reference from the shipped tool catalog."""
import argparse
from itertools import groupby
import json
from pathlib import Path
import re


TERMS = {
    'tracks': ('Spuren und Transport', 'Tracks and transport'),
    'midi': ('MIDI und Clips', 'MIDI and clips'),
    'mixer': ('Mixer und Automation', 'Mixer and automation'),
    'instruments': ('Instrumente', 'Instruments'),
    'instrument editing': ('Instrumentenbearbeitung', 'Instrument editing'),
    'files': ('Dateien und Projekte', 'Files and projects'),
    'cluster': ('Cluster', 'Cluster'),
}
INSTRUMENT_FILES = {'load_vst3_preset', 'load_sampler_sample', 'load_sampler_samples',
                    'soundfont_import_samples'}
INSTRUMENT_EDITING = {'retry_plugin_slot', 'stop_isolated_plugin', 'load_vst3_program',
                      'soundfont_editor_preview', 'assign_sampler_instrument'}
EXAMPLES = {
    'set_tempo': {'bpm': 120},
    'create_midi_track': {'name': 'QA MIDI'},
    'set_dsp_worker_count': {'scope': 'offline', 'worker_count': 2},
    'set_dsp_processing_mode': {'scope': 'offline', 'mode': 'SERIAL'},
    'save_project_as': {'path': 'QA/Example.opendaw'},
}


def groups(name, annotations):
    """Mirror the documented write-group selection in McpPermissions.h."""
    name = name.removeprefix('host_')
    if name in {'gateway_call', 'edit_batch', 'delete_batch'}:
        return []
    if name.startswith('kontakt8_'):
        selected = ['instruments'] if name == 'kontakt8_attach' else ['instruments', 'instrument editing']
    elif name in INSTRUMENT_FILES:
        selected = ['instruments', 'instrument editing', 'files']
    elif name in INSTRUMENT_EDITING or re.search(r'^set_sampler_|_sampler_(zone|preset)$', name):
        selected = ['instruments', 'instrument editing']
    elif name == 'audio_input_route':
        selected = ['tracks', 'mixer']
    elif name == 'track_route':
        selected = ['tracks', 'cluster']
    elif name.startswith('midi_'):
        selected = ['midi']
    elif name.startswith('track_'):
        selected = ['tracks']
    elif name in {'scan_sample_library', 'cancel_sample_scan', 'analyze_sample'} or any(
        word in name for word in ('project', 'export', 'import', 'style')
    ) or name.startswith(('song_', 'dj_')):
        selected = ['files']
    elif any(word in name for word in ('plugin', 'soundfont', 'instrument', 'sampler', 'preset')):
        selected = ['instruments']
    elif 'cluster' in name:
        selected = ['cluster']
    elif any(word in name for word in ('automation', 'mixer', 'volume', 'pan', 'mute', 'solo', 'effect', 'send')):
        selected = ['mixer']
    elif name.endswith(('track', 'tracks')) or 'submix' in name:
        selected = ['tracks']
    elif any(word in name for word in ('clip', 'note', 'midi', 'event')):
        selected = ['midi']
    else:
        selected = ['tracks']
    if annotations.get('openWorldHint') and 'files' not in selected:
        selected.append('files')
    return selected


def describe(schema):
    value = schema.get('type', 'JSON')
    if isinstance(value, list):
        value = ' | '.join(value)
    if 'enum' in schema:
        value += ' ∈ ' + ', '.join(map(str, schema['enum']))
    for lower, upper, unit in (('minimum', 'maximum', ''), ('minLength', 'maxLength', ' chars'),
                               ('minItems', 'maxItems', ' items')):
        if lower in schema or upper in schema:
            value += f" [{schema.get(lower, '…')}–{schema.get(upper, '…')}]{unit}"
    if schema.get('uniqueItems'):
        value += ', unique'
    if schema.get('pattern'):
        value += ', UInt64 decimal'
    if 'items' in schema:
        value += ' → ' + describe(schema['items'])
    if schema.get('properties'):
        value += ' {' + ', '.join(f'{key}: {describe(item)}' for key, item in schema['properties'].items()) + '}'
    return value


def example_value(key, schema):
    if 'enum' in schema:
        return schema['enum'][0]
    kind = schema.get('type')
    if kind == 'string':
        if 'pattern' in schema:
            return '1'
        values = {'request_id': 'qa-request-001', 'bridge_epoch': 'example-epoch',
                  'path': 'QA/example.opendaw', 'name': 'QA example'}
        value = values.get(key, 'example')
        return value[:schema.get('maxLength', 96)].ljust(schema.get('minLength', 0), 'x')
    if kind in ('integer', 'number'):
        minimum, maximum = schema.get('minimum', 0), schema.get('maximum', 100)
        value = max(minimum, min(maximum, 1))
        return int(value) if kind == 'integer' else value
    if kind == 'boolean':
        return False
    if kind == 'object':
        return {name: example_value(name, schema['properties'][name]) for name in schema.get('required', ())}
    if kind == 'array':
        return [example_value(key, schema.get('items', {})) for _ in range(schema.get('minItems', 0))]
    return None


def call_example(tool):
    schema = tool['inputSchema']
    arguments = {key: example_value(key, schema['properties'][key]) for key in schema['required']}
    arguments.update(EXAMPLES.get(tool['name'], {}))
    assert set(arguments) <= schema['properties'].keys(), tool['name']
    return json.dumps(arguments, ensure_ascii=False, separators=(', ', ': '))


def reference(tools, german):
    i = 0 if german else 1
    title = ('OpenDAW 1.0.1 MCP-Referenz', 'OpenDAW 1.0.1 MCP Reference')[i]
    intro = (
        """Alle 461 registrierten Werkzeuge sind alphabetisch aufgeführt. Die 13 DSP-Werkzeuge haben außerdem Ausgabeschemas. Die englischen Standardbeschreibungen stammen wörtlich aus dem veröffentlichten Schema. Feldnamen, Typen und zulässige Werte entsprechen der Schnittstelle. [Vollständiges JSON](../reference/tools.json)

## Transport, Freigaben und Fehler

Initialisiere die Clientverbindung, prüfe `ping` und folge bei `tools/list` jedem `nextCursor`. Ein Beispiel zeigt das Argumentobjekt für `tools/call` mit dem jeweiligen Namen. Ersetze Beispielwerte durch aktuelle IDs, Datei- und Objektnamen. `expected_revision` und `bridge_epoch` kommen aus der laufenden Anwendung. Erzeuge für eine neue Änderung eine neue `request_id`. Benutze bei der Wiederholung derselben ausdrücklich genehmigten Anfrage die identischen Werte.

`READ_ONLY=1` legt die Transportgrenze fest. Mit Wert `0` entscheidet weiterhin OpenDAW über Gruppenfreigabe, Zielhost, erlaubte Verzeichnisse und eine mögliche Einzelbestätigung. Schreibgruppen können bei verschachtelten Aufrufen von deren Argumenten abhängen. Cluster- und externe Dateioperationen haben zusätzliche Prüfungen. Die Beispiele führen keine Aktionen selbst aus.

| Meldung | Prüfung |
| --- | --- |
| `invalid_arguments` | Typ, Pflichtfelder, Wertebereich und erlaubte Felder im Schema prüfen. |
| `permission_denied`, `transport_read_only` | Transportmodus, Sitzung oder freigegebene Gruppen prüfen. |
| `approval_required` | Exakte Aktion in der DAW prüfen und gegebenenfalls bestätigen. Dann dieselbe Anfrage innerhalb der Frist wiederholen. |
| `path_denied` | Zielpfad und lokal freigegebene Verzeichnisse prüfen. |
| `stale_revision`, `request_id_conflict` | Zustand neu lesen oder für eine andere Aktion eine neue ID verwenden. |
| `not_found`, `busy`, `command_failed` | Existenz des Ziels, Geräte- und Jobstatus sowie die konkrete Meldung prüfen. |
| `not_supported` | Vier Light-Guide-Einträge werden aus Kompatibilitätsgründen geführt. |
| HTTP 401 / 403 | Authentifizierung sowie Host- und Origin-Konfiguration prüfen. |

Die Fehler sind Beispiele aus dem Produkt. Einzelne Befehle können zusätzliche fachliche Meldungen liefern. Für Datei- und Renderoperationen die ausgegebene Operations-ID verwenden und den Status abfragen. Die vier `get/set_light_guide_…`-Einträge bleiben ohne Gerätezugriff.
""",
        """All 461 registered tools are listed alphabetically. The 13 DSP tools additionally publish output schemas. The descriptions, argument names, types and bounds are taken from the published catalog. [Complete JSON](../reference/tools.json)

## Transport, permissions and errors

Initialize the connection, verify `ping`, and follow every `nextCursor` returned by `tools/list`. Each example is the argument object for `tools/call` with that tool name. Replace example values with current IDs, file paths and object names. Obtain `expected_revision` and `bridge_epoch` from the running DAW. Create a fresh `request_id` for a new edit. Reuse the identical values when retrying the same explicitly approved request.

`READ_ONLY=1` enforces a transport limit. With value `0`, OpenDAW still decides which group, target host, approved directory, and exact operation approval are required. Nested calls may derive write groups from their arguments. Cluster and external file operations have additional checks. Examples do not execute actions.

| Result | Check |
| --- | --- |
| `invalid_arguments` | Types, required fields, ranges, and allowed fields in the schema. |
| `permission_denied`, `transport_read_only` | Transport mode, session, or granted groups. |
| `approval_required` | Review the exact action in the DAW. After approval, retry the same request within the time limit. |
| `path_denied` | Target path and locally approved directories. |
| `stale_revision`, `request_id_conflict` | Refresh the state or use a new ID for a different action. |
| `not_found`, `busy`, `command_failed` | Target, device or operation status, and accompanying error. |
| `not_supported` | The four legacy Light Guide entries remain in the catalog for compatibility. |
| HTTP 401 / 403 | Authentication and the Host and Origin configuration. |

These are example product error codes. A particular tool can return additional domain messages. Poll the returned operation ID for file operations and rendering. The `get/set_light_guide_…` entries do not access hardware.
""",
    )[i]
    lines = [f'# {title}', '', '[Handbuch / Manual](README.md)', '', intro]
    for letter, entries in groupby(sorted(tools, key=lambda tool: tool['name']), key=lambda t: t['name'][0].upper()):
        lines += [f'## {"Werkzeuge" if german else "Tools"} {letter}', '']
        for tool in entries:
            name, schema, annotations = (tool[key] for key in ('name', 'inputSchema', 'annotations'))
            lines += [f'### {name}', '', tool['description'], '']
            if name in {'get_light_guide_status', 'set_light_guide_enabled', 'get_light_guide_colors',
                        'set_light_guide_zone_colors'}:
                scope = ('Kompatibilitätseintrag · NOT SUPPORTED', 'Compatibility entry · NOT SUPPORTED')[i]
            elif annotations.get('readOnlyHint'):
                scope = ('Leseannotation · zulässige Sitzung', 'Read hint · allowed session')[i]
            else:
                selection = groups(name, annotations)
                scope = ('Schreibzugriff · lokale Freigabe', 'Write access · local approval')[i]
                scope += ' · ' + (', '.join(TERMS[group][i] for group in selection) if selection else
                                   ('Gruppen aus den enthaltenen Befehlen', 'groups derived from nested calls')[i])
                if annotations.get('destructiveHint'):
                    scope += (' · kritische Aktion', ' · destructive action')[i]
                if name.removeprefix('host_') == 'track_create':
                    scope += (' · Cluster-Freigabe bei Cluster-Spuren', ' · cluster grant for cluster tracks')[i]
            lines += ['**' + scope + '**', '']
            common = {'expected_revision', 'request_id', 'bridge_epoch'}
            if common <= set(schema['required']):
                lines += [('Pflicht für Schreibaufrufe' if german else 'Required for writes') +
                          ' · `expected_revision`, `request_id`, `bridge_epoch`.', '']
            else:
                common = set()
            for key, spec in schema.get('properties', {}).items():
                if key in common:
                    continue
                label = ('Pflicht', 'required')[i] if key in schema['required'] else ('optional', 'optional')[i]
                description = spec.get('description', '')
                if description == 'Unsigned 64-bit ID/revision as decimal string.' and german:
                    description = 'Vorzeichenlose 64-Bit-ID oder Revision als Dezimalzeichenfolge.'
                lines.append(f'- `{key}` · {label} · {describe(spec)}' + (f' · {description}' if description else ''))
            if schema.get('properties'):
                lines.append('')
            lines += [f'{"Beispielargumente" if german else "Example arguments"} · `{call_example(tool)}`', '']
            if 'outputSchema' in tool:
                output = tool['outputSchema'].get('properties', {}).get('data', {}).get('properties', {})
                if output:
                    lines += [('Ausgabefelder' if german else 'Output fields') + ' · ' +
                              ', '.join(f'`{field}`' for field in output), '']
    return '\n'.join(lines)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('manual', type=Path)
    args = parser.parse_args()
    tools = json.loads((args.manual/'reference/tools.json').read_text(encoding='utf-8-sig'))
    assert len(tools) == len({tool['name'] for tool in tools}) == 461
    assert sum('outputSchema' in tool for tool in tools) == 13
    for lang in ('de', 'en'):
        (args.manual/lang/'mcp-reference.md').write_text(reference(tools, lang == 'de'), encoding='utf-8', newline='\n')


if __name__ == '__main__':
    main()
