"""UTF-8 and German UI regressions; never rewrite source or user data."""
from pathlib import Path
import json
import re
import unittest

ROOT = Path(__file__).resolve().parents[1]
SPELLING = json.loads((ROOT / 'scripts/german-ui-spelling.json').read_text(encoding='utf-8'))
LEGACY = re.compile('|'.join(re.escape(s) for s in sorted(SPELLING, key=len, reverse=True)))
TOKENS = re.compile(r'//[^\n]*|/\*[\s\S]*?\*/|(?:u8)?"(?:\\.|[^"\\])*"')


class GermanLocalizationTests(unittest.TestCase):
    def test_source_and_catalog_encoding(self):
        paths = [*(ROOT / 'src').rglob('*.cpp'), *(ROOT / 'src').rglob('*.h'), *(ROOT / 'src').rglob('*.mm'),
                 *(ROOT / 'assets/localization').glob('*.json'),
                 ROOT / 'assets/localization/translations.tsv']
        for path in paths:
            with self.subTest(path=path.relative_to(ROOT)):
                text = path.read_bytes().decode('utf-8-sig', errors='strict')
                self.assertNotIn('\ufffd', text)
                for damaged in ('Ã¤', 'Ã¶', 'Ã¼', 'ÃŸ', 'Ã„', 'Ã–', 'Ãœ'):
                    self.assertNotIn(damaged, text)

    def test_german_catalog_spelling_and_placeholders(self):
        de = json.loads((ROOT / 'assets/localization/de-DE.json').read_text(encoding='utf-8'))
        en = json.loads((ROOT / 'assets/localization/en-US.json').read_text(encoding='utf-8'))
        reference = {entry['key']: entry['text'] for entry in en['messages']}
        expected = {'common.delete': 'Löschen', 'common.open': 'Öffnen…',
                    'common.add': 'Hinzufügen', 'common.close': 'Schließen',
                    'cluster.song.discard_continue': 'Änderungen verwerfen und fortfahren'}
        messages = {entry['key']: entry['text'] for entry in de['messages']}
        for key, text in messages.items():
            with self.subTest(key=key):
                self.assertIsNone(LEGACY.search(text), text)
                self.assertEqual(set(re.findall(r'\{[a-zA-Z0-9_]+\}', text)),
                                 set(re.findall(r'\{[a-zA-Z0-9_]+\}', reference[key])))
        for key, text in expected.items():
            self.assertEqual(messages[key], text)

    def test_no_legacy_german_ui_literals(self):
        # Inspect string tokens only: identifiers, paths and protocol keys are
        # never transliterated. Comments with legacy examples are permitted.
        for path in (ROOT / 'src/ui').rglob('*'):
            if path.suffix not in ('.h', '.cpp', '.mm') or 'Test' in path.name:
                continue
            for token in TOKENS.finditer(path.read_text(encoding='utf-8-sig')):
                if not token[0].startswith(('"', 'u8"')):
                    continue
                with self.subTest(path=path.relative_to(ROOT), text=token[0]):
                    self.assertIsNone(LEGACY.search(token[0]))

    def test_fixed_diagnostic_spelling(self):
        # These two compatibility responses belong to the frozen retired MCP
        # tools. Preserve their published bytes; they are not GUI labels.
        frozen = {'McpServer.cpp', 'StyleTools.cpp'}
        for path in (ROOT / 'src').rglob('*'):
            if path.suffix not in ('.h', '.cpp', '.mm') or path.name in frozen or 'ui' in path.parts:
                continue
            for token in TOKENS.finditer(path.read_text(encoding='utf-8-sig')):
                if token[0].startswith(('"', 'u8"')):
                    with self.subTest(path=path.relative_to(ROOT), text=token[0]):
                        self.assertIsNone(LEGACY.search(token[0]))


if __name__ == '__main__':
    unittest.main(verbosity=2)
