from pathlib import Path
import hashlib, json, shutil
ROOT=Path(__file__).resolve().parents[1]
OUT=ROOT/'artifacts/typing-fixes-20261022'
OUT.mkdir(exist_ok=True)
paths=['TextService.cpp','TextService.h','WindowsPinyin.cpp','WindowsPinyin.h','PersonalMemory.h','ime-punctuation.h','build-version.h','tests/native-smart-punctuation.cpp','tests/native-windows-engine.cpp','tests/native-commit-transactions.cpp','tests/commit-isolated-ipc.h','tools/prepare-windows-tsf-tests.py']
saved={}
for name in paths:
 target=OUT/'source-before'/name;target.parent.mkdir(parents=True,exist_ok=True)
 if not target.exists():shutil.copy2(ROOT/name,target)
 saved[name]=hashlib.sha256(target.read_bytes()).hexdigest()
(OUT/'source-before/source-manifest.json').write_text(json.dumps(saved,indent=2)+'\n',encoding='utf-8')
for name in ['MMfreeIME-Setup.exe','MMfreeIME-Setup.json']:
 target=OUT/'release-before'/name;target.parent.mkdir(exist_ok=True)
 if not target.exists():shutil.copy2(ROOT/'dist'/name,target)
for name in ['windows-engine.exe']:
 target=OUT/('before-'+name)
 if not target.exists():shutil.copy2(ROOT/'artifacts/windows-engine-20261021'/name,target)
inputs=['qingdengwochongxindenglu',"qing'deng'wo'chong'xin'deng'lu",'qing deng wo chong xin deng lu','shurufazhendehenhaoyong','feiduichengjiami',"fei'dui'cheng'jia'mi",'lingzhishizhengming','dancchuangk','shisyul','zgyz','bksy','kaishihuiy','nizhunbeidehenchongfen']
probe=OUT/'options-inputs.txt'
if not probe.exists():probe.write_text('\n'.join(inputs)+'\n',encoding='utf-8')
print('Frozen current source/package and synthetic option probes: '+str(OUT))
