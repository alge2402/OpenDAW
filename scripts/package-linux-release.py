"""Create a native Linux release archive; never install or publish anything."""
import argparse
from datetime import datetime, timezone
import hashlib
import json
import os
from pathlib import Path
import platform
import re
import shutil
import subprocess
import tarfile


def sha256(path):
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def elf_x64(path):
    with path.open('rb') as stream:
        header = stream.read(20)
    return header[:6] == b'\x7fELF\x02\x01' and int.from_bytes(header[18:20], 'little') == 62


def runtime_environment():
    env = os.environ.copy()
    for name in ('LD_LIBRARY_PATH', 'LD_PRELOAD', 'LIBRARY_PATH', 'CPATH', 'CPLUS_INCLUDE_PATH', 'C_INCLUDE_PATH'):
        env.pop(name, None)
    return env


def output(args, env=None):
    return subprocess.check_output(args, text=True, stderr=subprocess.STDOUT, env=env)


def license_files(project, juce):
    files = [(juce / 'LICENSE.md', 'JUCE-LICENSE.md'),
             (project / 'third_party/TinySoundFont/LICENSE', 'TinySoundFont-LICENSE.txt'),
             (project / 'third_party/stb/LICENSE', 'stb-LICENSE.txt'),
             (project / 'third_party/vst3-sdk/LICENSE.txt', 'VST3-SDK-LICENSE.txt'),
             (project / 'third_party/dr_libs/LICENSE', 'dr_mp3-LICENSE.txt'),
             (project / 'third_party/dr_libs/NOTICE.txt', 'dr_mp3-NOTICE.txt'),
             (project / 'third_party/lame/lame-RELEASE__4_0/COPYING', 'LAME-COPYING.txt'),
             (project / 'third_party/lame/README.OpenDAW.md', 'LAME-OpenDAW.md'),
             (project / 'third_party/mbedtls/mbedtls-3.6.7/LICENSE', 'Mbed-TLS-LICENSE.txt'),
             (project / 'third_party/signalsmith-stretch/LICENSE.txt', 'Signalsmith-Stretch-LICENSE.txt'),
             (project / 'third_party/signalsmith-linear/LICENSE.txt', 'Signalsmith-Linear-LICENSE.txt'),
             (project / 'docs/THIRD_PARTY.md', 'THIRD_PARTY.md')]
    for relative in ('modules/juce_audio_formats/codecs/flac/Flac Licence.txt',
                     'modules/juce_audio_formats/codecs/oggvorbis/Ogg Vorbis Licence.txt',
                     'modules/juce_audio_formats/codecs/oggvorbis/libvorbis-1.3.7/COPYING',
                     'modules/juce_graphics/image_formats/jpglib/README',
                     'modules/juce_graphics/image_formats/pnglib/LICENSE',
                     'modules/juce_core/zip/zlib/README',
                     'modules/juce_graphics/fonts/harfbuzz/COPYING',
                     'modules/juce_graphics/unicode/sheenbidi/LICENSE'):
        files.append((juce / relative, 'JUCE-dependencies/' + relative))
    return files


def source_archive(juce, destination):
    """Include framework source and its notices, excluding generated binaries."""
    excluded = []
    with tarfile.open(destination, 'w:gz', compresslevel=6) as archive:
        for path in sorted(juce.rglob('*')):
            relative = path.relative_to(juce)
            if any(part in ('.git', 'CMakeFiles', '__pycache__') for part in relative.parts):
                continue
            if not path.is_file():
                continue
            if path.is_symlink() and not path.resolve().is_relative_to(juce.resolve()):
                raise RuntimeError('External source symlink: ' + str(relative))
            with path.open('rb') as stream:
                magic = stream.read(4)
            if path.suffix.lower() in ('.exe', '.dll', '.pdb', '.obj', '.o', '.a', '.so', '.dylib',
                                       '.lib', '.pyd', '.pch', '.ilk', '.exp', '.idb', '.sf2', '.sf3') or magic[:2] == b'MZ' or magic == b'\x7fELF':
                excluded.append(relative.as_posix())
                continue
            archive.add(path, arcname='JUCE/' + relative.as_posix(), recursive=False)
    return excluded


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--project-root', type=Path, default=Path(__file__).resolve().parents[1])
    parser.add_argument('--build-dir', type=Path, required=True)
    parser.add_argument('--output-dir', type=Path, required=True)
    parser.add_argument('--source-archive', type=Path, required=True)
    parser.add_argument('--source-manifest', type=Path, required=True)
    parser.add_argument('--source-sha256', required=True)
    parser.add_argument('--build-record', type=Path)
    parser.add_argument('--validation-record', type=Path, required=True)
    parser.add_argument('--agpl-license', type=Path, required=True)
    parser.add_argument('--candidate-label', default='', help='Optional new candidate suffix; never replaces another release')
    parser.add_argument('--build-support', type=Path, help='Optional directory containing the actual native QA/build drivers')
    parser.add_argument('--build-support-file', action='append', default=[],
                        help='Explicit driver basename within --build-support (repeatable); defaults to historical native drivers')
    args = parser.parse_args()
    if platform.system() != 'Linux' or platform.machine() != 'x86_64' or 'microsoft' in platform.release().lower():
        parser.error('Run this release packager on native Linux x86_64.')
    project = args.project_root.resolve()
    build = args.build_dir.resolve()
    if not build.is_relative_to(project):
        parser.error('The build directory must belong to this project.')
    text = (project / 'cmake/OpenDAWVersion.cmake').read_text(encoding='utf-8')
    version = re.search(r'set\(OPENDAW_PRODUCT_VERSION "([0-9.]+)"\)', text).group(1)
    name = 'OpenDAW-' + version + '-linux-x64'
    if args.candidate_label:
        if not re.fullmatch(r'[A-Za-z0-9_-]{1,64}', args.candidate_label):
            parser.error('Invalid candidate label.')
        name += '-' + args.candidate_label
    output_dir = args.output_dir.resolve()
    output_dir.mkdir(parents=True, exist_ok=True)
    stage = output_dir / name
    archive_path = output_dir / (name + '.tar.gz')
    if stage.exists() or archive_path.exists() or archive_path.with_suffix('.gz.sha256').exists():
        parser.error('Release destination already exists; preserve it rather than overwrite it.')
    if sha256(args.source_archive) != args.source_sha256.lower():
        parser.error('Validated source archive checksum mismatch.')
    app_dir = build / 'src/app/OpenDAW_artefacts/Release'
    binaries = [app_dir / 'OpenDAW', app_dir / 'OpenDAWPluginScanner',
                app_dir / 'OpenDAW-MCP-Server', app_dir / 'libOpenDAWMP3Encoder.so',
                build / 'src/bridge/OpenDAW-Cluster-Compute',
                build / 'src/bridge/OpenDAW-Cluster-Worker']
    juce = build / '_deps/juce-src'
    if not juce.is_dir():
        juce = project / 'out/vendor/juce'
    if not (juce / 'LICENSE.md').is_file():
        parser.error('The actual project-local JUCE source and license are required.')
    for path in binaries:
        if not path.is_file() or not elf_x64(path):
            parser.error('Expected native ELF64 x86_64 binary: ' + str(path))
    expected_sources = json.loads(args.source_manifest.read_text(encoding='utf-8'))
    for relative, expected in expected_sources.items():
        if sha256(project / relative) != expected:
            parser.error('Validated project source changed: ' + relative)
    validation = json.loads(args.validation_record.read_text(encoding='utf-8'))
    if not validation.get('accepted_for_packaging'):
        parser.error('Native validation has not accepted this build for packaging.')
    if 'GNU AFFERO GENERAL PUBLIC LICENSE' not in args.agpl_license.read_text(encoding='utf-8'):
        parser.error('Expected the complete upstream AGPLv3 licence text.')
    runtime_env = runtime_environment()
    dependencies = {}
    abi_versions = {}
    for binary in binaries:
        listing = output(['ldd', str(binary)], env=runtime_env)
        if 'not found' in listing:
            parser.error('Missing runtime dependency: ' + listing)
        for path in re.findall(r'=>\s+(/\S+)', listing):
            resolved = Path(path).resolve()
            if not any(resolved.is_relative_to(base) for base in (Path('/usr/lib'), Path('/lib'), Path('/lib64'))):
                parser.error('Non-system runtime library needs an explicit packaging rule: ' + path)
        dynamic = output(['readelf', '-d', str(binary)], env=runtime_env)
        if '(RPATH)' in dynamic or '(RUNPATH)' in dynamic:
            parser.error('Remove build RPATH/RUNPATH before packaging: ' + str(binary))
        dependencies[binary.name] = listing
        versions = output(['readelf', '--version-info', str(binary)], env=runtime_env)
        abi_versions[binary.name] = {
            key: sorted(set(re.findall(key + r'_([0-9.]+)', versions)),
                        key=lambda value: tuple(map(int, value.split('.'))))
            for key in ('GLIBC', 'GLIBCXX')}
    stage.mkdir()
    for binary in binaries:
        target = stage / binary.name
        shutil.copy2(binary, target)
        target.chmod(0o755)
    (stage / 'OpenDAW.portable').write_text('Store runtime data in the out folder beside OpenDAW.\n', encoding='utf-8')
    for directory in ('localization', 'styles'):
        shutil.copytree(project / 'assets' / directory, stage / directory)
    documentation = stage / 'docs'
    documentation.mkdir()
    for filename in ('OPENDAW_0_9_1_LINUX_PORT.md', 'OPENDAW_0_9_1_LINUX_VALIDATION.md',
                     'OPENDAW_CLUSTER_C1_LAN_ACCEPTANCE.md',
                     'OPENDAW_CLUSTER_C2_ARCHITECTURE.md', 'OPENDAW_CLUSTER_C2_JOB_PROTOCOL.md',
                     'OPENDAW_CLUSTER_C2_LAN_VALIDATION.md', 'OPENDAW_CLUSTER_C2_SECURITY.md',
                     'OPENDAW_CLUSTER_C2_AUDIO_ANALYSIS_FIX.md'):
        source = project / 'docs' / filename
        if not source.is_file():
            raise RuntimeError('Required current validation documentation missing: ' + str(source))
        shutil.copy2(source, documentation / filename)
    starter = stage / 'start-opendaw.sh'
    starter.write_text('#!/bin/sh\nset -eu\nHERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)\ncd "$HERE"\nif [ -d "$HERE/lib" ]; then\n  export LD_LIBRARY_PATH="$HERE/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"\nfi\nexec "$HERE/OpenDAW" "$@"\n', encoding='utf-8')
    starter.chmod(0o755)
    licenses = stage / 'LICENSES'
    for path, relative in license_files(project, juce):
        if not path.is_file():
            raise RuntimeError('Missing required license: ' + str(path))
        target = licenses / relative
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(path, target)
    shutil.copy2(args.agpl_license, licenses / 'AGPL-3.0.txt')
    shutil.copy2(args.validation_record, stage / 'NATIVE_VALIDATION.json')
    resources = stage / 'resources'
    resources.mkdir()
    shutil.copy2(project / 'assets/icons/Leuchtendes Musik- und Waveform-Icon.png', resources / 'OpenDAW.png')
    sources = stage / 'SOURCE'
    sources.mkdir()
    shutil.copy2(args.source_archive, sources / 'OpenDAW-validated-source.tar.gz')
    shutil.copy2(args.source_manifest, sources / 'source-manifest.json')
    shutil.copy2(Path(__file__), sources / 'package-linux-release.py')
    if args.build_support:
        support = stage / 'BUILD_SUPPORT'
        support.mkdir()
        driver_names = args.build_support_file or ('build-native.py', 'build-debug-og.py', 'validate-native.py',
                     'validate-debug-og.py', 'validate-release-final.py', 'validate-final-ready.py',
                     'audit-mcp-catalog.py')
        for driver_name in driver_names:
            if not re.fullmatch(r'[A-Za-z0-9_-]+[.]py', driver_name):
                raise RuntimeError('Build driver must be a plain Python basename.')
            shutil.copy2(args.build_support / driver_name, support / driver_name)
    excluded_sources = source_archive(juce, sources / 'JUCE-build-source.tar.gz')
    compiler = output(['/usr/bin/c++', '--version']).splitlines()[0]
    os_name = platform.freedesktop_os_release().get('PRETTY_NAME', platform.system())
    abi_maximum = {key: max((value for binary in abi_versions.values() for value in binary[key]),
                            key=lambda value: tuple(map(int, value.split('.'))))
                   for key in ('GLIBC', 'GLIBCXX')}
    readme = f'''OpenDAW {version} - native Linux x86_64 portable release

Start: ./start-opendaw.sh
The starter locates its own directory; no build directory is required.
OpenDAW.portable stores writable application data in ./out beside the program.
Extract into a directory writable by your user. Do not run as root.

Build OS: native {os_name} x86_64. Compiler: {compiler}
Compatible system libraries and an X11 desktop are required. See BUILD_INFO.json
for the actual ldd dependency list; standard OS libraries are not bundled.
This build requires glibc symbols through {abi_maximum['GLIBC']} and libstdc++
GLIBCXX_{abi_maximum['GLIBCXX']}.
JUCE also loads the system X11/Xext/Xrandr/Xinerama/Xcursor libraries dynamically.
The icon is also embedded in the executable. App and scanner must remain together.
Audio backend in this candidate: ALSA. Its PulseAudio-compatible output was tested.
JACK is not enabled in this build; native PipeWire and a JACK server were not tested.
Actual devices, permissions and the local audio server determine usable inputs/outputs.
No physical microphone/MIDI test or human hearing test is implied.
The replaceable libOpenDAWMP3Encoder.so is required for MP3 export and stays beside
the executables. Its unmodified upstream source and build adapter are included in
SOURCE/OpenDAW-validated-source.tar.gz; see LICENSES/LAME-COPYING.txt.
The MCP stdio adapter uses a protected current-user Unix-domain socket, no TCP.
Permissions remain session-only and must be explicitly granted in the application.
Cluster C1/C2 is disabled in a new profile. OpenDAW-Cluster-Compute and
OpenDAW-Cluster-Worker must remain beside the application for offline C2 work.
See docs/OPENDAW_CLUSTER_C2_LAN_VALIDATION.md for the actual LAN acceptance.
The existing standalone worker identity
and any previous OpenDAW installation are not imported, replaced or activated.

No private SoundFont banks, Native Instruments plugins, Windows executables or
Windows DLLs are included. Choose your own SF2/SF3 files in the application.
LICENSES contains upstream notices. SOURCE contains the validated project and
the framework sources used for this build, including the existing project
adaptations. JUCE's existing AGPLv3/commercial licensing basis is unchanged.
No new licence for the overall project is asserted by this packaging step.

Debug/Release regression and package extraction/start verification are documented
in the accompanying native build report. WSL results are separate from native
hardware measurements. Do not interpret software test timings as audio latency.
NATIVE_VALIDATION.json records the exact compiler profiles and suite outcomes,
including retained failures and any subsequent explicitly documented reruns.
'''
    (stage / 'README.txt').write_text(readme, encoding='utf-8')
    info = {'version': version, 'created_utc': datetime.now(timezone.utc).isoformat(),
            'native_host': platform.node(), 'kernel': platform.release(), 'machine': platform.machine(),
            'os_release': Path('/etc/os-release').read_text(),
            'compiler': compiler,
            'source_archive_sha256': args.source_sha256.lower(), 'validated_source_files': len(expected_sources),
            'juce_commit': 'a74b024c188339fdfe07b73088e6f6961ff66709',
            'binary_sha256': {p.name: sha256(stage / p.name) for p in binaries},
            'runtime_dependencies': dependencies, 'bundled_non_system_libraries': ['libOpenDAWMP3Encoder.so'],
            'runtime_abi_versions': abi_versions,
            'agpl_text_sha256': sha256(args.agpl_license),
            'excluded_generated_framework_binaries': excluded_sources,
            'build_record': json.loads(args.build_record.read_text()) if args.build_record else None,
            'reproducibility': 'Pinned sources and toolchain recorded; byte-identical rebuilds are not claimed.'}
    (stage / 'BUILD_INFO.json').write_text(json.dumps(info, indent=2) + '\n', encoding='utf-8')
    for path in stage.rglob('*'):
        if path.is_file() and path.suffix.lower() in ('.exe', '.dll', '.sf2', '.sf3'):
            raise RuntimeError('Forbidden runtime payload: ' + str(path))
    checksums = ''.join(sha256(p) + '  ' + p.relative_to(stage).as_posix() + '\n'
                        for p in sorted(stage.rglob('*')) if p.is_file())
    (stage / 'SHA256SUMS.txt').write_text(checksums, encoding='utf-8')
    with tarfile.open(archive_path, 'w:gz', compresslevel=6) as archive:
        archive.add(stage, arcname=name)
    checksum = sha256(archive_path)
    (output_dir / (archive_path.name + '.sha256')).write_text(checksum + '  ' + archive_path.name + '\n', encoding='utf-8')
    result = {'archive': str(archive_path), 'bytes': archive_path.stat().st_size,
              'sha256': checksum, 'stage': str(stage), 'native_build': True}
    (output_dir / 'package-result.json').write_text(json.dumps(result, indent=2) + '\n', encoding='utf-8')
    print(json.dumps(result, indent=2))


if __name__ == '__main__':
    main()
