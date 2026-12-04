"""Generate OpenDAW-owned deterministic MP3 signals; FFmpeg is QA-only, not shipped."""
import argparse
import hashlib
import json
from pathlib import Path
import shutil
import subprocess


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--output', required=True, type=Path)
    parser.add_argument('--ffmpeg', default=shutil.which('ffmpeg'))
    parser.add_argument('--archive', type=Path)
    parser.add_argument('--archive-sha256')
    args = parser.parse_args()
    if args.archive:
        from qa_fixture_archive import import_archive
        import_archive(args.archive, args.archive_sha256, args.output, 'scripts/generate-mp3-qa.py')
        return
    if not args.ffmpeg:
        raise RuntimeError('MP3 QA generation requires FFmpeg with libmp3lame; the application does not.')
    args.output.mkdir(parents=True, exist_ok=True)

    def run(*command):
        subprocess.run([str(args.ffmpeg), '-hide_banner', '-loglevel', 'error', '-y', *map(str, command)], check=True, timeout=90)

    def signal(path, rate, channels, frames):
        left = '0.12*sin(2*PI*220*t)*(0.6+0.4*sin(2*PI*0.7*t))+0.025*sin(2*PI*(600*t+10*t*t))'
        right = '0.09*sin(2*PI*330*t)*(0.7+0.3*cos(2*PI*0.4*t))'
        expr = left if channels == 1 else left + '|' + right
        run('-f', 'lavfi', '-i', f'aevalsrc={expr}:s={rate}:n=1024', '-af', f'atrim=end_sample={frames}', '-c:a', 'pcm_f32le', path)

    entries = []
    for rate in [8000, 11025, 12000, 16000, 22050, 24000, 32000, 44100, 48000]:
        version = 'mpeg1' if rate >= 32000 else 'mpeg2' if rate >= 16000 else 'mpeg25'
        for channels in [1, 2]:
            frames = rate * 2 + 137
            source = args.output / f'signal-{rate}-{channels}.wav'
            signal(source, rate, channels, frames)
            bitrate = 128 if rate >= 32000 else 64 if rate >= 16000 else 24
            modes = [(f'cbr{bitrate}', ['-b:a', f'{bitrate}k']), ('vbr', ['-q:a', '4'])]
            if rate == 44100:
                modes += [(f'cbr{b}', ['-b:a', f'{b}k']) for b in [32, 64, 192, 256, 320]]
            for mode, options in modes:
                name = f'{version}-{rate}-{channels}-{mode}'
                path = args.output / (name + '.mp3')
                run('-i', source, '-c:a', 'libmp3lame', *options, '-write_xing', '1', '-id3v2_version', '3', '-write_id3v1', '1', '-metadata', 'title=OpenDAW deterministic MP3 QA', path)
                reference = args.output / (name + '-reference.wav')
                run('-i', path, '-c:a', 'pcm_f32le', reference)
                entries.append(dict(name=name, rate=rate, channels=channels, frames=frames, mode=mode, version=version,
                                    sha256=hashlib.sha256(path.read_bytes()).hexdigest()))
    for name, rate, channels, frames, options in [
        ('gesture', 48000, 2, 144000, ['-q:a', '2']),
        ('short', 44100, 1, 257, ['-q:a', '2']),
        ('short-stereo', 48000, 2, 137, ['-b:a', '128k']),
        ('short-mpeg25', 8000, 1, 17, ['-b:a', '24k']),
        ('long-cbr', 48000, 2, 48000 * 300 + 137, ['-b:a', '192k']),
        ('long-vbr', 48000, 2, 48000 * 300 + 137, ['-q:a', '3']),
    ]:
        source = args.output / (name + '-source.wav')
        signal(source, rate, channels, frames)
        path = args.output / (name + '.mp3')
        run('-i', source, '-c:a', 'libmp3lame', *options, '-write_xing', '1', '-id3v2_version', '4', '-metadata', 'title=OpenDAW MP3 QA', path)
        run('-i', path, '-c:a', 'pcm_f32le', args.output / (name + '-reference.wav'))
        entries.append(dict(name=name, rate=rate, channels=channels, frames=frames, sha256=hashlib.sha256(path.read_bytes()).hexdigest()))
    run('-i', args.output / 'signal-44100-2.wav', '-c:a', 'libmp3lame', '-b:a', '128k', '-write_xing', '0', '-id3v2_version', '0', args.output / 'untagged.mp3')
    data = dict(generator='scripts/generate-mp3-qa.py', ffmpeg=subprocess.check_output([str(args.ffmpeg), '-version'], text=True).splitlines()[0],
                signal='deterministic 220/330 Hz amplitude-modulated tones plus chirp; no third-party recordings', files=entries)
    (args.output / 'manifest.json').write_text(json.dumps(data, indent=2) + '\n', encoding='utf-8')
    print(f'Generated {len(entries)} MP3 reference pairs and an untagged stream in {args.output}')


if __name__ == '__main__':
    main()
