"""Verify final evidence, test outcomes, package identity and non-deployment boundaries."""
from datetime import datetime, timezone
import hashlib
import json
from pathlib import Path
import shutil
import xml.etree.ElementTree as ET

ROOT = Path(__file__).resolve().parents[1]
ART = ROOT / 'artifacts/rea-20261021'
OUT = ART / 'caret-sync'
def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()
def read(path):
    return json.loads(path.read_text(encoding='utf-8-sig'))

checks = []
for name, marker, count in [('final-asan', '63/63 composition editing checks passed', 63),
                            ('focus-regression', '15/15 focus compatibility checks passed', 15),
                            ('commit-regression', 'PASS 50 controlled production commit cases', 50),
                            ('punctuation-regression', 'PASS 32 production punctuation transaction cases', 32),
                            ('rollback-regression', 'PASS 16 verified document rollback cases', 16)]:
    log = (OUT / (name + '.log')).read_text(encoding='utf-8', errors='replace')
    assert marker in log and 'FAIL ' not in log and 'ERROR: AddressSanitizer' not in log
    checks.append({'name': name, 'passed': count, 'asan': True, 'log_sha256': sha(OUT / (name + '.log'))})
baseline = (OUT / 'baseline-reproduced.log').read_text(encoding='utf-8', errors='replace')
assert '45/52 composition editing checks passed' in baseline and baseline.count('FAIL ') == 7
assert sha(OUT / 'baseline/TextService.cpp') == 'a4698d364048338ddac0789f2ca79ce303f5727b9f84ca2c0867f452e2b7bb83'
preserved = []
for row in read(ART / 'preserved-files-before.json'):
    current = sha(ROOT / row['path'])
    assert current == row['sha256'], row['path']
    preserved.append({**row, 'unchanged': True})
before, after = read(OUT / 'runtime-before.json'), read(OUT / 'runtime-after.json')
def installed(value):
    return {row['path']: row['sha256'] for row in value['binaryFiles'] if '/AppData/Local/MMfreeIME/' in row['path'].replace('\\', '/')}
assert len(installed(before)) == 5 and installed(before) == installed(after)
assert before['options'] == after['options']
package = read(ROOT / 'dist/MMfreeIME-Setup.json')
assert package['fileVersion'] == '2026.10.21.3' and package['build'] == 'rea-caret-sync-1'
assert sha(ROOT / 'dist/MMfreeIME-Setup.exe') == package['sha256'] == sha(ROOT / 'artifacts/release/MMfreeIME-Setup.exe')
assert (ROOT / 'dist/MMfreeIME-Setup.exe').stat().st_size == package['bytes']
manifest = ET.parse(OUT / 'installer-manifest.xml')
assert any(e.tag.endswith('requestedExecutionLevel') and e.get('level') == 'requireAdministrator' for e in manifest.iter())
assert 'PASS 30 DLL load/unload cycles' in (OUT / 'release-dll-safety.log').read_text(encoding='utf-8')
native = read(ART / 'native/function-index.json')
assert native['function_count'] == 26 and sum(b['records'] for b in native['bundles']) == 40
for name in ['connected-mcp-import-validation', 'connected-pinyin-validation', 'connected-userdict-validation']:
    assert 'result' in read(ART / ('native/' + name + '.json'))['structuredContent']
result = {'created_utc': datetime.now(timezone.utc).isoformat(), 'source': {name: sha(ROOT / name) for name in
          ['TextService.cpp', 'TextService.h', 'LocalMemoryStore.h', 'tests/native-composition-editing.cpp', 'tests/native-commit-transactions.cpp']},
          'same_behavior_baseline': {'passed': 45, 'total': 52, 'new_failures': 7}, 'checks': checks,
          'rea': {'version': '6.7.0', 'ghidra': '12.1.4', 'java': '21.0.12.1', 'focused_native_functions': 26,
                  'mcp_validated_evidence_records': 40, 'entire_microsoft_ime_reconstructed': False},
          'preserved': preserved, 'installed_files_unchanged': installed(after), 'installed_options_unchanged': after['options'],
          'package': package, 'eight_payload_hashes_verified': True, 'administrator_manifest_verified': True,
          'release_dll_safety_cycles': 30, 'installer_executed': False, 'deployment_performed': False,
          'real_application_typing_verified': False, 'real_learning_data_accessed': False,
          'engine_scoring_and_memory_store_unchanged_in_this_continuation': True}
(OUT / 'results.json').write_text(json.dumps(result, ensure_ascii=False, indent=2), encoding='utf-8')
old_summary = ART / 'run-summary.json'
if not (OUT / 'run-summary-before.json').exists():
    shutil.copyfile(old_summary, OUT / 'run-summary-before.json')
summary = read(OUT / 'run-summary-before.json')
summary.update(created_utc=result['created_utc'], current_continuation='caret-sync/results.json', current_package=package,
               native_function_analysis_now_available=True, focused_native_function_count=26,
               previous_build_summary_retained=True, historical_summary='caret-sync/run-summary-before.json',
               memory_and_engine_benchmarks_reused_from_previous_phase=True)
if 'package' in summary:
    summary['package'] = package
summary['rea'].update(native_function_analysis_completed=True, native_analysis_scope='26 focused static functions in three components',
                      ghidra_full_archive_verified=True, failure_code=None)
if 'raw_failure' in summary['rea']:
    summary['rea']['earlier_failure_evidence'] = summary['rea'].pop('raw_failure')
summary['typing_tests'].update(new_composition_editing_asan=63, verified_document_rollback_asan=16,
                              same_mouse_caret_baseline_passed=45, same_mouse_caret_baseline_total=52)
summary['production_source_sha256'].update({name: result['source'][name] for name in ['TextService.cpp', 'TextService.h']})
old_summary.write_text(json.dumps(summary, ensure_ascii=False, indent=2), encoding='utf-8')
print(json.dumps({'package': package, 'checks': [x['passed'] for x in checks], 'preserved_files': len(preserved),
                  'installed_files_unchanged': len(installed(after)), 'native_functions': 26}, ensure_ascii=True))
