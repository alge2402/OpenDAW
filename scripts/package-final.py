"""Package OpenDAW Final with the existing NSIS and Linux release packaging helpers."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import runpy
import shutil
import struct
import subprocess
import tempfile


def sha(path):
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def write(path, content):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(content, encoding='utf-8', newline='\n')


def binary_names(windows):
    suffix = '.exe' if windows else ''
    return [name + suffix for name in ('OpenDAW', 'OpenDAWPluginScanner', 'OpenDAW-MCP-Server',
                                      'OpenDAW-Cluster-Compute', 'OpenDAW-Cluster-Worker')] + [
        'OpenDAWMP3Encoder.dll' if windows else 'libOpenDAWMP3Encoder.so']


def stage_payload(args, stage, windows, version, rows):
    source = args.source
    names = binary_names(windows)
    for name in names:
        original = (args.bridge if name.startswith('OpenDAW-Cluster-Worker') else args.app) / name
        with original.open('rb') as stream:
            header = stream.read(64)
            if windows:
                assert header[:2] == b'MZ', original
                stream.seek(struct.unpack_from('<I', header, 60)[0])
                assert stream.read(6) == b'PE\x00\x00\x64\x86', original
            else:
                assert header[:6] == b'\x7fELF\x02\x01' and header[18:20] == b'\x3e\x00', original
        shutil.copy2(original, stage / name)
    for folder in ('localization', 'styles'):
        shutil.copytree(source / 'assets' / folder, stage / folder)
    assert len(list((stage / 'localization').glob('*.json'))) == 40
    docs = stage / 'docs/manual'
    shutil.copytree(source / 'docs/manual', docs)
    shutil.copytree(args.manual, docs, dirs_exist_ok=True)
    for lang in ('de', 'en'):
        assert (docs / lang / 'README.html').is_file()
    notices = runpy.run_path(str(source / 'scripts/package-linux-release.py'))['license_files']
    for original, relative in notices(source, source / 'out/vendor/juce'):
        target = stage / 'licenses' / relative
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(original, target)
    for font in (source / 'assets/fonts').iterdir():
        if font.suffix in ('.txt', '.json'):
            target = stage / 'licenses/fonts' / font.name
            target.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(font, target)
    encoder_source = stage / 'encoder-source/LAME-4.0-OpenDAW-source.zip'
    encoder_source.parent.mkdir()
    subprocess.run([os.sys.executable, source / 'scripts/package-lame-source.py', encoder_source], check=True)
    shutil.copy2(source / 'LICENSE', stage / 'licenses/AGPL-3.0.txt')
    shutil.copy2(args.notes, stage / 'RELEASE_NOTES.md')
    shutil.copy2(args.manifest, stage / 'SOURCE_MANIFEST.json')
    write(stage / 'BUILD_INFO.json', json.dumps(dict(
        productName='OpenDAW', productVersion=version, source='C3.12', sourceFileCount=len(rows),
        sourceManifestSha256=sha(args.manifest), platform='Windows x64' if windows else 'Ubuntu Linux x64',
        binaries={name: sha(stage / name) for name in names}), indent=2) + '\n')


def finish_stage(stage):
    paths = sorted(path for path in stage.rglob('*') if path.is_file())
    write(stage / 'SHA256SUMS.txt', ''.join(
        f'{sha(path)}  {path.relative_to(stage).as_posix()}\n' for path in paths))


def package_windows(args, stage, version, target):
    crt = ('vcruntime140.dll', 'vcruntime140_1.dll', 'msvcp140.dll', 'msvcp140_atomic_wait.dll')
    for name in crt:
        shutil.copy2(args.vc_redist / name, stage / name)
    shutil.copy2(args.makensis.parent / 'COPYING', stage / 'licenses/NSIS-COPYING.txt')
    write(stage / 'Start-OpenDAW.cmd', r'''@echo off
setlocal
if not defined OPENDAW_PROFILE_DIRECTORY set "OPENDAW_PROFILE_DIRECTORY=%APPDATA%\OpenDAW"
if not exist "%OPENDAW_PROFILE_DIRECTORY%\." mkdir "%OPENDAW_PROFILE_DIRECTORY%"
if not exist "%OPENDAW_PROFILE_DIRECTORY%\." exit /b 1
start "OpenDAW" "%~dp0OpenDAW.exe" %*
''')
    (stage / 'Start-OpenDAW.cmd').write_bytes(
        (stage / 'Start-OpenDAW.cmd').read_bytes().replace(b'\n', b'\r\n'))
    write(stage / 'INSTALLATION.txt', f'''OpenDAW {version} · Windows x64

Windows
OpenDAW-{version}-Windows-x64-Setup.exe ausführen. Anschließend OpenDAW im Startmenü
öffnen oder Start-OpenDAW.cmd im Installationsordner starten. OpenDAW wird für den
aktuellen Windows-Benutzer installiert. Zum Entfernen OpenDAW unter Installierte
Apps auswählen oder Uninstall.exe im Installationsordner ausführen.
Projekte und Benutzereinstellungen bleiben erhalten.

English
Run OpenDAW-{version}-Windows-x64-Setup.exe. Open OpenDAW from the Start menu or
run Start-OpenDAW.cmd from the installation directory. The installer is per user.
Remove it through Installed apps or Uninstall.exe in the installation directory.
Projects and user settings are preserved.

Hilfe → Benutzerhandbuch / Help → User Manual
Deutsch: docs/manual/de/README.html
English: docs/manual/en/README.html
''')
    finish_stage(stage)
    deletes = []
    for path in sorted(stage.rglob('*'), key=lambda p: (len(p.parts), p), reverse=True):
        relative = str(path.relative_to(stage))
        assert not any(char in relative for char in '$"\n\r'), relative
        command = 'RMDir' if path.is_dir() else 'Delete'
        deletes.append(f'{command} "$INSTDIR\\{relative}"\n')
    manifest = stage.parent / 'owned.nsh'
    write(manifest, ''.join(deletes))
    nsi = args.source / 'scripts/OpenDAW.nsi'
    subprocess.run([args.makensis, '/V3', f'/DStage={stage}', f'/DOutput={target}',
                    f'/DUninstallManifest={manifest}', nsi], check=True, timeout=600)


def package_linux(args, stage, version, target):
    package_root = stage.parents[1]
    env = os.environ.copy()
    if args.sdk:
        env['LD_LIBRARY_PATH'] = str(args.sdk / 'lib/x86_64-linux-gnu')
    deps = {}
    for name in binary_names(False):
        listing = subprocess.check_output(['ldd', stage / name], text=True, env=env)
        assert 'not found' not in listing, listing
        deps[name] = listing
        for match in re.finditer(r'=>\s+(/\S+)', listing):
            dep = Path(match.group(1))
            if args.sdk and dep.resolve().is_relative_to(args.sdk):
                target_lib = stage / 'lib' / dep.name
                target_lib.parent.mkdir(exist_ok=True)
                if target_lib.exists():
                    assert sha(target_lib) == sha(dep), dep
                else:
                    shutil.copy2(dep.resolve(), target_lib)
    write(stage / 'dependencies.json', json.dumps(deps, indent=2)+'\n')
    starter = stage / 'Start-OpenDAW.sh'
    write(starter, '''#!/bin/sh
set -eu
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
if [ -d "$HERE/lib" ]; then
    export LD_LIBRARY_PATH="$HERE/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
fi
if [ -z "${OPENDAW_PROFILE_DIRECTORY:-}" ]; then
    OPENDAW_PROFILE_DIRECTORY="${XDG_CONFIG_HOME:-$HOME/.config}/OpenDAW"
    export OPENDAW_PROFILE_DIRECTORY
fi
mkdir -p -- "$OPENDAW_PROFILE_DIRECTORY"
exec "$HERE/OpenDAW" "$@"
''')
    starter.chmod(0o755)
    write(stage / 'INSTALLATION.txt', f'''OpenDAW {version} · Ubuntu Linux x64

Linux
Im Ordner des Pakets ausführen:
  sudo apt install ./OpenDAW-{version}-Linux-x64.deb
OpenDAW im Anwendungsmenü auswählen oder im Terminal opendaw eingeben.
Zum Entfernen sudo apt remove opendaw ausführen. Projekte und Benutzereinstellungen
bleiben erhalten.

English
From the package directory run:
  sudo apt install ./OpenDAW-{version}-Linux-x64.deb
Open OpenDAW from the applications menu or run opendaw in a terminal.
To uninstall, run sudo apt remove opendaw. Projects and user settings are preserved.

Hilfe → Benutzerhandbuch / Help → User Manual
Deutsch: /opt/opendaw/docs/manual/de/README.html
English: /opt/opendaw/docs/manual/en/README.html
''')
    finish_stage(stage)
    control = package_root / 'DEBIAN/control'
    write(control, f'''Package: opendaw
Version: {version}
Architecture: amd64
Maintainer: OpenDAW
Section: sound
Priority: optional
Depends: libc6 (>= 2.39), libstdc++6 (>= 13), libasound2t64, libx11-6, libxext6, libfreetype6, libfontconfig1, libgl1, xdg-utils
Description: OpenDAW digital audio workstation
 Audio and MIDI production with VST3, MCP and cluster support.
''')
    wrapper = package_root / 'usr/bin/opendaw'
    write(wrapper, '#!/bin/sh\nexec /opt/opendaw/Start-OpenDAW.sh "$@"\n')
    wrapper.chmod(0o755)
    icon = package_root / 'usr/share/icons/hicolor/256x256/apps/opendaw.png'
    icon.parent.mkdir(parents=True)
    shutil.copy2(args.source / 'assets/icons/OpenDAW_Linux_Icons/opendaw-256.png', icon)
    write(package_root / 'usr/share/applications/opendaw.desktop', '''[Desktop Entry]
Type=Application
Name=OpenDAW
Comment=Digital audio workstation
Exec=opendaw
Icon=opendaw
Terminal=false
Categories=AudioVideo;Audio;Midi;
''')
    subprocess.run(['dpkg-deb', '--build', '--root-owner-group', '-Zzstd', '-z10',
                    package_root, target], check=True, timeout=600)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('source', 'app', 'bridge', 'manual', 'notes', 'manifest', 'output'):
        parser.add_argument('--' + name, type=lambda s: Path(s).resolve(), required=True)
    for name in ('makensis', 'vc-redist', 'sdk'):
        parser.add_argument('--' + name, type=lambda s: Path(s).resolve())
    args = parser.parse_args()
    version = re.search(r'OPENDAW_PRODUCT_VERSION "([0-9.]+)"',
                        (args.source / 'cmake/OpenDAWVersion.cmake').read_text(encoding='utf-8'))[1]
    rows = json.loads(args.manifest.read_bytes())
    for name, digest in rows.items():
        assert sha(args.source / name) == digest, name
    windows = os.name == 'nt'
    if windows and not all((args.makensis, args.vc_redist)):
        parser.error('Windows requires --makensis and --vc-redist')
    args.output.mkdir(parents=True, exist_ok=True)
    suffix = 'Windows-x64-Setup.exe' if windows else 'Linux-x64.deb'
    target = args.output / f'OpenDAW-{version}-{suffix}'
    if target.exists():
        raise FileExistsError(target)
    with tempfile.TemporaryDirectory(prefix='od-final-') as name:
        temp = Path(name)
        stage = temp / ('stage' if windows else 'deb-root/opt/opendaw')
        stage.mkdir(parents=True)
        stage_payload(args, stage, windows, version, rows)
        pending = args.output / (target.name + '.partial')
        (package_windows if windows else package_linux)(args, stage, version, pending)
        pending.replace(target)
    print(f'{sha(target)}  {target.name}')


if __name__ == '__main__':
    main()
