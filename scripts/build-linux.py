"""Check Linux prerequisites, then configure, build and test without installing packages."""
import argparse
from datetime import datetime, timezone
import json
import os
from pathlib import Path
import platform
import shutil
import subprocess
import sys


ROOT = Path(__file__).resolve().parents[1]
MODULES = ('alsa', 'freetype2', 'fontconfig', 'x11', 'xext', 'xrandr', 'xinerama', 'xcursor')
TOOLS = ('cc', 'c++', 'cmake', 'ctest', 'ninja', 'pkg-config', 'ffmpeg')


def capture(command):
    try:
        result = subprocess.run(command, text=True, stdout=subprocess.PIPE,
                                stderr=subprocess.STDOUT, timeout=30, cwd=ROOT)
        return {'exit_code': result.returncode, 'output': result.stdout.strip()}
    except (OSError, subprocess.TimeoutExpired) as error:
        return {'exit_code': -1, 'output': str(error)}


def elf_x64(path):
    try:
        with Path(path).open('rb') as stream:
            header = stream.read(20)
        return (header[:6] == b'\x7fELF\x02\x01'
                and int.from_bytes(header[18:20], 'little') == 62)
    except OSError:
        return False


def preflight():
    missing = []
    tools = {}
    for name in TOOLS:
        path = shutil.which(name)
        native = bool(path and elf_x64(path))
        tools[name] = {'path': path, 'native_elf_x86_64': native}
        if not native:
            missing.append(name + ' (native Linux x86_64)')
        else:
            tools[name]['version'] = capture([path, '-version' if name == 'ffmpeg' else '--version'])
    packages = {}
    for name in MODULES:
        result = (capture([tools['pkg-config']['path'], '--modversion', name])
                  if tools['pkg-config']['native_elf_x86_64'] else None)
        packages[name] = result
        if result is None or result['exit_code'] != 0:
            missing.append('pkg-config: ' + name)
    encoders = None
    if tools['ffmpeg']['native_elf_x86_64']:
        encoders = capture([tools['ffmpeg']['path'], '-hide_banner', '-encoders'])
        for name in ('libmp3lame', 'libvorbis', 'libopus', 'flac', 'pcm_f32le'):
            if encoders['exit_code'] != 0 or name not in encoders['output']:
                missing.append('FFmpeg encoder: ' + name)
    if tools['cmake']['native_elf_x86_64']:
        version = capture([tools['cmake']['path'], '--version'])['output'].splitlines()[0]
        try:
            if tuple(map(int, version.split()[2].split('.')[:2])) < (3, 24):
                missing.append('CMake >= 3.24')
        except (ValueError, IndexError):
            missing.append('CMake version could not be verified')
    if tools['c++']['native_elf_x86_64']:
        # Syntax-only: no object files, no changes to the compiler or system.
        probe = subprocess.run([tools['c++']['path'], '-std=c++20', '-x', 'c++', '-fsyntax-only', '-'],
                               input='#include <thread>\n#include <semaphore>\n#include <atomic>\n'
                                     'static_assert(std::atomic<unsigned>::is_always_lock_free);\n'
                                     'void probe() { std::jthread t([]{}); std::counting_semaphore<2> s(2); }\n',
                               text=True, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=30)
        tools['c++']['cxx20_probe'] = {'exit_code': probe.returncode, 'output': probe.stdout}
        if probe.returncode:
            missing.append('C++20 standard library (jthread/semaphore/lock-free unsigned atomics)')
    usage = shutil.disk_usage(ROOT)
    return {
        'system': platform.platform(), 'machine': platform.machine(),
        'os_release': Path('/etc/os-release').read_text(),
        'project_directory': str(ROOT), 'project_readable': (ROOT / 'CMakeLists.txt').is_file(),
        'project_disk_free_bytes': usage.free, 'linux_home_disk_free_bytes': shutil.disk_usage(Path.home()).free,
        'tools': tools, 'pkg_config': packages, 'ffmpeg_encoders': encoders,
        'display': {name: os.environ.get(name) for name in
                    ('DISPLAY', 'WAYLAND_DISPLAY', 'PULSE_SERVER', 'XDG_RUNTIME_DIR')},
        'wslg_present': Path('/mnt/wslg').is_dir(),
        'audio_devices': sorted(str(p) for p in Path('/dev/snd').glob('*')),
        'missing': missing, 'ready': not missing,
    }


def run_logged(command, log):
    print('+ ' + ' '.join(command), flush=True)
    with log.open('w', encoding='utf-8') as output:
        process = subprocess.Popen(command, cwd=ROOT, text=True, stdout=subprocess.PIPE,
                                   stderr=subprocess.STDOUT, errors='replace')
        for line in process.stdout:
            print(line, end='', flush=True)
            output.write(line)
        return process.wait()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--preset', choices=('linux-x64-debug', 'linux-x64-release'), default='linux-x64-debug')
    parser.add_argument('--check', action='store_true', help='Only inventory; never configure/build/install')
    parser.add_argument('--jobs', type=int, default=4)
    parser.add_argument('cmake_args', nargs=argparse.REMAINDER, help='Optional configure arguments after --')
    args = parser.parse_args()
    if platform.system() != 'Linux' or platform.machine() != 'x86_64':
        parser.error('Run with native Linux x86_64 Python inside WSL2 or on Linux.')
    if args.jobs < 1:
        parser.error('--jobs must be positive')
    report_dir = ROOT / 'out' / 'qa' / 'linux-phase1' / args.preset
    report_dir.mkdir(parents=True, exist_ok=True)
    report = {'utc': datetime.now(timezone.utc).isoformat(), 'preset': args.preset,
              'preflight': preflight(), 'configure': 'not_run', 'build': 'not_run', 'tests': 'not_run'}
    report_file = report_dir / 'result.json'

    def save():
        report_file.write_text(json.dumps(report, indent=2) + '\n', encoding='utf-8')

    save()
    print('Report: ' + str(report_file))
    if not report['preflight']['ready']:
        print('Missing prerequisites:\n- ' + '\n- '.join(report['preflight']['missing']))
        print('No packages installed. Configure, build and tests were not run.')
        return 2
    if args.check:
        print('Build prerequisites available. No build or tests performed.')
        return 0
    if str(ROOT).startswith('/mnt/'):
        print('Building on a mounted filesystem; a separate ext4 source copy is recommended.')
    extra = args.cmake_args[1:] if args.cmake_args[:1] == ['--'] else args.cmake_args
    build_dir = ROOT / 'out' / 'build' / args.preset
    steps = (
        ('configure', ['cmake', '--preset', args.preset, *extra]),
        ('build', ['cmake', '--build', '--preset', args.preset, '--parallel', str(args.jobs)]),
    )
    for name, command in steps:
        report[name] = run_logged(command, report_dir / (name + '.log'))
        save()
        if report[name]:
            return report[name]
    config = 'Debug' if args.preset.endswith('debug') else 'Release'
    binary = build_dir / 'src' / 'app' / 'OpenDAW_artefacts' / config / 'OpenDAW'
    report['binary'] = {'path': str(binary), 'native_elf_x86_64': elf_x64(binary)}
    save()
    if not report['binary']['native_elf_x86_64']:
        print('Build did not produce the expected Linux x86_64 OpenDAW binary.')
        return 3
    catalog = capture(['ctest', '--preset', args.preset, '--show-only=json-v1'])
    (report_dir / 'test-catalog.json').write_text(catalog['output'], encoding='utf-8')
    if catalog['exit_code']:
        return catalog['exit_code']
    report['tests'] = run_logged(['ctest', '--preset', args.preset, '--output-junit',
                                  str(report_dir / 'junit.xml')], report_dir / 'tests.log')
    save()
    return report['tests']


if __name__ == '__main__':
    sys.exit(main())
