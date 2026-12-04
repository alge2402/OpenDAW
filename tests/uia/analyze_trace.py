"""Summarize CDB object lifetimes without treating exit code 0 as a leak pass."""
import argparse
from collections import Counter
import json
from pathlib import Path
import re

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('logs', nargs='+', type=Path)
args = parser.parse_args()
reports = []
event = re.compile(r'^(CREATE|DESTROY) (Toggle|Value) ([0-9a-f]+)(?: NATIVE ([0-9a-f]+))?')
for path in args.logs:
    live = {}
    at_assertion = None
    leaks = []
    for line in path.read_text(encoding='utf-8', errors='replace').splitlines():
        match = event.match(line)
        if match:
            action, kind, address, native = match.groups()
            if action == 'CREATE':
                live[address] = {'kind': kind, 'address': address, 'native': native}
            else:
                live.pop(address, None)
        if '*** Leaked objects detected:' in line:
            leaks.append(line.strip())
            if at_assertion is None:
                at_assertion = list(live.values())
    reports.append({'log': str(path), 'leaks': leaks,
                    'first_assertion_live': at_assertion,
                    'final_live_counts': dict(Counter(item['kind'] for item in live.values())),
                    'final_live': list(live.values())})
print(json.dumps(reports, indent=2))
