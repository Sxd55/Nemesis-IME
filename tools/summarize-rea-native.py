"""Index retained REA observations and auxiliary public symbols, without reanalysis."""
from datetime import datetime, timezone
import hashlib
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1] / 'artifacts/rea-20261021'
bundles = ['pinyin-evidence-bundle.json', 'userdict-evidence-bundle.json', 'ime-final-evidence-bundle.json']
symbols = {name: json.loads((ROOT / f'symbols/{name}.json').read_text(encoding='utf-8'))
           for name in ['ChsPinyinDS', 'ChxUserDictDS', 'ChsIME']}
observations, bundle_records = [], []
for name in bundles:
    path = ROOT / 'native' / name
    data = path.read_bytes()
    bundle = json.loads(data)
    bundle_records.append({'file': name, 'sha256': hashlib.sha256(data).hexdigest(),
                           'bytes': len(data), 'records': len(bundle['records'])})
    for evidence in bundle['records']:
        if evidence['operation'] != 'analyze_function':
            continue
        result = evidence['normalized_result']
        target = evidence['subject']
        base = 0x140000000 if target['name'] == 'ChsIME.exe' else 0x180000000
        address = result['procedure']['address']
        rva = hex(int(address, 16) - base)
        symbol_record = symbols[Path(target['name']).stem]
        assert symbol_record['target_sha256'] == target['digest']['sha256']
        aliases = [row['name'] for row in symbol_record['symbols'] if row['rva'] == rva]
        assert aliases, f'Missing public RVA alias: {target["name"]} {rva}'
        observations.append({'component': target['name'], 'target_sha256': target['digest']['sha256'],
                             'address': address, 'rva': rva, 'ghidra_name': result['procedure']['name'],
                             'public_pdb_aliases': aliases, 'public_pdb_alias_count': len(aliases),
                             'pdb_guid_and_dbi_age_match': symbol_record['guid_and_dbi_age_match'],
                             'pdb_info_age_differs': not symbol_record['pdb_identity_matches'],
                             'evidence_id': evidence['evidence_id'], 'bundle': name,
                             'pseudocode_code_units': len(result['pseudocode']),
                             'body': result['procedure']['body'],
                             'direct_callees': [{'address': row['address'], 'name': row['name']} for row in result['callees']],
                             'relationship_coverage': evidence['relationship_coverage']})
assert len(observations) == 26
assert len({row['evidence_id'] for row in observations}) == 26
targets = []
for name, record in symbols.items():
    path = Path(record['target'])
    assert hashlib.sha256(path.read_bytes()).hexdigest() == record['target_sha256']
    targets.append({'component': path.name, 'path': str(path), 'sha256': record['target_sha256'],
                    'pdb_sha256': record['pdb_sha256'], 'pdb_guid': record['guid'],
                    'pe_age': record['age'], 'pdb_dbi_age': record['pdb_dbi_age'],
                    'pdb_info_age': record['pdb_info_age'], 'public_symbols': len(record['symbols'])})
result = {'created_utc': datetime.now(timezone.utc).isoformat(), 'rea_version': '6.7.0',
          'ghidra_version': '12.1.4', 'functions': observations, 'function_count': len(observations),
          'targets': targets, 'bundles': bundle_records, 'native_targets_executed': False,
          'pdb_loaded_into_ghidra': False,
          'symbol_boundary': 'RVA aliases are auxiliary Microsoft public PDB observations; Ghidra retains its own FUN names. Info ages differ from PE; GUID and DBI ages match. Folded aliases are preserved.',
          'scope': 'Focused static function observations; not a complete reconstruction or observed runtime call chain.'}
(ROOT / 'native/function-index.json').write_text(json.dumps(result, ensure_ascii=False, indent=2), encoding='utf-8')
print(json.dumps({'functions': len(observations), 'targets': len(targets), 'bundle_records': sum(b['records'] for b in bundle_records)}))
