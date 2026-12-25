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
import tarfile
import zipfile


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
        original = (args.bridge if name.startswith('OpenDAW-Cluster-') else args.app) / name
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
    build_info = dict(
        productName='OpenDAW', productVersion=version, buildRevision=args.source_commit[:12],
        sourceCommit=args.source_commit, sourceFileCount=len(rows),
        sourceManifestSha256=sha(args.manifest), platform='Windows x64' if windows else 'Ubuntu Linux x64',
        binaries={name: sha(stage / name) for name in names})
    if args.candidate_label:
        build_info.update(releaseCandidate=args.candidate_label, baseSourceCommit=args.source_commit,
                          sourceCommit=None, buildRevision=build_info['sourceManifestSha256'][:12])
    if args.final_release:
        build_info['binarySourceManifestSha256'] = sha(args.binary_source_manifest)
    write(stage / 'BUILD_INFO.json', json.dumps(build_info, indent=2) + '\n')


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
{args.package_name}-Windows-x64-Setup.exe ausführen. Anschließend OpenDAW im Startmenü
öffnen oder Start-OpenDAW.cmd im Installationsordner starten. OpenDAW wird für den
aktuellen Windows-Benutzer installiert. Zum Entfernen OpenDAW unter Installierte
Apps auswählen oder Uninstall.exe im Installationsordner ausführen.
Projekte und Benutzereinstellungen bleiben erhalten.

English
Run {args.package_name}-Windows-x64-Setup.exe. Open OpenDAW from the Start menu or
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
    updater_defines = [f'/DFromVersion={",".join(args.update_from) or version}',
                       f'/DUpdateScript={args.source / "scripts/update-windows.ps1"}',
                       f'/DProcessScript={args.source / "scripts/update-windows-processes.ps1"}']
    if args.final_release:
        updater_defines.append('/DFinalRelease')
    encoding = ['/INPUTCHARSET', 'UTF8'] if args.final_release else []
    subprocess.run([args.makensis, *encoding, '/V3', f'/DStage={stage}', f'/DOutput={target}', f'/DProductVersion={version}',
                    f'/DUninstallManifest={manifest}', *updater_defines, nsi], check=True, timeout=600)
    if args.update_from:
        if args.candidate_label or args.final_release:
            update = args.output / f'{args.package_name}-Windows-x64-Update.exe'
        else:
            update = args.output / f'OpenDAW-{args.update_from[0]}-to-{version}-Windows-x64-Update.exe'
        if update.exists():
            raise FileExistsError(update)
        pending = update.with_suffix('.exe.partial')
        subprocess.run([args.makensis, *encoding, '/V3', f'/DStage={stage}', f'/DOutput={pending}',
                        f'/DProductVersion={version}', f'/DUninstallManifest={manifest}', *updater_defines,
                        args.source / 'scripts/OpenDAWUpdate.nsi'], check=True, timeout=600)
        pending.replace(update)
    portable = args.output / f'{args.package_name}-Windows-x64-Portable.zip'
    with zipfile.ZipFile(portable, 'x', zipfile.ZIP_DEFLATED) as archive:
        for path in sorted(stage.rglob('*')):
            if path.is_file():
                archive.write(path, path.relative_to(stage))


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
  sudo apt install ./{args.package_name}-Linux-x86_64.deb
OpenDAW im Anwendungsmenü auswählen oder im Terminal opendaw eingeben.
Zum Entfernen sudo apt remove opendaw ausführen. Projekte und Benutzereinstellungen
bleiben erhalten.

English
From the package directory run:
  sudo apt install ./{args.package_name}-Linux-x86_64.deb
Open OpenDAW from the applications menu or run opendaw in a terminal.
To uninstall, run sudo apt remove opendaw. Projects and user settings are preserved.

Hilfe → Benutzerhandbuch / Help → User Manual
Deutsch: /opt/opendaw/docs/manual/de/README.html
English: /opt/opendaw/docs/manual/en/README.html
''')
    finish_stage(stage)
    control = package_root / 'DEBIAN/control'
    write(control, f'''Package: opendaw
Version: {args.deb_version}
Architecture: amd64
Maintainer: OpenDAW
Section: sound
Priority: optional
Pre-Depends: python3
Depends: libc6 (>= 2.39), libstdc++6 (>= 13), libasound2t64, libx11-6, libxext6, libfreetype6, libfontconfig1, libgl1, libsqlite3-0, xdg-utils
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
    install_linux_maintainer_scripts(args, package_root, version, '')
    subprocess.run(['dpkg-deb', '--build', '--root-owner-group', '-Zzstd', '-z10',
                    package_root, target], check=True, timeout=600)
    portable_suffix = '-Portable' if args.candidate_label or args.final_release else ''
    archive_path = args.output / f'{args.package_name}-Linux-x86_64{portable_suffix}.tar.gz'
    with tarfile.open(archive_path, 'x:gz') as archive:
        archive.add(stage, arcname=args.package_name)
    if args.candidate_label or args.final_release:
        update = args.output / f'{args.package_name}-Linux-x86_64-Update.deb'
        with target.open('rb') as original, update.open('xb') as copy:
            shutil.copyfileobj(original, copy)
    if args.update_from:
        package_linux_update(args, package_root, version)


def install_linux_maintainer_scripts(args, package_root, version, baseline):
    template = (args.source / 'scripts/update-linux-processes.py').read_text(encoding='utf-8')
    for phase in ('preinst', 'postinst', 'postrm'):
        script = package_root / 'DEBIAN' / phase
        write(script, template.replace('@PHASE@', phase).replace('@FROM_VERSION@', baseline)
              .replace('@TO_VERSION@', version).replace('@TO_PACKAGE_VERSION@', args.deb_version))
        script.chmod(0o755)


def package_linux_update(args, package_root, version):
    baseline = args.update_from[0]
    install_linux_maintainer_scripts(args, package_root, version, baseline)
    payload = package_root.parent / 'update'
    payload.mkdir()
    deb = payload / f'opendaw_{version}_amd64.deb'
    subprocess.run(['dpkg-deb', '--build', '--root-owner-group', '-Zzstd', '-z10',
                    package_root, deb], check=True, timeout=600)
    script = payload / 'install-update.sh'
    shutil.copy2(args.source / 'scripts/update-linux.sh', script)
    script.chmod(0o755)
    shutil.copy2(args.source / 'UPDATE.md', payload / 'UPDATE.md')
    write(payload / 'VERSION', f'{baseline}\n{version}\n{deb.name}\n')
    finish_stage(payload)
    archive_path = args.output / f'OpenDAW-{baseline}-to-{version}-Linux-x86_64-Update.tar.gz'
    with tarfile.open(archive_path, 'x:gz') as archive:
        archive.add(payload, arcname=f'OpenDAW-{args.update_from}-to-{version}-Linux-x86_64-Update')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('source', 'app', 'bridge', 'manual', 'notes', 'manifest', 'output'):
        parser.add_argument('--' + name, type=lambda s: Path(s).resolve(), required=True)
    for name in ('makensis', 'vc-redist', 'sdk'):
        parser.add_argument('--' + name, type=lambda s: Path(s).resolve())
    parser.add_argument('--update-from', action='append', default=[])
    parser.add_argument('--candidate-label', default='', help='Package label such as RC1')
    parser.add_argument('--final-release', action='store_true',
                        help='Use the final package names and a final Debian revision')
    parser.add_argument('--binary-source-manifest', type=lambda s: Path(s).resolve(),
                        help='Source manifest for the verified release binaries')
    parser.add_argument('--source-commit')
    args = parser.parse_args()
    version = re.search(r'OPENDAW_PRODUCT_VERSION "([0-9.]+)"',
                        (args.source / 'cmake/OpenDAWVersion.cmake').read_text(encoding='utf-8'))[1]
    rows = json.loads(args.manifest.read_bytes())
    windows = os.name == 'nt'
    if any(not re.fullmatch(r'[0-9]+\.[0-9]+\.[0-9]+', origin) for origin in args.update_from):
        parser.error('--update-from requires a three-part product version')
    if len(args.update_from) > 1 and not (windows and (args.candidate_label or args.final_release)):
        parser.error('Multiple update origins require labeled Windows release packaging')
    if args.candidate_label and not re.fullmatch(r'RC[1-9][0-9]*', args.candidate_label):
        parser.error('--candidate-label must have the form RC1')
    if (args.candidate_label or args.final_release) and args.update_from and not windows:
        parser.error('This Linux DEB serves for both installation and upgrade')
    if args.final_release and (args.candidate_label or not args.binary_source_manifest):
        parser.error('--final-release requires --binary-source-manifest and excludes --candidate-label')
    if not args.source_commit:
        args.source_commit = subprocess.check_output(['git', 'rev-parse', 'HEAD'], cwd=args.source, text=True).strip()
    if not re.fullmatch(r'[0-9a-f]{40}', args.source_commit):
        parser.error('--source-commit requires a 40-character Git commit ID')
    for name, digest in rows.items():
        assert sha(args.source / name) == digest, name
    if windows and not all((args.makensis, args.vc_redist)):
        parser.error('Windows requires --makensis and --vc-redist')
    args.output.mkdir(parents=True, exist_ok=True)
    suffix = 'Windows-x64-Setup.exe' if windows else 'Linux-x86_64.deb'
    args.package_name = f'OpenDAW-{version}'
    args.deb_version = version
    if args.candidate_label:
        args.package_name += '-' + args.candidate_label
        args.deb_version += '-1~' + args.candidate_label.lower()
    if args.final_release:
        args.deb_version += '-1'
    target = args.output / f'{args.package_name}-{suffix}'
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
