from pathlib import Path
import hashlib,json,shutil
ROOT=Path(__file__).resolve().parents[1]
OUT=ROOT/'artifacts/candidate-accuracy-20261022';OUT.mkdir(exist_ok=True)
paths=['WindowsPinyin.cpp','WindowsPinyin.h','PersonalMemory.h','LocalMemoryStore.h','TextService.cpp','TextService.h','ime-punctuation.h','build-version.h','tests/native-windows-engine.cpp','tests/native-paired-backspace.cpp']
saved={}
for name in paths:
 target=OUT/'source-before'/name;target.parent.mkdir(parents=True,exist_ok=True)
 if not target.exists():shutil.copy2(ROOT/name,target)
 saved[name]=hashlib.sha256(target.read_bytes()).hexdigest()
(OUT/'source-before/source-manifest.json').write_text(json.dumps(saved,indent=2)+'\n',encoding='utf-8')
for name in ['MMfreeIME-Setup.exe','MMfreeIME-Setup.json']:
 target=OUT/'release-before'/name;target.parent.mkdir(exist_ok=True)
 if not target.exists():shutil.copy2(ROOT/'dist'/name,target)
target=OUT/'before-windows-engine.exe'
if not target.exists():shutil.copy2(ROOT/'artifacts/typing-fixes-20261022/before-windows-engine.exe',target)
print('Frozen .2 source, release and unchanged conversion baseline')
