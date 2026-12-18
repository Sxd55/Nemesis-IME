"""Verify this scoped fix, preserving the earlier .4 release/deployment evidence."""
from pathlib import Path
from datetime import datetime, timezone
import argparse, ctypes, hashlib, json, shutil, xml.etree.ElementTree as ET

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / 'artifacts/candidate-arrows-20261021'

def load(path):
    return json.loads(path.read_text('utf-8-sig'))

def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()

def rows(path):
    return [json.loads(line) for line in path.read_text('utf-8-sig').splitlines()]

parser = argparse.ArgumentParser(__doc__)
parser.add_argument('--deployed', action='store_true')
args = parser.parse_args()
checks = []
logs = [
    ('navigation-after.log', '22/22 candidate navigation checks passed', OUT),
    ('native-composition-editing-asan.log', '63/63 composition editing checks passed', OUT),
    ('native-commit-transactions-asan.log', 'PASS 50 controlled production commit cases', OUT),
    ('native-focus-compat-asan.log', '15/15 focus compatibility checks passed', OUT),
    ('native-smart-punctuation-asan.log', 'PASS 32 production punctuation transaction cases', OUT),
    ('native-automatic-learning-rollback-asan.log', 'PASS 16 verified document rollback cases', OUT),
    ('native-background-memory-asan.log', 'PASS 6 background TIP memory cases', OUT),
    ('native-windows-typing-integration-asan.log', 'PASS 17 Windows-to-TSF integration checks', OUT),
    ('windows-engine-asan.log', 'PASS 170 Windows backend checks', ROOT/'artifacts/windows-experience-20261021'),
]
for name, marker, folder in logs:
    path = folder/name
    text = path.read_text('utf-8', errors='replace')
    assert marker in text and 'FAIL ' not in text and 'ERROR: AddressSanitizer' not in text, name
    checks.append({'log': str(path.relative_to(ROOT)), 'result': marker, 'asan': True, 'sha256': sha(path)})
assert '11/22 candidate navigation checks passed' in (OUT/'navigation-before.log').read_text('utf-8')
assert 'PASS 30 DLL load/unload cycles' in (OUT/'release-dll-safety.log').read_text('utf-8')
quality = load(OUT/'quality/quality-results.json')
assert not quality['same_input_candidate_variation'] and not quality['new_input_conversion_errors']
assert quality['new_engine_sha256'] == sha(ROOT/'artifacts/windows-engine-20261021/windows-engine.exe')
previous = rows(ROOT/'artifacts/windows-engine-20261021/adapter-final-run-1.jsonl')
assert len(previous) == 660
for repeat in range(1, 4):
    current = rows(OUT/f'quality/adapter-final-run-{repeat}.jsonl')
    assert len(current) == 660
    for a, b in zip(previous, current):
        for key in ('input', 'status', 'system_count', 'unaligned', 'candidates'):
            assert a[key] == b[key], (repeat, a['input'], key)
before_trace = rows(ROOT/'artifacts/windows-experience-20261021/editing-before.jsonl')
after_trace = rows(ROOT/'artifacts/windows-experience-20261021/editing-after.jsonl')
assert len(before_trace) == len(after_trace) == 327
assert all(a['input'] == b['input'] and a['candidates'] == b['candidates'] for a, b in zip(before_trace, after_trace))
assert sum(bool(r.get('cache_hit')) for r in after_trace) > 0
visuals = load(ROOT/'artifacts/windows-engine-20261021/runtime-after.json')['visuals']
assert len(visuals) == 28
for name, value in visuals.items():
    assert sha(ROOT/name) == value, name
manifest = load(ROOT/'dist/MMfreeIME-Setup.json')
assert manifest['fileVersion'] == '2026.10.22.1' and manifest['build'] == 'candidate-arrow-fix-1'
assert manifest['sha256'] == sha(ROOT/'dist/MMfreeIME-Setup.exe') == sha(ROOT/'artifacts/release/MMfreeIME-Setup.exe')
installer = load(OUT/'installer-validation.json')
assert installer['package_sha256'] == manifest['sha256'] and len(installer['files']) == 8
assert installer['base_lexicon_unchanged'] and installer['reference_rows_unchanged_license_comments_added']
assert any(e.tag.endswith('requestedExecutionLevel') and e.get('level') == 'requireAdministrator'
           for e in ET.parse(OUT/'installer-manifest.xml').iter())
build = (ROOT/'build_ui_release.bat').read_text('utf-8')
assert 'WindowsPinyin.cpp' in build and 'PinyinEngine.cpp' not in build and 'Lexicon.cpp' not in build
# Read the license as a PE data resource; do not execute or register the DLL.
kernel = ctypes.WinDLL('kernel32', use_last_error=True)
kernel.LoadLibraryExW.argtypes = [ctypes.c_wchar_p, ctypes.c_void_p, ctypes.c_uint]
kernel.LoadLibraryExW.restype = ctypes.c_void_p
kernel.FindResourceW.argtypes = [ctypes.c_void_p, ctypes.c_wchar_p, ctypes.c_void_p]
kernel.FindResourceW.restype = ctypes.c_void_p
kernel.SizeofResource.argtypes = [ctypes.c_void_p, ctypes.c_void_p]
kernel.SizeofResource.restype = ctypes.c_uint
kernel.LoadResource.argtypes = [ctypes.c_void_p, ctypes.c_void_p]
kernel.LoadResource.restype = ctypes.c_void_p
kernel.LockResource.argtypes = [ctypes.c_void_p]
kernel.LockResource.restype = ctypes.c_void_p
kernel.FreeLibrary.argtypes = [ctypes.c_void_p]
module = kernel.LoadLibraryExW(str(ROOT/'artifacts/release/tip_x64.dll'), None, 0x22)
assert module
try:
    resource = kernel.FindResourceW(module, 'WINDOWS_READING_LICENSE', ctypes.c_void_p(10))
    assert resource
    data = ctypes.string_at(kernel.LockResource(kernel.LoadResource(module, resource)), kernel.SizeofResource(module, resource))
    assert data == (ROOT/'data/lexicon/sources/mozillazg__pinyin-data__LICENSE').read_bytes()
finally:
    kernel.FreeLibrary(module)
sources = [
    'TextService.cpp', 'TextService.h', 'WindowsPinyin.cpp', 'WindowsPinyin.h', 'PersonalMemory.h',
    'WindowsReadingData.inc', 'LocalMemoryStore.h', 'build-version.h', 'build_ui_release.bat',
    'tests/native-candidate-navigation.cpp', 'tests/native-composition-editing.cpp',
    'tests/native-commit-transactions.cpp', 'tests/commit-isolated-ipc.h', 'tests/native-windows-engine.cpp',
    'tools/run-windows-engine.cpp', 'tools/prepare-windows-tsf-tests.py',
    'tools/run-candidate-arrow-regressions.ps1', 'tools/deploy-windows-preview.ps1',
    'tools/verify-candidate-arrow-release.py',
]
snapshot = OUT/'release-source'
hashes = {}
for name in sources:
    target = snapshot/name
    target.parent.mkdir(parents=True, exist_ok=True)
    if target.exists():
        assert target.read_bytes() == (ROOT/name).read_bytes(), 'Frozen source changed: '+name
    else:
        shutil.copy2(ROOT/name, target)
    hashes[name] = sha(target)
(snapshot/'source-manifest.json').write_text(json.dumps(hashes, indent=2)+'\n', encoding='utf-8')
record = {
    'created_utc': datetime.now(timezone.utc).isoformat(), 'package': manifest, 'tests': checks,
    'navigation_before': '11/22', 'navigation_after': '22/22', 'release_dll_load_unload_cycles': 30,
    'quality_candidates_and_boundaries_identical_to_previous_release': 1980,
    'synthetic_editing_candidates_identical': 327,
    'cache_trace': load(ROOT/'artifacts/windows-experience-20261021/editing-after-results.json'),
    'approved_visual_source_hashes_unchanged': len(visuals), 'payload_files_verified': 8,
    'administrator_manifest_verified': True, 'reading_license_resource_verified': True,
    'source_snapshot': 'release-source/source-manifest.json', 'deployment_performed': args.deployed,
    'installer_executed': False, 'direct_real_learning_table_accessed': False,
    'real_application_typing_verified': False, 'full_microsoft_ime_parity_verified': False,
    'cache_reuse_window_seconds': 2, 'cache_expiry_pruned_lazily': True,
}
if args.deployed:
    deployment = load(OUT/'deployment.json')
    assert deployment['completed'] and deployment['fileVersion'] == manifest['fileVersion']
    assert deployment['configHashBefore'] == deployment['configHashAfter']
    installed = Path(r'C:\Users\24122\AppData\Local\MMfreeIME')
    for item in installer['files']:
        assert sha(installed/item['name']) == item['sha256'], item['name']
    runtime = load(OUT/'runtime-after.json')
    assert runtime['options'] == deployment['optionsAfter'] == deployment['optionsBefore']
    helpers = [p for p in runtime['processes'] if p['pid'] == deployment['newHelperPid']]
    assert len(helpers) == 1 and helpers[0]['path'] == str(installed/'MMfreeWebUI.exe')
    record['installed_files_verified'] = 8
    record['configuration_hash_unchanged'] = deployment['configHashAfter']
    record['installed_options'] = runtime['options']
    record['backup'] = deployment['backup']
    record['restarted_helper_pid'] = deployment['newHelperPid']
    record['old_open_clients_may_retain_previous_dll'] = True
path = OUT/('results.json' if args.deployed else 'release-checks.json')
path.write_text(json.dumps(record, ensure_ascii=False, indent=2)+'\n', encoding='utf-8')
print('PASS '+manifest['fileVersion']+'; 391 controlled checks; 1980 unchanged candidate lists; 8 payload files; 28 unchanged visual sources; deployed='+str(args.deployed))
