#!/usr/bin/python3
"""Maintain the installation-scoped update barrier across dpkg phases."""
import contextlib
import ctypes
import json
import os
from pathlib import Path
import pwd
import re
import select
import signal
import stat
import subprocess
import sys
import time


PROGRAMS = ('OpenDAW', 'OpenDAW-MCP-Server', 'OpenDAWPluginScanner',
            'OpenDAW-Cluster-Worker', 'OpenDAW-Cluster-Compute')
HELPERS = {'OpenDAW-MCP-Server', 'OpenDAWPluginScanner'}
PHASE = '@PHASE@'
FROM_VERSION = '@FROM_VERSION@'
TO_VERSION = '@TO_VERSION@'
TO_PACKAGE_VERSION = '@TO_PACKAGE_VERSION@'


class Image:
    def __init__(self, process, name, fd):
        self.proc = process
        self.name = name
        self.pid = int(process.name)
        self.fd = fd

    def __str__(self):
        return f'{self.name} (PID {self.pid})'

    def running(self):
        poll = select.poll()
        poll.register(self.fd, select.POLLIN)
        return not poll.poll(0)

    def send(self, signum):
        try:
            signal.pidfd_send_signal(self.fd, signum)
        except ProcessLookupError:
            pass
        except OSError as error:
            raise RuntimeError(f'{self}: {error.strerror}') from error


@contextlib.contextmanager
def images(root):
    names = {str(root / name): name for name in PROGRAMS}
    short_names = {name[:15] for name in PROGRAMS}
    candidates = []
    try:
        for process in Path('/proc').iterdir():
            if not process.name.isdecimal():
                continue
            try:
                # Open the pidfd first. A reused PID cannot be signalled through it.
                name = (process / 'comm').read_text(errors='replace').rstrip('\n')
                if name not in short_names:
                    # The command name may be changed by a library. The path is authoritative.
                    path = os.readlink(process / 'exe').removesuffix(' (deleted)')
                    if path not in names:
                        continue
                fd = os.pidfd_open(int(process.name))
            except (FileNotFoundError, ProcessLookupError, PermissionError):
                continue
            try:
                path = os.readlink(process / 'exe').removesuffix(' (deleted)')
                if path in names:
                    image = Image(process, names[path], fd)
                    if image.running():
                        candidates.append(image)
                        fd = None
            except (FileNotFoundError, ProcessLookupError):
                pass
            except PermissionError as error:
                raise RuntimeError(f'{name} (PID {process.name}): cannot verify executable path') from error
            finally:
                if fd is not None:
                    os.close(fd)
        yield candidates
    finally:
        for image in candidates:
            os.close(image.fd)


def describe(processes):
    return ', '.join(map(str, processes))


def confirm(processes):
    if not processes:
        return False
    listing = describe(processes)
    print(f'OpenDAW processes: {listing}', flush=True)
    if os.environ.get('OPENDAW_STOP_PROCESSES') == '1':
        return True
    try:
        with open('/dev/tty', encoding='utf-8') as tty_in, open('/dev/tty', 'w', encoding='utf-8') as tty_out:
            tty_out.write('Save open songs and SoundFont projects and finish recordings and exports.\n'
                          'OpenDAW will request shutdown and may terminate its MCP and scanner helpers.\n'
                          'External clients stay open. Allow shutdown for this installation? [y/N] ')
            tty_out.flush()
            if tty_in.readline().strip().lower() in {'y', 'yes', 'j', 'ja'}:
                return True
    except OSError as error:
        raise RuntimeError(f'{listing}: no interactive confirmation available. '
                           'Use OPENDAW_STOP_PROCESSES=1 only to authorize automatic closure.') from error
    raise RuntimeError('Automatic OpenDAW shutdown was declined.')


class XEvent(ctypes.Structure):
    _fields_ = [('type', ctypes.c_int), ('serial', ctypes.c_ulong), ('send_event', ctypes.c_int),
                ('display', ctypes.c_void_p), ('window', ctypes.c_ulong), ('message_type', ctypes.c_ulong),
                ('format', ctypes.c_int), ('data', ctypes.c_long * 5)]


def close_x11(pid):
    """Request the normal window close as the desktop user of the verified image."""
    lib = ctypes.CDLL('libX11.so.6')
    display_type = ctypes.c_void_p
    atom = ctypes.c_ulong
    lib.XOpenDisplay.argtypes = [ctypes.c_char_p]
    lib.XOpenDisplay.restype = display_type
    lib.XDefaultRootWindow.argtypes = [display_type]
    lib.XDefaultRootWindow.restype = atom
    lib.XInternAtom.argtypes = [display_type, ctypes.c_char_p, ctypes.c_int]
    lib.XInternAtom.restype = atom
    lib.XGetWindowProperty.argtypes = [display_type, atom, atom, ctypes.c_long, ctypes.c_long, ctypes.c_int,
                                     atom, ctypes.POINTER(atom), ctypes.POINTER(ctypes.c_int),
                                     ctypes.POINTER(atom), ctypes.POINTER(atom), ctypes.POINTER(ctypes.c_void_p)]
    lib.XFree.argtypes = [ctypes.c_void_p]
    lib.XSendEvent.argtypes = [display_type, atom, ctypes.c_int, ctypes.c_long, ctypes.c_void_p]
    lib.XCloseDisplay.argtypes = [display_type]
    display = lib.XOpenDisplay(None)
    if not display:
        return False
    try:
        root = lib.XDefaultRootWindow(display)

        def property32(window, name, limit):
            kind, count, remain, fmt, result = atom(), atom(), atom(), ctypes.c_int(), ctypes.c_void_p()
            key = lib.XInternAtom(display, name, True)
            if not key:
                return []
            failure = lib.XGetWindowProperty(display, window, key, 0, limit, False, 0,
                                             ctypes.byref(kind), ctypes.byref(fmt), ctypes.byref(count),
                                             ctypes.byref(remain), ctypes.byref(result))
            try:
                if failure or not result or fmt.value != 32:
                    return []
                data = ctypes.cast(result, ctypes.POINTER(atom))
                return list(data[:count.value])
            finally:
                if result:
                    lib.XFree(result)

        for window in property32(root, b'_NET_CLIENT_LIST', 4096):
            if property32(window, b'_NET_WM_PID', 1) != [pid]:
                continue
            # Avoid implicitly closing a transient plugin or confirmation dialog.
            if property32(window, b'WM_TRANSIENT_FOR', 1):
                continue
            event = XEvent(type=33, display=display, window=window,
                           message_type=lib.XInternAtom(display, b'_NET_CLOSE_WINDOW', False), format=32)
            event.data[1] = 2  # Request from a pager/desktop utility.
            storage = (ctypes.c_long * 24)()  # XEvent union has space for 24 longs.
            ctypes.memmove(storage, ctypes.byref(event), ctypes.sizeof(event))
            return bool(lib.XSendEvent(display, root, False, (1 << 19) | (1 << 20), storage))
        return False
    finally:
        lib.XCloseDisplay(display)


def request_gui_close(image):
    if not image.running():
        return
    try:
        owner = pwd.getpwuid(image.proc.stat().st_uid)
        raw = (image.proc / 'environ').read_bytes().split(b'\0')
        env = {'HOME': owner.pw_dir, 'PATH': '/usr/bin:/bin'}
        for item in raw:
            key, _, value = item.partition(b'=')
            if key in {b'DISPLAY', b'XAUTHORITY'}:
                env[key.decode()] = os.fsdecode(value)
        if not env.get('DISPLAY'):
            raise RuntimeError('no X11 desktop was found')
        credentials = {}
        if os.geteuid() == 0:
            credentials = dict(user=owner.pw_uid, group=owner.pw_gid, extra_groups=[])
        code = Path(__file__).read_text(encoding='utf-8')
        result = subprocess.run(['/usr/bin/python3', '-c', code, 'close-x11', str(image.pid)],
                                env=env, timeout=5, **credentials)
        if result.returncode:
            raise RuntimeError('the window manager did not expose a matching window')
    except (OSError, ValueError, RuntimeError, subprocess.TimeoutExpired) as error:
        print(f'{image}: {error}. Waiting for the regular OpenDAW shutdown.', flush=True)


def service_units(processes):
    """Only stop a system service whose actual main process was identified."""
    units = set()
    if not Path('/run/systemd/system').is_dir():
        return units
    for image in processes:
        if image.name not in {'OpenDAW-MCP-Server', 'OpenDAW-Cluster-Worker'}:
            continue
        try:
            cgroup = (image.proc / 'cgroup').read_text()
            match = re.search(r'^0::/system\.slice/([A-Za-z0-9_.@-]+\.service)$', cgroup, re.MULTILINE)
            if not match:
                continue
            unit = match[1]
            pid = subprocess.check_output(['/usr/bin/systemctl', 'show', '-p', 'MainPID', '--value', '--', unit],
                                          text=True, timeout=3).strip()
            if pid == str(image.pid) and image.running():
                units.add(unit)
        except (OSError, subprocess.SubprocessError):
            continue
    return units


def wait_for(root, names, seconds):
    deadline = time.monotonic() + seconds
    while True:
        with images(root) as processes:
            remaining = [image for image in processes if image.name in names]
            if not remaining:
                return ''
            if time.monotonic() >= deadline:
                return describe(remaining)
        time.sleep(0.2)


def shutdown(root, authorized, legacy):
    with images(root) as processes:
        if not processes:
            return
        if not authorized:
            raise RuntimeError(f'{describe(processes)}: started after the initial check. Retry to authorize closure.')
        units = service_units(processes)
        for image in processes:
            if image.name == 'OpenDAW':
                print(f'Closing {image}.', flush=True)
                if legacy:
                    request_gui_close(image)
    remaining = wait_for(root, {'OpenDAW', 'OpenDAW-Cluster-Compute'}, 45)
    if remaining:
        raise RuntimeError(f'{remaining}: save open work and finish active recording, analysis or render operations.')
    with images(root) as processes:
        for image in processes:
            if legacy and (image.name in HELPERS or image.name == 'OpenDAW-Cluster-Worker'):
                print(f'Requesting shutdown of {image}.', flush=True)
                image.send(signal.SIGTERM)
    remaining = wait_for(root, {'OpenDAW-Cluster-Worker', 'OpenDAW-Cluster-Compute'}, 30)
    if remaining:
        raise RuntimeError(f'{remaining}: rendering or worker shutdown did not finish in time.')
    if not legacy and wait_for(root, HELPERS, 4):
        with images(root) as processes:
            for image in processes:
                if image.name in HELPERS:
                    print(f'Requesting shutdown of {image}.', flush=True)
                    image.send(signal.SIGTERM)
    if wait_for(root, HELPERS, 4):
        with images(root) as processes:
            for image in processes:
                if image.name in HELPERS:
                    print(f'Ending helper {image}.', flush=True)
                    image.send(signal.SIGKILL)
    remaining = wait_for(root, PROGRAMS, 4)
    if remaining:
        raise RuntimeError(f'{remaining}: still running after the shutdown deadline.')
    # Their executables are already blocked. Stopping now avoids sending
    # systemd's group-wide termination signals to an active audio job.
    for unit in sorted(units):
        pid = subprocess.check_output(['/usr/bin/systemctl', 'show', '-p', 'MainPID', '--value', '--', unit],
                                      text=True, timeout=3).strip()
        if pid == '0':
            print(f'Stopping OpenDAW service {unit}.', flush=True)
            # The verified service must contain no other live processes.
            group = Path('/sys/fs/cgroup/system.slice') / unit
            files = list(group.rglob('cgroup.procs')) if group.is_dir() else []
            if not any(path.read_text().strip() for path in files):
                subprocess.run(['/usr/bin/systemctl', 'stop', '--', unit], check=True, timeout=15)


def program_file(root, name):
    if name not in PROGRAMS:
        raise RuntimeError(f'Unexpected OpenDAW program {name!r}')
    path = root / name
    if not stat.S_ISREG(path.lstat().st_mode):
        raise RuntimeError(f'{path} is not a regular installation file.')
    return path


def read_modes(root):
    result = {}
    for name in PROGRAMS:
        try:
            result[name] = stat.S_IMODE(program_file(root, name).stat().st_mode)
        except FileNotFoundError:
            continue
    return result


def restore_modes(root, modes):
    for name, mode in modes.items():
        if type(mode) is not int or not 0 <= mode <= 0o777:
            raise RuntimeError(f'Invalid launch permission for {name}')
        program_file(root, name).chmod(mode)


def inspect_gate(gate):
    if not stat.S_ISDIR(gate.lstat().st_mode):
        raise RuntimeError(f'Invalid update directory {gate}')
    file = gate / 'modes.json'
    if not stat.S_ISREG(file.lstat().st_mode):
        raise RuntimeError(f'Invalid update journal {file}')
    return json.loads(file.read_text())


def release(root, gate, restore):
    try:
        modes = inspect_gate(gate)
    except FileNotFoundError:
        if gate.exists():
            gate.rmdir()
        return
    if restore:
        restore_modes(root, modes)
    (gate / 'modes.json').unlink()
    gate.rmdir()


def run_phase():
    action = sys.argv[1] if len(sys.argv) > 1 else ''
    staging_root = Path(os.environ.get('DPKG_ROOT') or '/').resolve()
    root = staging_root / 'opt/opendaw'
    gate = root / '.opendaw-update'
    if root.resolve() != root:
        raise RuntimeError(f'Installation path must not use a symbolic link: {root}')
    if PHASE == 'postrm':
        if action in {'abort-install', 'abort-upgrade', 'failed-upgrade'}:
            release(root, gate, restore=True)
        elif action == 'upgrade' and len(sys.argv) >= 3 and subprocess.run(
                ['/usr/bin/dpkg', '--compare-versions', sys.argv[2], 'lt', TO_PACKAGE_VERSION]).returncode == 0:
            # The older package does not have a postinst hook to clear a
            # barrier left by a failed verification of this candidate.
            release(root, gate, restore=False)
        return
    if PHASE == 'postinst':
        if action == 'configure':
            print('Verifying OpenDAW package files and version.', flush=True)
            info = json.loads((root / 'BUILD_INFO.json').read_text())
            if info['productVersion'] != TO_VERSION:
                raise RuntimeError(f'Installed OpenDAW version must be {TO_VERSION}.')
            subprocess.run(['/usr/bin/sha256sum', '--quiet', '--strict', '-c', 'SHA256SUMS.txt'], cwd=root, check=True)
            release(root, gate, restore=False)
            print(f'OpenDAW {TO_VERSION} is ready.', flush=True)
        return
    if FROM_VERSION and (action != 'upgrade' or len(sys.argv) < 3 or sys.argv[2] != FROM_VERSION):
        raise RuntimeError(f'This update requires OpenDAW {FROM_VERSION} installed as an amd64 package.')
    if action not in {'install', 'upgrade'} or not root.exists():
        return
    if gate.exists() or gate.is_symlink():
        release(root, gate, restore=True)
    modes = read_modes(root)
    if not modes:
        return
    installed = json.loads((root / 'BUILD_INFO.json').read_text())
    if installed['productName'] != 'OpenDAW' or installed['platform'] != 'Ubuntu Linux x64':
        raise RuntimeError(f'Cannot verify OpenDAW installation in {root}')
    print('Searching for processes from this OpenDAW installation.', flush=True)
    with images(root) as processes:
        authorized = confirm(processes)
    gate.mkdir(mode=0o755)
    try:
        (gate / 'modes.json').write_text(json.dumps(modes), encoding='utf-8')
        for name, mode in modes.items():
            program_file(root, name).chmod(mode & ~0o111)
        shutdown(root, authorized or os.environ.get('OPENDAW_STOP_PROCESSES') == '1',
                 legacy='buildRevision' not in installed)
        print('OpenDAW has stopped. dpkg can replace its program files.', flush=True)
    except BaseException:
        release(root, gate, restore=True)
        raise


if __name__ == '__main__':
    try:
        if len(sys.argv) == 3 and sys.argv[1] == 'close-x11':
            sys.exit(0 if close_x11(int(sys.argv[2])) else 1)
        run_phase()
    except (OSError, ValueError, KeyError, RuntimeError, subprocess.SubprocessError) as error:
        print(f'OpenDAW update: {error}', file=sys.stderr)
        sys.exit(1)
