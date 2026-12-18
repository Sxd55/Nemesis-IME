"""Explicit source-based baseline, distinct from mismatching historical executables."""
from pathlib import Path
import hashlib,json,shutil
root=Path(__file__).resolve().parents[1];out=root/'artifacts/windows-engine-20261021/baseline-source';out.mkdir(exist_ok=True)
prior=json.loads((root/'artifacts/typing-20261021/comparison.json').read_text('utf-8-sig'))
for name in ['PinyinEngine.cpp','PinyinEngine.h','Lexicon.cpp','Lexicon.h','sentence-model.h','SentenceModelData.inc']:
    assert hashlib.sha256((root/name).read_bytes()).hexdigest()==prior['current_source_sha256'][name]
current_store=hashlib.sha256((root/'LocalMemoryStore.h').read_bytes()).hexdigest()
assert current_store==json.loads((root/'artifacts/rea-20261021/caret-sync/results.json').read_text('utf-8-sig'))['source']['LocalMemoryStore.h']
names=['PinyinEngine.cpp','PinyinEngine.h','Lexicon.cpp','Lexicon.h','LocalMemoryStore.h','SymbolTable.h','VMode.h','EnglishDict.h','sentence-model.h','SentenceModelData.inc','tests/native-quality-benchmark.cpp']
records={}
for name in names:
    target=out/name;target.parent.mkdir(parents=True,exist_ok=True)
    if target.exists():assert target.read_bytes()==(root/name).read_bytes()
    else:shutil.copy2(root/name,target)
    records[name]=hashlib.sha256(target.read_bytes()).hexdigest()
exe=root/'artifacts/typing-20261021/current/benchmark.exe'
records['historical_executable_actual_sha256']=hashlib.sha256(exe.read_bytes()).hexdigest()
records['historical_report_executable_sha256']=prior['runs']['current']['engine_sha256']
(out/'source-manifest.json').write_text(json.dumps(records,indent=2)+'\n',encoding='utf-8')
print('Frozen original decoder/scorer, current .3 memory storage and unchanged diagnostic source')
