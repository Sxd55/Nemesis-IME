"""Validate fresh synthetic-build artifacts without touching installed data."""
import argparse
import importlib.util
import json
from pathlib import Path
import struct
import zlib

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location('lex_build', ROOT / 'make_lexicon.py')
module = importlib.util.module_from_spec(spec); spec.loader.exec_module(module)


def verify(directory):
    blob = (directory / 'tip_lex.dat').read_bytes()
    report = json.loads((directory / 'build-report.json').read_text(encoding='utf-8'))
    assert blob[:8] == b'MMFLEXG\0'
    counts = struct.unpack_from('<6I', blob, 8)
    words, chars, bigrams, syllables, hot, samples = counts
    off_words, off_samples, off_chars, off_big, off_hot, off_syl, total, version, crc = struct.unpack_from('<7QII', blob, 32)
    assert version == 2 and total == len(blob) and len(blob) == report['files']['tip_lex.dat']['bytes']
    zero_crc = bytearray(blob); struct.pack_into('<I', zero_crc, 92, 0)
    assert crc == zlib.crc32(zero_crc) & 0xffffffff
    assert module.digest(blob) == report['files']['tip_lex.dat']['sha256']
    names = []; pos = off_syl
    for _ in range(syllables):
        length = blob[pos]; pos += 1; names.append(blob[pos:pos + length].decode('ascii')); pos += length
    assert pos == off_words and names == sorted(set(names))
    rows = []; offsets = {}; pos = off_words; previous = ''; last_freq = None; layers = [0, 0, 0]
    while pos < off_samples:
        start = pos; hdr, n = blob[pos:pos + 2]; pos += 2
        length, source = hdr >> 4, hdr & 15
        assert 1 <= length <= 15 and source in (0, 1, 2)
        if n:
            assert n == length
            ids = struct.unpack_from('<' + 'H' * n, blob, pos); pos += 2 * n
            reading = ' '.join(names[i] for i in ids)
            assert reading > previous
            previous = reading; last_freq = None; offsets[len(rows)] = start - off_words
        else:
            assert previous
        word = blob[pos:pos + length * 2].decode('utf-16le'); pos += length * 2
        frequency = 0; shift = 0
        while True:
            value = blob[pos]; pos += 1; frequency |= (value & 127) << shift
            if not value & 128: break
            shift += 7; assert shift < 35
        assert frequency > 0 and (last_freq is None or frequency <= last_freq)
        last_freq = frequency
        rows.append((previous, word, frequency)); layers[source] += 1
    assert pos == off_samples and len(rows) == words == report['word_count']
    for index in range(samples):
        row, offset = struct.unpack_from('<II', blob, off_samples + index * 8)
        assert offsets[row] == offset
    assert samples and off_chars == off_samples + samples * 8
    assert off_big == off_chars + chars * 8 and off_hot == off_big and bigrams == 0
    last_sid = -1
    for index in range(chars):
        sid, char, freq = struct.unpack_from('<HHI', blob, off_chars + index * 8)
        assert last_sid <= sid < syllables and freq > 0 and char <= 0xffff
        last_sid = sid
    checked = 0
    text = (directory / 'tip_lex_ref10k.tsv').read_text(encoding='utf-8')
    assert module.digest(text.encode()) == report['files']['tip_lex_ref10k.tsv']['sha256']
    for line in text.splitlines():
        if not line or line.startswith('#'): continue
        idx, py, word, freq = line.split('\t')
        assert rows[int(idx)] == (py, word, int(freq)); checked += 1
    assert checked == 10000
    assert set(layers) and layers == [report['layers'][k] for k in ('core', 'long_tail', 'authored_domain')]
    assert ('huan kuan', '还款', 8500) in rows
    assert ('lv xing', '旅行', 9000) in rows
    assert module.normalize('lǜ') == 'lv' and module.normalize('lüè') == 'lve' and module.normalize('juǎn') == 'jvan'
    for source in json.loads(module.MANIFEST.read_text(encoding='utf-8'))['sources']:
        assert source['commit'] in text
        assert 'MIT License' in text or 'MIT LICENSE' in text
        for item in source['files']:
            assert item['sha256'] in text and item['url'] in text
    return {'word_rows': words, 'character_rows': chars, 'references': checked, 'layers': layers,
            'binary_sha256': module.digest(blob), 'ref_sha256': module.digest(text.encode())}


if __name__ == '__main__':
    parser = argparse.ArgumentParser(__doc__); parser.add_argument('directory', type=Path)
    parser.add_argument('--compare', type=Path)
    args = parser.parse_args(); result = verify(args.directory)
    if args.compare:
        other = verify(args.compare)
        assert result == other
        for name in ('tip_lex.dat', 'tip_lex_ref10k.tsv', 'build-report.json'):
            assert (args.directory / name).read_bytes() == (args.compare / name).read_bytes(), name
        result['reproducible_files'] = 3
    print(json.dumps(result, ensure_ascii=False, indent=2))
