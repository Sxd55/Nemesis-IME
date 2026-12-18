"""Verify this release's source, controlled tests, package and optional deployment."""
from pathlib import Path
from datetime import datetime,timezone
import argparse,ctypes,hashlib,json,shutil,xml.etree.ElementTree as ET
ROOT=Path(__file__).resolve().parents[1];OUT=ROOT/'artifacts/candidate-accuracy-20261022'
def load(p):return json.loads(p.read_text('utf-8-sig'))
def sha(p):return hashlib.sha256(p.read_bytes()).hexdigest()
args=argparse.ArgumentParser(__doc__);args.add_argument('--deployed',action='store_true');args=args.parse_args()
expected=[('native-paired-backspace','45/45 paired Backspace checks passed',45),
 ('native-candidate-navigation','22/22 candidate navigation checks passed',22),
 ('native-composition-editing','63/63 composition editing checks passed',63),
 ('native-commit-transactions','PASS 50 controlled production commit cases',50),
 ('native-focus-compat','15/15 focus compatibility checks passed',15),
 ('native-smart-punctuation','PASS 32 production punctuation transaction cases',32),
 ('native-automatic-learning-rollback','PASS 16 verified document rollback cases',16),
 ('native-background-memory','PASS 6 background TIP memory cases',6),
 ('native-windows-typing-integration','PASS 17 Windows-to-TSF integration checks',17),
 ('native-windows-desktop-integration','PASS 14 native desktop TSF integration checks',14)]
tests=[]
for name,marker,count in expected:
    p=OUT/(name+'-asan.log');text=p.read_text('utf-8',errors='replace')
    assert marker in text and 'FAIL ' not in text and 'ERROR: AddressSanitizer' not in text,name
    tests.append(dict(name=name,checks=count,asan=True,sha256=sha(p)))
assert sum(x['checks'] for x in tests)==280
backend=(OUT/'desktop-and-payload-asan.log').read_text('utf-8',errors='replace')
assert 'PASS 26 native candidate payload checks' in backend and 'PASS 175 Windows backend checks' in backend
assert backend.count('PASS 121 native/public lifecycle checks over 30 owners')==2
assert 'FAIL ' not in backend and 'ERROR: AddressSanitizer' not in backend
memory=json.loads(next(line.removeprefix('MEMORY_RANK ') for line in backend.splitlines() if line.startswith('MEMORY_RANK ')))
assert memory['before']==memory['undo']==memory['forget']==15 and memory['explicit_choice']==memory['peer_survives_own_undo']==1
assert 'ERROR: AddressSanitizer' in (OUT/'native-desktop-integration-before-factory-fix.log').read_text('utf-8')
assert 'PASS 30 DLL load/unload cycles' in (OUT/'release-dll-safety.log').read_text('utf-8')
before=load(OUT/'source-before/source-manifest.json')
for name,value in before.items():assert sha(OUT/'source-before'/name)==value,name
for name in ['PersonalMemory.h','LocalMemoryStore.h','TextService.cpp','TextService.h','ime-punctuation.h','tests/native-windows-engine.cpp','tests/native-paired-backspace.cpp']:
    assert sha(ROOT/name)==before[name],name
visuals=load(ROOT/'artifacts/windows-engine-20261021/runtime-after.json')['visuals'];assert len(visuals)==28
for name,value in visuals.items():assert sha(ROOT/name)==value,name
quality=load(OUT/'quality/results.json');prefix=load(OUT/'typing-prefix-results.json')
assert quality['before_engine_sha256']==sha(OUT/'before-windows-engine.exe')
assert quality['after_engine_sha256']==sha(ROOT/'artifacts/windows-engine-20261021/windows-engine.exe')
assert quality['metrics']['v1']['before']['top1']==441 and quality['metrics']['v1']['after']['top1']==443
assert quality['metrics']['v2_novel148']['before']['top1']==quality['metrics']['v2_novel148']['after']['top1']==134
assert quality['desktop_queries']==1980 and not quality['regressions'] and not quality['lost_targets'] and not quality['candidate_or_boundary_variation']
assert prefix['queries']==266 and prefix['errors']==0 and not prefix['new_empty_candidate_regressions'] and prefix['consumption_invariants_passed']
manifest=load(ROOT/'dist/MMfreeIME-Setup.json');validation=load(OUT/'installer-validation.json')
assert manifest['fileVersion']=='2026.10.23.1' and manifest['build']=='windows-desktop-conversion-1'
assert manifest['sha256']==sha(ROOT/'dist/MMfreeIME-Setup.exe')==sha(ROOT/'artifacts/release/MMfreeIME-Setup.exe')==validation['package_sha256']
assert len(validation['files'])==8 and validation['base_lexicon_unchanged']
for row in validation['files']:assert sha(ROOT/'artifacts/release'/row['name'])==row['sha256'],row['name']
assert any(e.tag.endswith('requestedExecutionLevel') and e.get('level')=='requireAdministrator' for e in ET.parse(OUT/'installer-manifest.xml').iter())
build=(ROOT/'build_ui_release.bat').read_text('utf-8')
assert 'WindowsPinyin.cpp' in build and 'PinyinEngine.cpp' not in build and 'Lexicon.cpp' not in build
sources=['WindowsPinyin.cpp','WindowsPinyin.h','WindowsDesktopPinyin.h','WindowsCandidateData.h','WindowsReadingData.inc',
 'PersonalMemory.h','LocalMemoryStore.h','TextService.cpp','TextService.h','ime-punctuation.h','build-version.h',
 'build_ui_release.bat','build-windows-desktop-test.cmd','build-candidate-release-check.cmd','build-windows-tsf-test.cmd',
 'tests/native-windows-engine.cpp','tests/native-windows-candidate-data.cpp','tests/native-windows-desktop-lifecycle.cpp',
 'tests/native-windows-desktop-integration.cpp','tests/native-windows-typing-integration.cpp','tests/native-commit-transactions.cpp',
 'tests/commit-isolated-ipc.h','tools/prepare-windows-tsf-tests.py','tools/run-candidate-accuracy-regressions.ps1',
 'tools/evaluate-desktop-candidates.py','tools/evaluate-desktop-prefixes.py','tools/verify-desktop-release.py',
 'tools/run-windows-engine.cpp','tools/deploy-windows-preview.ps1','windows-engine-notice.rc']
snapshot=OUT/'release-source';hashes={}
for name in sources:
    target=snapshot/name;target.parent.mkdir(parents=True,exist_ok=True)
    if target.exists():assert target.read_bytes()==(ROOT/name).read_bytes(),'Frozen source changed: '+name
    else:shutil.copy2(ROOT/name,target)
    hashes[name]=sha(target)
(snapshot/'source-manifest.json').write_text(json.dumps(hashes,indent=2)+'\n',encoding='utf-8')
# The public fallback still uses the unchanged licensed reading table.
kernel=ctypes.WinDLL('kernel32',use_last_error=True)
kernel.LoadLibraryExW.argtypes=[ctypes.c_wchar_p,ctypes.c_void_p,ctypes.c_uint];kernel.LoadLibraryExW.restype=ctypes.c_void_p
kernel.FindResourceW.argtypes=[ctypes.c_void_p,ctypes.c_wchar_p,ctypes.c_void_p];kernel.FindResourceW.restype=ctypes.c_void_p
kernel.LoadResource.argtypes=[ctypes.c_void_p,ctypes.c_void_p];kernel.LoadResource.restype=ctypes.c_void_p
kernel.SizeofResource.argtypes=[ctypes.c_void_p,ctypes.c_void_p];kernel.SizeofResource.restype=ctypes.c_uint
kernel.LockResource.argtypes=[ctypes.c_void_p];kernel.LockResource.restype=ctypes.c_void_p
kernel.FreeLibrary.argtypes=[ctypes.c_void_p]
module=kernel.LoadLibraryExW(str(ROOT/'artifacts/release/tip_x64.dll'),None,0x22);assert module
try:
    resource=kernel.FindResourceW(module,'WINDOWS_READING_LICENSE',ctypes.c_void_p(10));assert resource
    data=ctypes.string_at(kernel.LockResource(kernel.LoadResource(module,resource)),kernel.SizeofResource(module,resource))
    assert data==(ROOT/'data/lexicon/sources/mozillazg__pinyin-data__LICENSE').read_bytes()
finally:kernel.FreeLibrary(module)
evidence=[]
for p in sorted(OUT.glob('*-evidence.json')):
    bundle=load(p);evidence.append(dict(path=p.name,records=len(bundle['records']),sha256=sha(p)))
record=dict(created_utc=datetime.now(timezone.utc).isoformat(),package=manifest,tests=tests,controlled_tsf_assertions=280,
    payload_assertions=26,malformed_payload_cases=20000,backend_assertions=175,native_public_lifecycle_assertions=242,
    lifecycle_owners_per_path=30,release_dll_cycles=30,memory_rank=memory,quality_report='quality/results.json',
    prefix_replay_report='typing-prefix-results.json',evidence=evidence,source_snapshot='release-source/source-manifest.json',
    approved_visual_hashes_unchanged=28,approved_presets_settings_logo_retained=True,personal_memory_store_unchanged=True,
    retired_decoder_restored=False,new_lexicon_promoted=False,installer_executed=False,deployment_performed=args.deployed,
    direct_real_learning_table_accessed=False,real_mnemosyne_application_typing_verified=False,
    full_microsoft_ime_parity_verified=False,physical_multimonitor_verified=False,
    desktop_automation_stopped_after_physical_escape=True,unsupported_windows_build_uses_public_fallback=True,
    payload_files_verified=8,administrator_manifest_verified=True,reading_license_resource_verified=True)
if args.deployed:
    deployment=load(OUT/'deployment.json');runtime=load(OUT/'runtime-after.json')
    assert deployment['completed'] and deployment['fileVersion']==manifest['fileVersion']
    assert deployment['configHashBefore']==deployment['configHashAfter']
    assert runtime['options']==deployment['optionsBefore']==deployment['optionsAfter']
    installed=Path(r'C:\Users\24122\AppData\Local\MMfreeIME')
    for row in validation['files']:assert sha(installed/row['name'])==row['sha256'],row['name']
    helper=[p for p in runtime['processes'] if p['pid']==deployment['newHelperPid']];assert len(helper)==1
    assert Path(helper[0]['path'])==installed/'MMfreeWebUI.exe'
    for name in ['tip_x64.dll','MMfreeSetup.exe','MMfreeWebUI.exe']:
        rows=[x for x in runtime['binaryFiles'] if Path(x['path'])==installed/name]
        assert len(rows)==1 and rows[0]['fileVersion']==manifest['fileVersion']
    record.update(installed_files_verified=8,configuration_hash_unchanged=deployment['configHashAfter'],
        installed_options=runtime['options'],backup=deployment['backup'],restarted_helper_pid=deployment['newHelperPid'],
        old_open_clients_may_retain_previous_dll=True)
(OUT/('results.json' if args.deployed else 'release-checks.json')).write_text(json.dumps(record,ensure_ascii=False,indent=2)+'\n',encoding='utf-8')
print('PASS '+manifest['fileVersion']+'; 280 TSF / 26 payload / 175 backend / 242 lifecycle checks; 8 payload files; 28 unchanged visual sources; deployed='+str(args.deployed))
