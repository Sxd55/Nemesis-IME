#!/usr/bin/env python3
"""Offline, hash-pinned MMFLEXG v2 lexicon build. Never reads a user profile.

Inputs are exclusively manifest-pinned MIT upstream data and the repository's
explicitly authored CC0 domain list. There is no network or held-out test input.
"""
from __future__ import annotations
import argparse
from collections import Counter, defaultdict
import hashlib
import json
import math
from pathlib import Path
import re
import struct
import unicodedata
import zlib

ROOT = Path(__file__).resolve().parent
MANIFEST = ROOT / 'data/lexicon/source-manifest.json'
DOMAIN = ROOT / 'data/lexicon/domain.tsv'
VERSION = '2026.10.20.1'


def digest(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def normalize(value: str) -> str:
    # Preserve umlaut while stripping accent, then use the engine's canonical
    # jqxy-v spelling. A plain NFD strip would incorrectly turn lü into lu.
    value = value.lower().replace('u:', 'v')
    out = ''
    for char in unicodedata.normalize('NFD', value):
        if char == '\u0308' and out.endswith('u'):
            out = out[:-1] + 'v'
        elif not unicodedata.combining(char):
            out += char
    if len(out) > 1 and out[0] in 'jqxy' and out[1] == 'u':
        out = out[0] + 'v' + out[2:]
    return out


def hanzi(word: str) -> bool:
    return 1 <= len(word) <= 15 and all(c == '〇' or '\u3400' <= c <= '\u9fff' for c in word)


def valid_syllables() -> set[str]:
    source = (ROOT / 'PinyinEngine.cpp').read_text(encoding='utf-8-sig')
    table = source.split('static const FinEntry FIN_TABLE[] = {', 1)[1].split('};', 1)[0]
    return {normalize(ini + fin) for ini, finals in re.findall(r'\{"([a-z]*)",\s*"([a-z ]+)"\}', table)
            for fin in finals.split() if ini + fin != 'ruang'}


def verify_sources() -> tuple[dict, dict[str, Path]]:
    manifest = json.loads(MANIFEST.read_text(encoding='utf-8-sig'))
    files = {}
    for source in manifest['sources']:
        if source['license'] != 'MIT' or not re.fullmatch('[a-f0-9]{40}', source['commit']):
            raise ValueError('unpinned or unreviewed source')
        for item in source['files']:
            path = ROOT / item['path']
            data = path.read_bytes()
            if len(data) != item['bytes'] or digest(data) != item['sha256']:
                raise ValueError(f'source hash/size mismatch: {item["path"]}')
            files[source['repo'] + '/' + item['role']] = path
    return manifest, files


def build(output: Path) -> dict:
    manifest, sources = verify_sources()
    allowed = valid_syllables()
    skipped = Counter()
    char_py: dict[str, tuple[str, ...]] = {}
    for line in sources['mozillazg/pinyin-data/data'].read_text(encoding='utf-8-sig').splitlines():
        match = re.match(r'U\+([0-9A-F]+):\s*([^#]+)', line)
        if not match:
            continue
        char = chr(int(match[1], 16))
        if not hanzi(char):
            continue
        readings = tuple(dict.fromkeys(normalize(v.strip()) for v in match[2].split(',') if normalize(v.strip()) in allowed))
        if readings:
            char_py[char] = readings
    phrases: dict[str, tuple[str, ...]] = {}
    phrase_source_count = 0
    for line in sources['mozillazg/phrase-pinyin-data/data'].read_text(encoding='utf-8-sig').splitlines():
        if line.startswith('#') or ':' not in line:
            continue
        word, py = line.split(':', 1)
        word = unicodedata.normalize('NFC', word.strip())
        syllables = tuple(normalize(s) for s in py.split())
        if not hanzi(word) or len(word) != len(syllables) or not all(s in allowed for s in syllables):
            skipped['phrase_unrepresentable_or_invalid'] += 1
            continue
        phrases[word] = syllables
        phrase_source_count += 1
    frequencies: Counter[str] = Counter()
    compound_char_counts: Counter[str] = Counter()
    raw_single_pos: dict[str, tuple[int, str]] = {}
    for line in sources['fxsjy/jieba/data'].read_text(encoding='utf-8-sig').splitlines():
        fields = line.split()
        if len(fields) < 2:
            continue
        word = unicodedata.normalize('NFC', fields[0])
        if not hanzi(word):
            skipped['jieba_unrepresentable_or_nonhanzi'] += 1
            continue
        freq = int(fields[1])
        pos = fields[2] if len(fields) > 2 else ''
        if len(word) >= 2:
            for ch in word:
                compound_char_counts[ch] += 1
        elif word not in raw_single_pos or freq > raw_single_pos[word][0]:
            raw_single_pos[word] = (freq, pos)
        frequencies[word] = max(frequencies[word], freq)
    # Damp jieba 'zg' 1-char mojibake/OCR artifacts that never appear in real multi-char compounds
    # (e.g. 紝/銆/殑/鐨/鏄/槸/哊/繖/籗), while preserving real single chars like 啊/您/仍/哦.
    for ch, (freq, pos) in raw_single_pos.items():
        if pos == 'zg' and compound_char_counts[ch] < 2:
            frequencies[ch] = max(1, freq // 50)
    # Explicit self-authored entries override a phrase's reading, not every
    # possible homograph. Upstream polyphonic alternatives remain as word rows.
    domain: dict[str, tuple[tuple[str, ...], int, str]] = {}
    for line in DOMAIN.read_text(encoding='utf-8-sig').splitlines():
        if not line.strip() or line.startswith('#'):
            continue
        word, py, freq, category = line.split('\t')
        syllables = tuple(normalize(s) for s in py.split())
        if not hanzi(word) or len(syllables) != len(word) or not all(s in allowed for s in syllables):
            raise ValueError(f'invalid authored entry: {word!r} {syllables}')
        domain[word] = (syllables, int(freq), category)

    # Longest phrase matching preserves contextual readings for words absent
    # from the phrase table; character defaults are only the final fallback.
    def spell(word: str) -> tuple[str, ...] | None:
        if word in domain:
            return domain[word][0]
        if word in phrases:
            return phrases[word]
        out = []
        pos = 0
        while pos < len(word):
            found = False
            for length in range(min(15, len(word) - pos), 1, -1):
                chunk = word[pos:pos + length]
                if chunk in phrases or chunk in domain:
                    out.extend(domain[chunk][0] if chunk in domain else phrases[chunk])
                    pos += length
                    found = True
                    break
            if not found:
                readings = char_py.get(word[pos])
                if not readings:
                    return None
                out.append(readings[0]); pos += 1
        return tuple(out)

    # Key is (canonical pinyin tuple, word). Frequency counts remain independent
    # of how many data sources happened to contain the same word.
    records: dict[tuple[tuple[str, ...], str], tuple[int, int]] = {}
    inferred_readings = 0
    char_frequencies: Counter[tuple[str, str]] = Counter()
    for word, freq in frequencies.items():
        reading = spell(word)
        if reading is None:
            skipped['jieba_no_reading'] += 1
            continue
        if word not in phrases and word not in domain:
            inferred_readings += 1
        if len(word) >= 2:
            records[(reading, word)] = (max(2, freq), 0)
        for char, syl in zip(word, reading):
            char_frequencies[(syl, char)] += freq if len(word) == 1 else max(1, int(math.sqrt(freq)))
    # Rare phrase readings retain a small floor and cannot flood the core's
    # top candidates merely by coming from a much larger table.
    for word, reading in phrases.items():
        if len(word) < 2:
            continue
        key = (reading, word)
        records.setdefault(key, (2, 1))
    for word, (reading, freq, category) in domain.items():
        records[(reading, word)] = (freq, 2)
        for char, syl in zip(word, reading):
            char_frequencies[(syl, char)] += max(1, int(math.sqrt(freq)))
    # Keep every valid single-character reading, with each alternate weighted
    # by evidence for that pronunciation, not the entire homograph frequency.
    for char, readings in char_py.items():
        base = max((char_frequencies[(syl, char)] for syl in readings), default=1)
        for index, syl in enumerate(readings):
            if not char_frequencies[(syl, char)]:
                char_frequencies[(syl, char)] = max(1, int(base * (0.12 if index else 0.6)))
    syllables = sorted({s for py, word in records for s in py} | {s for s, c in char_frequencies})
    ids = {s: i for i, s in enumerate(syllables)}
    sorted_rows = sorted(((py, word, freq, source) for (py, word), (freq, source) in records.items()),
                         key=lambda r: (' '.join(r[0]), -r[2], r[1], r[3]))

    def leb(value: int) -> bytes:
        out = bytearray()
        while value >= 128:
            out.append((value & 127) | 128); value >>= 7
        out.append(value); return bytes(out)

    def encode(row: tuple, same: bool) -> bytes:
        py, word, freq, source = row
        return bytes(((len(word) << 4) | source, 0 if same else len(py))) + (
            b'' if same else struct.pack('<' + 'H' * len(py), *(ids[s] for s in py))) + word.encode('utf-16le') + leb(freq)

    words = bytearray(); sample_points = []; previous = None; groups = defaultdict(list)
    for index, row in enumerate(sorted_rows):
        py = row[0]
        same = py == previous
        if not same and (not sample_points or index - sample_points[-1][0] >= 64):
            sample_points.append((index, len(words)))
        words.extend(encode(row, same)); previous = py
        groups[py].append(row)
    hot_groups = sorted(groups, key=lambda p: (-max(r[2] for r in groups[p]), ' '.join(p)))[:512]
    hot = bytearray()
    for py in hot_groups:
        for index, row in enumerate(groups[py][:32]):
            hot.extend(encode(row, index > 0))
    syl_blob = b''.join(bytes((len(s),)) + s.encode('ascii') for s in syllables)
    char_rows = sorted(((ids[syl], ord(char), min(2_000_000_000, freq)) for (syl, char), freq in char_frequencies.items()),
                       key=lambda r: (r[0], -r[2], r[1]))
    char_blob = b''.join(struct.pack('<HHI', *row) for row in char_rows)
    sample_blob = b''.join(struct.pack('<II', *row) for row in sample_points)
    # No fabricated word-word statistics: sentence prior is separately built
    # from the declared bootstrap corpus by tools/build-language-model.py.
    offset_syl = 96; offset_words = offset_syl + len(syl_blob)
    offset_samples = offset_words + len(words); offset_chars = offset_samples + len(sample_blob)
    offset_big = offset_chars + len(char_blob); offset_hot = offset_big
    total = offset_hot + len(hot)
    header = b'MMFLEXG\0' + struct.pack('<6I7QII', len(sorted_rows), len(char_rows), 0, len(syllables),
                                        len(hot_groups), len(sample_points), offset_words, offset_samples,
                                        offset_chars, offset_big, offset_hot, offset_syl, total, 2, 0)
    assert len(header) == 96
    binary = bytearray(header + syl_blob + words + sample_blob + char_blob + hot)
    crc = zlib.crc32(binary) & 0xffffffff; struct.pack_into('<I', binary, 92, crc)
    references = [f'# version=2 rows={len(sorted_rows)} crc32={crc:08X}', f'# build={VERSION}']
    references.append('# source-manifest-sha256 ' + digest(MANIFEST.read_bytes()))
    for source in manifest['sources']:
        references.append(f'# SOURCE {source["repo"]} commit {source["commit"]} license MIT')
        for item in source['files']:
            references.append(f'# FILE {item["path"]} sha256 {item["sha256"]} url {item["url"]}')
        license_text = sources[source['repo'] + '/license'].read_text(encoding='utf-8-sig')
        references.extend('# ' + line for line in license_text.splitlines())
    references.append('# AUTHORED DOMAIN data/lexicon/domain.tsv CC0-1.0')
    references.append('# authored-domain-sha256 ' + digest(DOMAIN.read_bytes()) + ' CC0-1.0')
    references.append('# Source layers: 0=jieba core, 1=phrase-pinyin long-tail, 2=authored domain; inferred readings are reported.')
    for sample in range(min(10000, len(sorted_rows))):
        index = sample * (len(sorted_rows) - 1) // (min(10000, len(sorted_rows)) - 1)
        py, word, freq, source = sorted_rows[index]
        references.append(f'{index}\t{" ".join(py)}\t{word}\t{freq}')
    reference = ('\n'.join(references) + '\n').encode('utf-8')
    output.mkdir(parents=True, exist_ok=True)
    (output / 'tip_lex.dat').write_bytes(binary)
    (output / 'tip_lex_ref10k.tsv').write_bytes(reference)
    report = {'schema': 1, 'version': VERSION, 'binary_format': 2, 'word_count': len(sorted_rows),
              'unique_hanzi_words': len({row[1] for row in sorted_rows}),
              'character_readings': len(char_rows), 'syllables': len(syllables), 'reference_rows': min(10000, len(sorted_rows)),
              'layers': {('core' if i == 0 else 'long_tail' if i == 1 else 'authored_domain'): sum(1 for r in sorted_rows if r[3] == i) for i in range(3)},
              'accepted_upstream_phrase_rows': phrase_source_count, 'jieba_readings_inferred': inferred_readings,
              'skipped': dict(skipped), 'source_manifest_sha256': digest(MANIFEST.read_bytes()),
              'authored_domain_sha256': digest(DOMAIN.read_bytes()), 'engine_syllable_source_sha256': digest((ROOT / 'PinyinEngine.cpp').read_bytes()),
              'files': {'tip_lex.dat': {'sha256': digest(binary), 'bytes': len(binary)},
                        'tip_lex_ref10k.tsv': {'sha256': digest(reference), 'bytes': len(reference)}},
              'limitations': ['BMP Hanzi only, no non-BMP or mixed Latin phrases in binary v2',
                              'Fallback readings and upstream polyphone annotations are not all manually validated',
                              'Rare traditional and specialist entries are included at low frequency, not claimed as common vocabulary',
                              'No network hotword ingestion and no user input read; independent evaluation required']}
    (output / 'build-report.json').write_text(json.dumps(report, ensure_ascii=False, indent=2) + '\n', encoding='utf-8')
    return report


if __name__ == '__main__':
    parser = argparse.ArgumentParser(__doc__)
    parser.add_argument('--output', type=Path, default=ROOT / 'artifacts/lexicon-next')
    args = parser.parse_args()
    print(json.dumps(build(args.output), ensure_ascii=False, indent=2))
