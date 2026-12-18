"""Verify the eight-file installer payload without running or extracting it."""
from pathlib import Path
import argparse
import hashlib
import json
import struct

ROOT = Path(__file__).resolve().parents[1]
NAMES = ['tip_x64.dll', 'MMfreeSetup.exe', 'MMfreeWebUI.exe', 'cand_web.html',
         'tip_lex.dat', 'tip_lex_ref10k.tsv', 'tip_enable.exe', 'setup.ps1']

def digest(data):
    return hashlib.sha256(data).hexdigest()

def records(data):
    return [line for line in data.decode('utf-8-sig').splitlines() if line and not line.startswith('#')]

def main():
    parser = argparse.ArgumentParser(__doc__)
    parser.add_argument('--release', type=Path, default=ROOT/'artifacts/release')
    parser.add_argument('--report', type=Path, default=ROOT/'artifacts/release-final-validation.json')
    args = parser.parse_args()
    package = args.release/'MMfreeIME-Setup.exe'
    data = package.read_bytes()
    assert data[:2] == b'MZ' and data[-72:-64] == b'MMFREE01', 'Invalid installer structure'
    lengths = struct.unpack('<8Q', data[-64:])
    offset = len(data)-72-sum(lengths)
    assert offset > 0 and all(lengths), 'Invalid payload lengths'
    items = []
    for name, length in zip(NAMES, lengths):
        item = data[offset:offset+length]
        assert item == (args.release/name).read_bytes(), f'Embedded file differs: {name}'
        items.append({'name': name, 'bytes': length, 'sha256': digest(item)})
        offset += length
    assert offset == len(data)-72
    for name in ['cand_web.html', 'tip_lex.dat', 'tip_lex_ref10k.tsv', 'setup.ps1']:
        assert (ROOT/name).read_bytes() == (args.release/name).read_bytes(), f'Stale release file: {name}'
    baseline = ROOT/'artifacts/lexicon-baseline'
    assert (ROOT/'tip_lex.dat').read_bytes() == (baseline/'tip_lex.dat').read_bytes(), 'Unapproved lexicon promotion'
    assert records((ROOT/'tip_lex_ref10k.tsv').read_bytes()) == records((baseline/'tip_lex_ref10k.tsv').read_bytes()), 'Reference records changed'
    manifest = json.loads((args.release/'MMfreeIME-Setup.json').read_text('utf-8-sig'))
    assert manifest['sha256'] == digest(data) and manifest['bytes'] == len(data), 'Manifest mismatch'
    report = {'schema': 1, 'version': manifest['version'], 'package_sha256': digest(data),
              'bytes': len(data), 'files': items, 'base_lexicon_unchanged': True,
              'reference_rows_unchanged_license_comments_added': True,
              'installer_executed': False, 'real_user_data_accessed': False}
    args.report.parent.mkdir(parents=True, exist_ok=True)
    args.report.write_text(json.dumps(report, indent=2)+'\n', encoding='utf-8')
    print('PASS eight payload files, source/release equality, baseline word data and manifest hashes')

if __name__ == '__main__':
    main()
