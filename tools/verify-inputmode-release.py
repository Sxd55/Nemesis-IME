"""Verify native indicator release evidence without altering old release records."""
from pathlib import Path
from datetime import datetime, timezone
import argparse, hashlib, json, shutil, xml.etree.ElementTree as ET
ROOT=Path(__file__).resolve().parents[1]
OUT=ROOT/'artifacts/taskbar-indicator-native-20261023'
def load(p): return json.loads(p.read_text('utf-8-sig'))
def sha(p): return hashlib.sha256(p.read_bytes()).hexdigest()
args=argparse.ArgumentParser(__doc__);args.add_argument('--deployed',action='store_true');args=args.parse_args()
cases=[('native-input-indicator','51/51 native input indicator checks passed',51),
 ('native-paired-backspace','45/45 paired Backspace checks passed',45),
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
for name,marker,count in cases:
 p=OUT/(name+'-asan.log');text=p.read_text('utf-8',errors='replace')
 assert marker in text and 'FAIL ' not in text and 'ERROR: AddressSanitizer' not in text,name
 tests.append(dict(name=name,checks=count,sha256=sha(p),asan=True))
real=(OUT/'real-tsf-asan.log').read_text('utf-8');dll=(OUT/'release-dll-check.log').read_text('utf-8')
assert '15/15 real TSF input indicator checks passed' in real and 'FAIL ' not in real and 'ERROR: AddressSanitizer' not in real
assert 'PASS 30 DLL load/unload cycles' in dll and 'PASS 3 packaged DLL native activation cycles' in dll
assert 'FAIL ' not in dll and 'Assertion failed' not in dll
baseline=load(OUT/'before/manifest.json')
allowed={'TextService.cpp','TextService.h','Register.cpp','build-version.h','dist/MMfreeIME-Setup.json','dist/MMfreeIME-Setup.exe'}
for name,value in baseline.items():
 assert sha(OUT/'before'/name)==value, name
 if name not in allowed: assert sha(ROOT/name)==value, name
approval=load(ROOT/'proposals/taskbar-indicator/approved-selection.json')
assert approval['previewSha256']==sha(ROOT/approval['preview'])
manifest=load(ROOT/'artifacts/release/MMfreeIME-Setup.json');validation=load(OUT/'installer-validation.json')
assert manifest['fileVersion']=='2026.10.24.1' and manifest['build']=='native-taskbar-inputmode-1'
assert manifest['sha256']==sha(ROOT/'artifacts/release/MMfreeIME-Setup.exe')==validation['package_sha256']
assert len(validation['files'])==8 and validation['base_lexicon_unchanged']
for row in validation['files']: assert sha(ROOT/'artifacts/release'/row['name'])==row['sha256'],row['name']
assert sha(OUT/'dll-fixture/tip_x64.dll')==sha(ROOT/'artifacts/release/tip_x64.dll')
assert any(e.tag.endswith('requestedExecutionLevel') and e.get('level')=='requireAdministrator' for e in ET.parse(OUT/'installer-manifest.xml').iter())
sources=['InputModeIndicator.h','TextService.cpp','TextService.h','Register.cpp','build-version.h','build_ui_release.bat',
 'WindowsPinyin.cpp','WindowsPinyin.h','WindowsDesktopPinyin.h','WindowsCandidateData.h','PersonalMemory.h','LocalMemoryStore.h',
 'tests/native-input-indicator.cpp','tests/native-input-indicator-system.cpp','tests/native-input-indicator-release.cpp',
 'tools/inputmode-category.cpp','tools/register-inputmode-capabilities.ps1','tools/render-inputmode-icons.cpp','tools/run-input-indicator-regressions.ps1',
 'tools/prepare-windows-tsf-tests.py','tools/verify-inputmode-release.py','build-inputmode-tools.cmd','run-inputmode-system.cmd','build-inputmode-release-check.cmd']
snapshot=OUT/'release-source-final';hashes={}
for name in sources:
 p=snapshot/name;p.parent.mkdir(parents=True,exist_ok=True)
 if p.exists(): assert p.read_bytes()==(ROOT/name).read_bytes(),'Frozen source changed: '+name
 else: shutil.copy2(ROOT/name,p)
 hashes[name]=sha(p)
(snapshot/'manifest.json').write_text(json.dumps(hashes,indent=2)+'\n','utf-8')
record=dict(verifiedUtc=datetime.now(timezone.utc).isoformat(),package=manifest,tests=tests,
 native_indicator_checks=51,existing_typing_memory_checks=280,real_windows_tsf_checks=15,
 release_dll_safety_cycles=30,packaged_dll_native_activation_cycles=3,
 approval='proposals/taskbar-indicator/approved-selection.json',source_snapshot='release-source-final/manifest.json',
 approved_visual_sources_unchanged=28,conversion_and_personal_memory_sources_unchanged=True,
 base_lexicon_unchanged=True,real_learning_tables_directly_accessed=False,installer_executed=False,
 desktop_key_automation_performed=False,physical_taskbar_click_verified=False,
 real_all_application_input_verified=False,physical_multimonitor_verified=False,
 deployment_performed=args.deployed)
if args.deployed:
 deployment=load(OUT/'deployment.json');category=load(OUT/'registration-applied.json');runtime=load(OUT/'runtime-after.json')
 assert deployment['completed'] and deployment['fileVersion']==manifest['fileVersion']
 assert deployment['configHashBefore']==deployment['configHashAfter']
 assert runtime['options']==deployment['optionsBefore']==deployment['optionsAfter']
 installed=Path(r'C:\Users\24122\AppData\Local\MMfreeIME')
 for row in validation['files']:assert sha(installed/row['name'])==row['sha256']
 assert category['apply'] and category['hresult']=='00000000' and category['systemTraySupport'] and category['inputModeCompartment']
 assert category['previousCategoriesRetained'] and not category['profileOrDefaultChanged']
 assert category['verifiedInFreshProcess']
 assert set(category['before'])==set(load(OUT/'registration-before.json')['before'])
 assert len(set(category['after'])-set(category['before']))==2
 assert sha(ROOT/'dist/MMfreeIME-Setup.exe')==manifest['sha256']
 record.update(installed_files_verified=8,configuration_sha256=deployment['configHashAfter'],installed_options=runtime['options'],
  backup=deployment['backup'],system_tray_and_mode_categories_registered=True,registration_categories_added=2,
  input_profile_and_default_unchanged=True,old_open_clients_may_retain_previous_dll=True)
(OUT/('results.json' if args.deployed else 'predeploy-checks.json')).write_text(json.dumps(record,ensure_ascii=False,indent=2)+'\n','utf-8')
print(f"PASS {manifest['fileVersion']}; 51 indicator + 280 existing + 15 real TSF; 30 unload + 3 native DLL cycles; 8 payloads; deployed={args.deployed}")
