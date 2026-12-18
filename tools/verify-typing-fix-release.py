"""Verify the paired-deletion release while preserving unresolved quality facts."""
from pathlib import Path
from datetime import datetime,timezone
import argparse,ctypes,hashlib,json,shutil,xml.etree.ElementTree as ET
ROOT=Path(__file__).resolve().parents[1]
OUT=ROOT/'artifacts/typing-fixes-20261022'
def load(path):return json.loads(path.read_text('utf-8-sig'))
def sha(path):return hashlib.sha256(path.read_bytes()).hexdigest()
parser=argparse.ArgumentParser(__doc__);parser.add_argument('--deployed',action='store_true');args=parser.parse_args()
tests=[
 ('native-paired-backspace','45/45 paired Backspace checks passed',45),
 ('native-candidate-navigation','22/22 candidate navigation checks passed',22),
 ('native-composition-editing','63/63 composition editing checks passed',63),
 ('native-commit-transactions','PASS 50 controlled production commit cases',50),
 ('native-focus-compat','15/15 focus compatibility checks passed',15),
 ('native-smart-punctuation','PASS 32 production punctuation transaction cases',32),
 ('native-automatic-learning-rollback','PASS 16 verified document rollback cases',16),
 ('native-background-memory','PASS 6 background TIP memory cases',6),
 ('native-windows-typing-integration','PASS 17 Windows-to-TSF integration checks',17),
]
checked=[]
for name,marker,count in tests:
 path=OUT/(name+'-asan.log');text=path.read_text('utf-8',errors='replace')
 assert marker in text and 'FAIL ' not in text and 'ERROR: AddressSanitizer' not in text,name
 checked.append({'log':str(path.relative_to(ROOT)),'checks':count,'result':marker,'asan':True,'sha256':sha(path)})
assert sum(r['checks'] for r in checked)==266
assert '25/45 paired Backspace checks passed' in (OUT/'paired-backspace-before.log').read_text('utf-8')
assert '25/45 paired Backspace checks passed' in (OUT/'paired-backspace-baseline-reproduced.log').read_text('utf-8')
assert 'PASS 30 DLL load/unload cycles' in (OUT/'release-dll-safety.log').read_text('utf-8')
baseline=load(OUT/'source-before/source-manifest.json')
for name,value in baseline.items():assert sha(OUT/'source-before'/name)==value,name
for name in ['WindowsPinyin.cpp','WindowsPinyin.h','PersonalMemory.h']:
 assert sha(ROOT/name)==baseline[name],name
old_sources=load(ROOT/'artifacts/candidate-arrows-20261021/release-source/source-manifest.json')
for name in ['LocalMemoryStore.h','WindowsReadingData.inc']:
 assert sha(ROOT/name)==old_sources[name],name
visuals=load(ROOT/'artifacts/windows-engine-20261021/runtime-after.json')['visuals'];assert len(visuals)==28
for name,value in visuals.items():assert sha(ROOT/name)==value,name
manifest=load(ROOT/'dist/MMfreeIME-Setup.json')
assert manifest['fileVersion']=='2026.10.22.2' and manifest['build']=='paired-backspace-1'
assert manifest['sha256']==sha(ROOT/'dist/MMfreeIME-Setup.exe')==sha(ROOT/'artifacts/release/MMfreeIME-Setup.exe')
validation=load(OUT/'installer-validation.json')
assert validation['package_sha256']==manifest['sha256'] and len(validation['files'])==8
assert validation['base_lexicon_unchanged'] and validation['reference_rows_unchanged_license_comments_added']
assert any(e.tag.endswith('requestedExecutionLevel') and e.get('level')=='requireAdministrator' for e in ET.parse(OUT/'installer-manifest.xml').iter())
build=(ROOT/'build_ui_release.bat').read_text('utf-8')
assert 'WindowsPinyin.cpp' in build and 'PinyinEngine.cpp' not in build and 'Lexicon.cpp' not in build
kernel=ctypes.WinDLL('kernel32',use_last_error=True)
kernel.LoadLibraryExW.argtypes=[ctypes.c_wchar_p,ctypes.c_void_p,ctypes.c_uint];kernel.LoadLibraryExW.restype=ctypes.c_void_p
kernel.FindResourceW.argtypes=[ctypes.c_void_p,ctypes.c_wchar_p,ctypes.c_void_p];kernel.FindResourceW.restype=ctypes.c_void_p
kernel.SizeofResource.argtypes=[ctypes.c_void_p,ctypes.c_void_p];kernel.SizeofResource.restype=ctypes.c_uint
kernel.LoadResource.argtypes=[ctypes.c_void_p,ctypes.c_void_p];kernel.LoadResource.restype=ctypes.c_void_p
kernel.LockResource.argtypes=[ctypes.c_void_p];kernel.LockResource.restype=ctypes.c_void_p
kernel.FreeLibrary.argtypes=[ctypes.c_void_p]
module=kernel.LoadLibraryExW(str(ROOT/'artifacts/release/tip_x64.dll'),None,0x22);assert module
try:
 resource=kernel.FindResourceW(module,'WINDOWS_READING_LICENSE',ctypes.c_void_p(10));assert resource
 data=ctypes.string_at(kernel.LockResource(kernel.LoadResource(module,resource)),kernel.SizeofResource(module,resource))
 assert data==(ROOT/'data/lexicon/sources/mozillazg__pinyin-data__LICENSE').read_bytes()
finally:kernel.FreeLibrary(module)
sources=['TextService.cpp','TextService.h','ime-punctuation.h','WindowsPinyin.cpp','WindowsPinyin.h','PersonalMemory.h','LocalMemoryStore.h','build-version.h','build_ui_release.bat','tests/native-paired-backspace.cpp','tests/native-commit-transactions.cpp','tests/commit-isolated-ipc.h','tools/prepare-windows-tsf-tests.py','tools/prepare-paired-backspace-baseline.py','tools/run-typing-fix-regressions.ps1','tools/probe-windows-conversion-options.cpp','tools/probe-windows-morphology.cpp','tools/probe-windows-tsf-provider.cpp','tools/probe-windows-search-provider.cpp','tools/probe-windows-consensus.py','tools/summarize-windows-candidate-probes.py','tools/verify-typing-fix-release.py','build-paired-backspace-baseline.cmd']
snapshot=OUT/'release-source';hashes={}
for name in sources:
 target=snapshot/name;target.parent.mkdir(parents=True,exist_ok=True)
 if target.exists():assert target.read_bytes()==(ROOT/name).read_bytes(),'Frozen source changed: '+name
 else:shutil.copy2(ROOT/name,target)
 hashes[name]=sha(target)
(snapshot/'source-manifest.json').write_text(json.dumps(hashes,indent=2)+'\n',encoding='utf-8')
investigation=load(OUT/'candidate-investigation.json');assert investigation['candidate_accuracy_fixed'] is False
record={'created_utc':datetime.now(timezone.utc).isoformat(),'package':manifest,'tests':checked,'controlled_tsf_assertions':266,
 'paired_backspace_before':'25/45','paired_backspace_after':'45/45','release_dll_load_unload_cycles':30,
 'candidate_accuracy_fix_delivered':False,'candidate_investigation':'candidate-investigation.json',
 'production_conversion_and_personal_memory_source_unchanged':True,'old_memory_migration_requested':False,
 'approved_visual_source_hashes_unchanged':28,'payload_files_verified':8,'administrator_manifest_verified':True,
 'reading_license_resource_verified':True,'deployment_performed':args.deployed,'installer_executed':False,
 'direct_real_learning_table_accessed':False,'real_application_typing_verified':False,'full_microsoft_ime_parity_verified':False,
 'source_snapshot':'release-source/source-manifest.json'}
if args.deployed:
 deployment=load(OUT/'deployment.json');assert deployment['completed'] and deployment['fileVersion']==manifest['fileVersion']
 assert deployment['configHashBefore']==deployment['configHashAfter']
 installed=Path(r'C:\Users\24122\AppData\Local\MMfreeIME')
 for item in validation['files']:assert sha(installed/item['name'])==item['sha256'],item['name']
 runtime=load(OUT/'runtime-after.json');assert runtime['options']==deployment['optionsAfter']==deployment['optionsBefore']
 helper=[p for p in runtime['processes'] if p['pid']==deployment['newHelperPid']]
 assert len(helper)==1 and helper[0]['path']==str(installed/'MMfreeWebUI.exe')
 record.update(installed_files_verified=8,configuration_hash_unchanged=deployment['configHashAfter'],installed_options=runtime['options'],backup=deployment['backup'],restarted_helper_pid=deployment['newHelperPid'],old_open_clients_may_retain_previous_dll=True)
(OUT/('results.json' if args.deployed else 'release-checks.json')).write_text(json.dumps(record,ensure_ascii=False,indent=2)+'\n',encoding='utf-8')
print('PASS 2026.10.22.2; 266 controlled assertions; 30 DLL cycles; 8 payload files; 28 unchanged visual sources; candidate accuracy unresolved; deployed='+str(args.deployed))
