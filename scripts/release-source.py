"""Write a manifest for the current source checkout and an archive of its Git revision."""
import argparse
import gzip
import hashlib
import json
from pathlib import Path
import subprocess


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--manifest', required=True, type=Path)
    parser.add_argument('--archive', type=Path)
    args = parser.parse_args()
    root = Path(__file__).resolve().parents[1]

    def git(*options):
        return subprocess.check_output(['git', *options], cwd=root)

    if git('status', '--porcelain', '--untracked-files=no'):
        parser.error('Commit tracked source changes before generating release metadata')
    revision = git('rev-parse', 'HEAD').decode().strip()
    files = sorted(path for path in git('ls-files', '-z').decode('utf-8').split('\0') if path)
    checksums = {}
    for path in files:
        with (root / path).open('rb') as stream:
            checksums[path] = hashlib.file_digest(stream, 'sha256').hexdigest()
    args.manifest.parent.mkdir(parents=True, exist_ok=True)
    args.manifest.write_text(json.dumps(checksums, indent=2, ensure_ascii=False) + '\n', encoding='utf-8')
    if args.archive:
        args.archive.parent.mkdir(parents=True, exist_ok=True)
        prefix = args.archive.name.removesuffix('-Source.tar.gz') + '/'
        with subprocess.Popen(['git', 'archive', '--format=tar', f'--prefix={prefix}', revision],
                              cwd=root, stdout=subprocess.PIPE) as archive:
            with args.archive.open('xb') as destination, gzip.GzipFile(
                filename='', fileobj=destination, mode='wb', mtime=0
            ) as compressed:
                for block in iter(lambda: archive.stdout.read(1024 * 1024), b''):
                    compressed.write(block)
            if archive.wait() != 0:
                args.archive.unlink()
                raise RuntimeError('git archive failed')
    print(revision)


if __name__ == '__main__':
    main()
