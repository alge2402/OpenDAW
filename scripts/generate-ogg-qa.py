"""Generate deterministic OpenDAW Ogg/Vorbis QA, with independent FFmpeg PCM."""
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
        import_archive(args.archive, args.archive_sha256, args.output, 'scripts/generate-ogg-qa.py')
        return
    if not args.ffmpeg:
        raise RuntimeError('QA requires FFmpeg with libvorbis/libopus; OpenDAW playback does not.')
    args.output.mkdir(parents=True, exist_ok=True)

    def run(*command):
        subprocess.run([str(args.ffmpeg), '-hide_banner', '-loglevel', 'error', '-y', *map(str, command)], check=True, timeout=90)

    def source(path, rate, channels, frames):
        left = '0.12*sin(2*PI*220*t)*(0.6+0.4*sin(2*PI*0.7*t))+0.025*sin(2*PI*(600*t+10*t*t))'
        right = '0.09*sin(2*PI*330*t)*(0.7+0.3*cos(2*PI*0.4*t))'
        expr = left if channels == 1 else '|'.join([left, right] + [left] * (channels-2))
        run('-f', 'lavfi', '-i', f'aevalsrc={expr}:s={rate}:n=1024', '-af', f'atrim=end_sample={frames}', '-c:a', 'pcm_f32le', path)

    entries = []

    def encode(name, rate, channels, frames, quality):
        original = args.output / (name + '-source.wav')
        source(original, rate, channels, frames)
        path = args.output / (name + '.ogg')
        run('-i', original, '-c:a', 'libvorbis', '-q:a', quality, '-metadata', 'title=OpenDAW Vorbis QA',
            '-metadata', 'comment=Deterministic tones; Umlaute: äöü; no third-party recordings', path)
        run('-i', path, '-c:a', 'pcm_f32le', args.output / (name + '-reference.wav'))
        entries.append(dict(name=name, rate=rate, channels=channels, frames=frames, quality=quality,
                            bytes=path.stat().st_size, sha256=hashlib.sha256(path.read_bytes()).hexdigest()))

    for rate in [8000, 16000, 22050, 32000, 44100, 48000, 96000]:
        for channels in [1, 2]:
            for quality in [0, 5]:
                encode(f'vorbis-{rate}-{channels}-q{quality}', rate, channels, rate*2+137, quality)
    for name, rate, channels, frames, quality in [
        ('gesture', 48000, 2, 144000, 5),
        ('short', 44100, 1, 257, 3),
        ('short-stereo', 48000, 2, 137, 5),
        ('short-tiny', 8000, 1, 17, 0),
        ('long-vbr', 48000, 2, 48000*300+137, 4),
        ('high-quality', 192000, 2, 192000+137, 10),
        ('unsupported-surround', 48000, 6, 48000, 3),
    ]:
        encode(name, rate, channels, frames, quality)
    run('-i', args.output / 'gesture-source.wav', '-c:a', 'libopus', args.output / 'opus.ogg')
    run('-i', args.output / 'gesture-source.wav', '-c:a', 'flac', '-f', 'ogg', args.output / 'ogg-flac.ogg')
    (args.output / 'chained.ogg').write_bytes((args.output / 'gesture.ogg').read_bytes() + (args.output / 'short.ogg').read_bytes())
    (args.output / 'manifest.json').write_text(json.dumps(dict(
        generator='scripts/generate-ogg-qa.py',
        ffmpeg=subprocess.check_output([str(args.ffmpeg), '-version'], text=True).splitlines()[0],
        signal='220/330 Hz amplitude-modulated tones plus chirp; OpenDAW-generated mathematical signals',
        files=entries), indent=2) + '\n', encoding='utf-8')
    print(f'Generated {len(entries)} Ogg Vorbis pairs, Opus/Ogg-FLAC and chained rejection fixtures.')


if __name__ == '__main__':
    main()
