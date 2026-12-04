"""Ship complete corresponding encoder sources and standalone rebuild adapter."""
from pathlib import Path
import hashlib, sys, zipfile
root = Path(__file__).resolve().parents[1] / 'third_party/lame'
target = Path(sys.argv[1]).resolve()
for line in (root/'UPSTREAM_SHA256SUMS.txt').read_text(encoding='utf-8').splitlines():
    digest, name = line.split('  ', 1)
    source = (root/name).resolve()
    assert source.is_relative_to(root.resolve())
    assert hashlib.sha256(source.read_bytes()).hexdigest() == digest, name
assert not target.exists(), 'Never overwrite an existing source archive'
with zipfile.ZipFile(target, 'x', compression=zipfile.ZIP_DEFLATED, compresslevel=9) as archive:
    for file in sorted(root.rglob('*')):
        if file.is_file():
            archive.write(file, file.relative_to(root).as_posix())
with zipfile.ZipFile(target) as archive:
    assert archive.testzip() is None
    assert {'CMakeLists.txt','README.OpenDAW.md','lame-RELEASE__4_0/COPYING','lame-RELEASE__4_0/include/lame.h'} <= set(archive.namelist())
print('Complete LAME source:', target, hashlib.sha256(target.read_bytes()).hexdigest())
