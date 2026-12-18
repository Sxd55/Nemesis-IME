"""Final source/test/package/deployment evidence; never activates or installs TIP."""
from pathlib import Path
from datetime import datetime,timezone
import ctypes,hashlib,json,re,shutil,xml.etree.ElementTree as ET
root=Path(__file__).resolve().parents[1];out=root/'artifacts/windows-engine-20261021'
def load(p):return json.loads(p.read_text('utf-8-sig'))
def sha(p):return hashlib.sha256(p.read_bytes()).hexdigest()
checks=[]
for name,marker in [('windows-engine','PASS 159 Windows backend checks'),('native-commit-transactions','PASS 50 controlled production commit cases'),('native-composition-editing','63/63 composition editing checks passed'),('native-focus-compat','15/15 focus compatibility checks passed'),('native-smart-punctuation','PASS 32 production punctuation transaction cases'),('native-automatic-learning-rollback','PASS 16 verified document rollback cases'),('native-background-memory','PASS 6 background TIP memory cases'),('native-windows-typing-integration','PASS 17 Windows-to-TSF integration checks')]:
    log=out/(name+'-asan.log');text=log.read_text('utf-8',errors='replace')
    assert marker in text and 'FAIL ' not in text and 'ERROR: AddressSanitizer' not in text
    checks.append({'name':name,'result':marker,'asan':True,'log_sha256':sha(log)})
memory_line=next(line for line in (out/'windows-engine-asan.log').read_text('utf-8').splitlines() if line.startswith('MEMORY_RANK '))
memory=json.loads(memory_line.removeprefix('MEMORY_RANK '));assert memory['before']==memory['undo']==memory['forget'] and memory['explicit_choice']==memory['peer_survives_own_undo']==1
quality=load(out/'quality-results.json');assert quality['old_baseline_reexecuted'] and not quality['same_input_candidate_variation'] and not quality['new_input_conversion_errors']
assert quality['new_engine_sha256']==sha(out/'windows-engine.exe')
assert quality['runs']['v1']['after']['top1']>quality['runs']['v1']['before']['top1']
before,after=load(out/'runtime-before.json'),load(out/'runtime-after.json')
assert before['files']==after['files'],'Installed files changed; investigate before claiming non-deployment.'
assert before['visuals']==after['visuals'],'Approved visual source changed.'
manifest=load(root/'dist/MMfreeIME-Setup.json');assert manifest['fileVersion']=='2026.10.21.4' and manifest['build']=='windows-conversion-preview-1'
assert sha(root/'dist/MMfreeIME-Setup.exe')==manifest['sha256']==sha(root/'artifacts/release/MMfreeIME-Setup.exe')
installer=load(out/'installer-validation.json');assert installer['package_sha256']==manifest['sha256'] and len(installer['files'])==8
assert any(e.tag.endswith('requestedExecutionLevel') and e.get('level')=='requireAdministrator' for e in ET.parse(out/'installer-manifest.xml').iter())
assert 'PASS 30 DLL load/unload cycles' in (out/'release-dll-safety.log').read_text('utf-8')
assert 'provider=MsSpell' in (out/'spelling-probe.log').read_text('utf-8')
readings=load(out/'reading-source.json');assert sha(root/'WindowsReadingData.inc')==readings['generated_sha256']
build=(root/'build_ui_release.bat').read_text('utf-8');header=(root/'TextService.h').read_text('utf-8');source=(root/'TextService.cpp').read_text('utf-8')
assert 'WindowsPinyin.cpp' in build and 'PinyinEngine.cpp' not in build and 'Lexicon.cpp' not in build
assert '#include "PinyinEngine.h"' not in header and '#include "Lexicon.h"' not in header
assert 'CollectCandidatesEx' not in source and '_lexicon.Load(' not in source and 'SetFuzzyConfig' not in source
for name in ['tip_windows_readings.tsv','tip_windows_words.tsv','tip_windows_context.tsv']:
    assert name in source and name in (root/'settings-memory.h').read_text('utf-8')
kernel=ctypes.WinDLL('kernel32',use_last_error=True)
kernel.LoadLibraryExW.argtypes=[ctypes.c_wchar_p,ctypes.c_void_p,ctypes.c_uint];kernel.LoadLibraryExW.restype=ctypes.c_void_p
kernel.FindResourceW.argtypes=[ctypes.c_void_p,ctypes.c_wchar_p,ctypes.c_void_p];kernel.FindResourceW.restype=ctypes.c_void_p
kernel.SizeofResource.argtypes=[ctypes.c_void_p,ctypes.c_void_p];kernel.SizeofResource.restype=ctypes.c_uint
kernel.LoadResource.argtypes=[ctypes.c_void_p,ctypes.c_void_p];kernel.LoadResource.restype=ctypes.c_void_p
kernel.LockResource.argtypes=[ctypes.c_void_p];kernel.LockResource.restype=ctypes.c_void_p
kernel.FreeLibrary.argtypes=[ctypes.c_void_p]
module=kernel.LoadLibraryExW(str(root/'artifacts/release/tip_x64.dll'),None,0x22);assert module
try:
    resource=kernel.FindResourceW(module,'WINDOWS_READING_LICENSE',ctypes.c_void_p(10));assert resource
    data=ctypes.string_at(kernel.LockResource(kernel.LoadResource(module,resource)),kernel.SizeofResource(module,resource))
    assert data==(root/'data/lexicon/sources/mozillazg__pinyin-data__LICENSE').read_bytes()
finally:kernel.FreeLibrary(module)
detail=load(out/'runtime-detailed-after.json')
installed_versions={Path(x['path']).name:{'fileVersion':x['fileVersion'],'build':x['build'],'sha256':x['sha256']} for x in detail['binaryFiles'] if '/AppData/Local/MMfreeIME/' in x['path'].replace('\\','/') and x['path'].endswith(('.dll','.exe'))}
result={'created_utc':datetime.now(timezone.utc).isoformat(),'package':manifest,'checks':checks,'memory_rank':memory,
        'quality_report':'quality-results.json','baseline_package':'baseline-release/MMfreeIME-Setup.exe','reading_license_in_release_dll_verified':True,
        'source_sha256':{name:sha(root/name) for name in ['WindowsPinyin.cpp','WindowsPinyin.h','WindowsReadingData.inc','PersonalMemory.h','TextService.cpp','TextService.h','LocalMemoryStore.h','settings-memory.h','memory-manager.h','MMfreeSetup.cpp','build_ui_release.bat','build-version.h']},
        'retired_decoder_and_lexicon_not_in_release_build':True,'retired_lexicon_file_unchanged':installer['base_lexicon_unchanged'],
        'installed_files_unchanged':True,'installed_versions':installed_versions,'installed_options_before':before['options'],'installed_options_after':after['options'],
        'approved_visual_hashes_unchanged':len(after['visuals']),'release_dll_safety_cycles':30,'payload_files_verified':8,'administrator_manifest_verified':True,
        'installer_executed':False,'deployment_performed':False,'direct_real_learning_table_accessed':False,'real_application_typing_verified':False,'full_microsoft_ime_behavior_parity_verified':False}
snapshot=out/'release-source';snapshot.mkdir(exist_ok=True)
files=list(result['source_sha256'])+['windows-engine-notice.rc','Globals.h','CandidateWindow.cpp','CandidateWindow.h','CscLog.cpp','CscLog.h','diagnostic-privacy.h','learning-privacy.h','editable-context.h','typing-policy.h','ime-punctuation.h','PunctMap.h','shortcut-keys.h','tools/run-windows-engine.cpp','tools/build-windows-reading-data.py','tests/native-windows-engine.cpp','tests/native-windows-typing-integration.cpp','tests/native-commit-transactions.cpp','tests/commit-isolated-ipc.h','data/lexicon/sources/mozillazg__pinyin-data__LICENSE']
snapshot_hashes={}
for name in dict.fromkeys(files):
    target=snapshot/name;target.parent.mkdir(parents=True,exist_ok=True)
    if target.exists():assert target.read_bytes()==(root/name).read_bytes(),'Frozen source must not be silently replaced: '+name
    else:shutil.copy2(root/name,target)
    snapshot_hashes[name]=sha(target)
(snapshot/'source-manifest.json').write_text(json.dumps(snapshot_hashes,indent=2)+'\n',encoding='utf-8')
result['source_snapshot']='release-source/source-manifest.json'
result['test_source_sha256']={name:sha(root/name) for name in ['tests/native-windows-engine.cpp','tests/native-windows-typing-integration.cpp','tests/native-commit-transactions.cpp','tests/commit-isolated-ipc.h']}
(out/'results.json').write_text(json.dumps(result,ensure_ascii=False,indent=2)+'\n',encoding='utf-8')
print(json.dumps({'fileVersion':manifest['fileVersion'],'bytes':manifest['bytes'],'sha256':manifest['sha256'],'memory_rank':memory,'installed_versions':installed_versions,'visual_hashes_unchanged':len(after['visuals'])},ensure_ascii=True))
