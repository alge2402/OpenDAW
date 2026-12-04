"""Build/check the editable UTF-8 localization catalogs; no external packages."""
import argparse
import json
import re
from collections import Counter
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LOCALES = dict(zip(
    ('de-DE', 'en-US', 'fr-FR', 'es-ES', 'it-IT', 'pt-BR', 'nl-NL', 'pl-PL'),
    ('Deutsch', 'English', 'Français', 'Español', 'Italiano', 'Português (Brasil)', 'Nederlands', 'Polski')))
NEW_LOCALES = {'en-GB', 'pt-PT', 'ja-JP', 'zh-CN', 'zh-TW', 'ko-KR', 'ru-RU', 'uk-UA',
               'tr-TR', 'cs-CZ', 'sk-SK', 'hu-HU', 'ro-RO', 'el-GR', 'sv-SE', 'da-DK',
               'nb-NO', 'fi-FI', 'is-IS', 'et-EE', 'lv-LV', 'lt-LT', 'hr-HR', 'sr-Latn-RS',
               'sl-SI', 'bg-BG', 'ar-SA', 'he-IL', 'hi-IN', 'th-TH', 'vi-VN', 'id-ID'}


def placeholders(text):
    text = text.replace('{{', '').replace('}}', '')
    names = re.findall(r'\{([A-Za-z0-9_]+)\}', text)
    assert not re.sub(r'\{[A-Za-z0-9_]+\}', '', text).count('{'), text
    assert not re.sub(r'\{[A-Za-z0-9_]+\}', '', text).count('}'), text
    return set(names)


def expected_catalogs():
    catalogs = {locale: dict(version=1, locale=locale, nativeName=name, messages=[])
                for locale, name in LOCALES.items()}
    seen = set()
    json_cells = False
    for line in (ROOT / 'assets/localization/translations.tsv').read_text(encoding='utf-8').splitlines():
        if line == '# @json-cells':
            # New entries may contain multiline text and the pipe delimiter.
            # JSON string cells represent both without changing legacy rows.
            json_cells = True
            continue
        if not line or line.startswith('#'):
            continue
        key, *texts = line.split('|')
        assert len(texts) == 8 and key not in seen, (key, len(texts))
        if json_cells:
            texts = [json.loads(text) for text in texts]
            assert all(isinstance(text, str) for text in texts), key
        assert re.fullmatch(r'[a-zA-Z0-9_.]{1,128}', key), key
        seen.add(key)
        assert all(texts), key
        assert all(placeholders(text) == placeholders(texts[1]) for text in texts), key
        for locale, text in zip(LOCALES, texts):
            catalogs[locale]['messages'].append(dict(key=key, text=text))
    return catalogs


def check_sources(keys):
    references = set()
    for path in [*(ROOT / 'src/ui').rglob('*.cpp'), *(ROOT / 'src/ui').rglob('*.h')]:
        references.update(re.findall(r'\btr\("([a-zA-Z0-9_.]+)"', path.read_text(encoding='utf-8')))
    assert references <= keys, f'Undefined keys: {references - keys}'
    return references


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--check', action='store_true')
    args = parser.parse_args()
    # JSON catalogs are now the editable source. Retain and validate every
    # original TSV translation; never regenerate a new locale from English.
    legacy = expected_catalogs()
    paths = {p.stem:p for p in (ROOT/'assets/localization').glob('*.json')}
    assert set(paths) == set(LOCALES) | NEW_LOCALES and len(paths) == 40
    expected = {locale:json.loads(path.read_text(encoding='utf-8')) for locale,path in paths.items()}
    reference = {e['key']:e['text'] for e in expected['en-US']['messages']}
    reviewed = {}
    for line in (ROOT/'assets/localization/authoring/legacy-review.tsv').read_text(encoding='utf-8').splitlines():
        if not line or line.startswith('#'):continue
        key,*values=line.split('|')
        assert len(values)==6 and key not in reviewed
        reviewed[key]=dict(zip(['es-ES','fr-FR','it-IT','nl-NL','pl-PL','pt-BR'],[v.replace('\\n','\n') for v in values]))
    original_english = {e['key']:e['text'] for e in legacy['en-US']['messages']}
    aliases={}
    for line in (ROOT/'assets/localization/authoring/duplicate-aliases.tsv').read_text(encoding='utf8').splitlines():
        if not line or line.startswith('#'):continue
        locale,destination,source=line.split('|')
        assert destination!=source and reference[destination]==reference[source]
        aliases[locale,destination]=source
    for locale,catalog in legacy.items():
        actual = {e['key']:e['text'] for e in expected[locale]['messages']}
        for entry in catalog['messages']:
            key=entry['key'];required=entry['text']
            if required==original_english[key] and locale in reviewed.get(key,{}):required=reviewed[key][locale]
            if (locale,key) in aliases:
                assert entry['text']==original_english[key]
                required=actual[aliases[locale,key]]
            assert actual.get(key)==required, f'Legacy native text or explicit reviewed fallback changed: {locale}/{key}'
    coverage = {}
    for locale, catalog in expected.items():
        path = ROOT / f'assets/localization/{locale}.json'
        assert catalog['version'] == 1 and catalog['locale'] == locale and catalog['nativeName']
        keys = [entry['key'] for entry in catalog['messages']]
        assert len(set(keys)) == len(keys)
        assert set(keys) == set(reference), f'Incomplete keys: {locale}'
        for entry in catalog['messages']:
            assert isinstance(entry['text'],str) and entry['text'].strip(), (locale,entry['key'])
            assert placeholders(entry['text']) == placeholders(reference[entry['key']]), (locale,entry['key'])
            # Repeated substitutions must survive too, not only the name set.
            tokens=lambda text:Counter(re.findall(r'\{[A-Za-z0-9_]+\}',text.replace('{{','').replace('}}','')))
            assert tokens(entry['text'])==tokens(reference[entry['key']]), (locale,entry['key'],'placeholder multiplicity')
            assert not re.search(r'ODPH\d+X|\[OD\d+\]',entry['text']), (locale,entry['key'],'authoring token')
        coverage[locale] = dict(registered=len(keys), reference=len(keys), structural_coverage_percent=100,
                                source_equal_messages=sum(e['text']==reference[e['key']] for e in catalog['messages']),
                                human_language_review=False)
    references = check_sources(set(keys))
    report = dict(catalogs=coverage, referenced_keys=len(references),
                  note='Catalog coverage measures registered messages, not the entire application. Human language review remains open.')
    destination = ROOT / 'out/qa/localization-coverage.json'
    destination.parent.mkdir(parents=True, exist_ok=True)
    destination.write_text(json.dumps(report, ensure_ascii=False, indent=2) + '\n', encoding='utf-8')
    print(json.dumps(report, ensure_ascii=True))


if __name__ == '__main__':
    main()
