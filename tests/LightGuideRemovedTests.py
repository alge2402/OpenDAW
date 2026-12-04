"""Guard the retired Windows LED feature without touching hardware or user files."""
import json
from pathlib import Path
import re
import sys

root, build = (Path(arg).resolve() for arg in sys.argv[1:])
removed = (
    'src/control/LightGuide.cpp', 'src/control/include/opendaw/control/LightGuide.h',
    'src/devices/S61HidTransport.cpp', 'src/devices/include/opendaw/devices/S61HidTransport.h',
    'src/ui/LightGuideView.cpp', 'src/ui/include/opendaw/ui/LightGuideView.h',
)
assert all(not (root / name).exists() for name in removed), 'Retired implementation must be absent'
forbidden = re.compile(r'LightGuide(?:Service|Transport|Options|Status|Scene|View|Edit)|S61HidTransport|lightGuide(?:Report|Handshake)|synchronizeLightGuide|commands_\.lightGuide\(')
for path in (root / 'src').rglob('*'):
    if path.suffix in ('.cpp', '.h'):
        assert not forbidden.search(path.read_text(encoding='utf-8-sig')), str(path)
commands = json.loads((build / 'compile_commands.json').read_text(encoding='utf-8'))
assert all(Path(command['file']).name not in ('LightGuide.cpp', 'S61HidTransport.cpp', 'LightGuideView.cpp', 'LightGuideTests.cpp') for command in commands), 'No LED implementation in the actual build graph'
device_build = (root / 'src/devices/CMakeLists.txt').read_text()
assert not re.search(r'\b(?:hid|setupapi)\b', device_build), 'No LED-only Windows link dependency'
print('PASS removal: no LED implementation, startup hooks, worker or HID build target')
