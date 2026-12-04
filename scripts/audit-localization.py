"""Record scope/compatibility evidence and remaining literal candidates."""
import argparse
import hashlib
import json
from pathlib import Path
import re

ROOT = Path(__file__).resolve().parents[1]


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--backup', type=Path)
    parser.add_argument('--source-only', action='store_true',
                        help='Verify protected sources after an authorized release update; skip comparison with old release binaries.')
    args = parser.parse_args()
    output = ROOT / 'out/qa'
    output.mkdir(parents=True, exist_ok=True)
    remaining = []
    for path in sorted((ROOT / 'src/ui').rglob('*')):
        if path.suffix not in ('.cpp', '.h') or 'Test' in path.name or path.name in ('Localization.cpp', 'Localization.h', 'LocalizedErrors.h'):
            continue
        for number, line in enumerate(path.read_text(encoding='utf-8-sig').splitlines(), 1):
            if line.lstrip().startswith(('#', '//')):
                continue
            if not any(api in line for api in ('setText(', 'setButtonText(', 'setTooltip(', 'setTitle(', 'drawText(', 'addItem(', 'addSubMenu(', 'TextButton ', 'ToggleButton ', 'dialogTitle=', 'FileChooser>')):
                continue
            for match in re.finditer(r'(?:u8)?"(?:\\.|[^"\\])*"', line):
                try:
                    value = json.loads(match.group().removeprefix('u8'))
                except ValueError:
                    continue
                if len(value) < 4 or not re.search(r'[A-Za-zÄÖÜäöüß]', value) or re.fullmatch(r'[a-z_]+(?:\.[a-zA-Z_]+)+', value):
                    continue
                remaining.append(dict(file=path.relative_to(ROOT).as_posix(), line=number, text=value))
    (output / 'localization-remaining-literals.json').write_text(json.dumps(remaining, ensure_ascii=False, indent=2), encoding='utf-8')
    unchanged, changed = [], []
    if args.backup:
        for group in ('model', 'engine', 'control', 'midi', 'instruments', 'plugins', 'devices', 'bridge', 'analyzer'):
            for path in (ROOT / f'src/{group}').rglob('*'):
                if path.is_file():
                    relative = path.relative_to(ROOT)
                    original = args.backup / relative
                    (unchanged if original.is_file() and digest(path) == digest(original) else changed).append(relative.as_posix())
        releases = [('project-release', ROOT / 'out/releases/OpenDAW-0.9.1-win-x64'),
                    ('portable-release', ROOT.parents[1] / 'OpenDAW-0.9.1-win-x64')]
        for name, release in ([] if args.source_only else releases):
            assert (args.backup / name).is_dir(), f'Missing release backup: {name}'
            for path in (args.backup / name).rglob('*'):
                if path.is_file():
                    relative = path.relative_to(args.backup / name)
                    current = release / relative
                    (unchanged if current.is_file() and digest(current) == digest(path) else changed).append(name + '/' + relative.as_posix())
        assert not changed, f'Protected files changed: {changed}'
    for group in ('model', 'engine', 'control', 'midi', 'instruments', 'plugins', 'devices', 'bridge', 'analyzer'):
        for path in (ROOT / f'src/{group}').rglob('*'):
            if path.suffix in ('.h', '.cpp'):
                assert not re.search(r'opendaw/ui/(?:Localization|LocalizedErrors)|l10n::', path.read_text(encoding='utf-8-sig')), path
    report = dict(protected_unchanged=len(unchanged), protected_changed=changed,
                  release_comparison=bool(args.backup and not args.source_only),
                  remaining_literal_candidates=len(remaining),
                  note='Heuristic literal inventory includes technical terms and fragments; it is not a certified whole-application coverage denominator.')
    (output / 'localization-contract-audit.json').write_text(json.dumps(report, ensure_ascii=False, indent=2), encoding='utf-8')
    print(json.dumps(report))


if __name__ == '__main__':
    main()
