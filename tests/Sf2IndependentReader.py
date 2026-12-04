"""Independent SF2 byte-level oracle; intentionally shares no C++ reader/writer code."""
import json
import math
import struct
import sys
from pathlib import Path


def chunks(data, start, end):
    result = []
    while start < end:
        assert start + 8 <= end
        tag, size = struct.unpack_from('<4sI', data, start)
        payload = start + 8
        assert payload + size <= end
        result.append((tag, data[payload:payload + size]))
        start = payload + size + size % 2
    assert start == end
    return result


def rows(data, size):
    assert len(data) % size == 0
    return [data[n:n + size] for n in range(0, len(data), size)]


def inspect(path):
    data = path.read_bytes()
    assert data[:4] == b'RIFF' and data[8:12] == b'sfbk'
    assert struct.unpack_from('<I', data, 4)[0] + 8 == len(data)
    top = chunks(data, 12, len(data))
    assert [tag for tag, _ in top] == [b'LIST'] * 3
    assert [body[:4] for _, body in top] == [b'INFO', b'sdta', b'pdta']
    info, samples, tables = [chunks(body, 4, len(body)) for _, body in top]
    meta = dict(info)
    assert struct.unpack('<HH', meta[b'ifil']) == (2, 1)
    for tag in (b'isng', b'INAM', b'IENG', b'ICMT', b'ISFT'):
        assert len(meta[tag]) % 2 == 0 and meta[tag][-1] == 0
    assert [tag for tag, _ in samples] == [b'smpl']
    pcm = samples[0][1]
    assert len(pcm) % 2 == 0
    assert [tag for tag, _ in tables] == [b'phdr', b'pbag', b'pmod', b'pgen', b'inst', b'ibag', b'imod', b'igen', b'shdr']
    table = dict(tables)
    ph, ins, sh = rows(table[b'phdr'], 38), rows(table[b'inst'], 22), rows(table[b'shdr'], 46)
    pb, ib = rows(table[b'pbag'], 4), rows(table[b'ibag'], 4)
    pg, ig = rows(table[b'pgen'], 4), rows(table[b'igen'], 4)
    assert ph[-1][:3] == b'EOP' and ins[-1][:3] == b'EOI' and sh[-1][:3] == b'EOS'
    assert sh[-1][20:] == bytes(26)
    assert table[b'pmod'] == table[b'imod'] == bytes(10)
    assert struct.unpack('<HH', pb[-1]) == (len(pg) - 1, 0)
    assert struct.unpack('<HH', ib[-1]) == (len(ig) - 1, 0)
    headers = []
    for sample in sh[:-1]:
        start, end, loop_start, loop_end, rate, root, correction, link, kind = struct.unpack_from('<IIIIIBbHH', sample, 20)
        assert 0 <= start < end <= len(pcm) // 2
        assert end - start >= 48 and start + 8 <= loop_start < loop_end <= end - 8
        assert loop_end - loop_start >= 32
        assert pcm[end * 2:(end + 46) * 2] == bytes(92)
        values = struct.unpack_from('<' + str(end - start) + 'h', pcm, start * 2)
        assert max(abs(value) for value in values) > 1000
        if kind in (2, 4):
            assert 0 <= link < len(sh) - 1
        headers.append(dict(start=start, end=end, loop_start=loop_start, loop_end=loop_end,
                            rate=rate, root=root, correction=correction, link=link, kind=kind, values=values))
    zones = []
    for instrument_index, instrument in enumerate(ins[:-1]):
        begin = struct.unpack_from('<H', instrument, 20)[0]
        end = struct.unpack_from('<H', ins[instrument_index + 1], 20)[0]
        assert 0 <= begin < end < len(ib)
        for bag_index in range(begin, end):
            first = struct.unpack_from('<H', ib[bag_index])[0]
            last = struct.unpack_from('<H', ib[bag_index + 1])[0]
            generators = [struct.unpack('<HH', row) for row in ig[first:last]]
            assert [key for key, _ in generators[:2]] == [43, 44]
            assert generators[-1][0] == 53 and generators[-1][1] < len(headers)
            assert len({key for key, _ in generators}) == len(generators)
            zones.append(dict(generators))
    for index, preset in enumerate(ph[:-1]):
        program, bank, begin = struct.unpack_from('<HHH', preset, 20)
        end = struct.unpack_from('<H', ph[index + 1], 24)[0]
        assert 0 <= program <= 127 and 0 <= bank <= 128 and 0 <= begin < end < len(pb)
        for bag in range(begin, end):
            first = struct.unpack_from('<H', pb[bag])[0]
            last = struct.unpack_from('<H', pb[bag + 1])[0]
            generators = [struct.unpack('<HH', row) for row in pg[first:last]]
            assert generators[-1][0] == 41 and generators[-1][1] < len(ins) - 1
    return headers, zones


def main():
    root = Path(sys.argv[1])
    files = {
        'structure': root / 'phase5b-structure/structure.sf2',
        'zones': root / 'phase5b-zones/zones.sf2',
        'loops': root / 'phase5b-loops/loop.sf2',
        'stereo': root / 'phase5b-stereo/stereo.sf2',
    }
    reports = {}
    for case, path in files.items():
        headers, zones = inspect(path)
        if case == 'structure':
            assert len(headers) == len(zones) == 1 and headers[0]['end'] == 4800
            assert zones[0][43] == 0x7f00 and zones[0][44] == 0x7f01 and zones[0][58] == 69
            for n, value in enumerate(headers[0]['values'][:128]):
                assert abs(value - int(8000 * math.sin(2 * math.pi * 440 * n / 48000))) <= 1
        elif case == 'zones':
            assert len(zones) == 2
            for index, (low, high, vlow, vhigh, root_key) in enumerate(((36, 60, 1, 63, 69), (61, 96, 64, 127, 72))):
                zone = zones[index]
                assert zone[43] == low | high << 8 and zone[44] == vlow | vhigh << 8
                assert zone[58] == root_key and zone[51] == 2 and zone[52] == 65536 - 13
                assert zone[48] == 60 and zone[17] == 65536 - 250 and zone[34] == 65536 - 6000
                assert zone[37] == 120 and zone[38] == 65536 - 3000 and zone[8] == 12000 and zone[57] == 2
                assert headers[index]['end'] - headers[index]['start'] == 4552
        elif case == 'loops':
            assert headers[0]['loop_start'] == 700 and headers[0]['loop_end'] == 3900 and zones[0][54] == 3
        elif case == 'stereo':
            assert len(headers) == len(zones) == 2
            assert (headers[0]['kind'], headers[0]['link'], headers[1]['kind'], headers[1]['link']) == (4, 1, 2, 0)
            assert zones[0][17] == 65536 - 500 and zones[1][17] == 500
            assert headers[0]['values'] != headers[1]['values']
        reports[case] = dict(samples=len(headers), zones=len(zones))
    for rate in (22050, 44100, 48000, 96000):
        headers, zones = inspect(root / f'phase5b-rates/{rate}.sf2')
        assert len(headers) == 1 and headers[0]['rate'] == rate and headers[0]['end'] == rate // 10
    print(json.dumps(dict(independent_reader=True, tables_checked=9, cases=reports, rates=[22050, 44100, 48000, 96000])))


if __name__ == '__main__':
    main()
