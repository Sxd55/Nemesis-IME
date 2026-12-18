"""Reuse independent document/transaction assertions; change backend setup only."""
from pathlib import Path
import hashlib,json,shutil
root=Path(__file__).resolve().parents[1]
out=root/'artifacts/windows-engine-20261021/tsf-tests-src';out.mkdir(parents=True,exist_ok=True)
names=['native-commit-transactions.cpp','native-composition-editing.cpp','native-smart-punctuation.cpp','native-focus-compat.cpp','native-caret-stability.cpp','native-automatic-learning-rollback.cpp','native-background-memory.cpp','native-windows-typing-integration.cpp','native-candidate-navigation.cpp','native-paired-backspace.cpp','native-windows-desktop-integration.cpp','native-input-indicator.cpp']
manifest=[]
for name in names:
    source=root/'tests'/name; original=source.read_text('utf-8'); text=original
    for header in ['CandidateWindow.h','TextService.h','TextService.cpp','settings-memory.h']:
        text=text.replace('"../'+header+'"','"'+(root/header).as_posix()+'"')
    # The new provider has no Load(path) dictionary method. These fixture setups
    # previously primed only a candidate source; all behavioral assertions remain.
    text=text.replace('assert(f.tip->_lexicon.Load("tip_lex.dat"))','assert(SUCCEEDED(f.tip->_windows.Query("ni").status))')
    text=text.replace('py::Lexicon other;','py::PersonalMemory other;')
    text=text.replace('_engine.Learn("shijie","shi jie")','_engine.LearnWithReceipt("shijie","shi jie",true)')
    text=text.replace('_lexicon.LearnWord("shi jie",L"世界")','_lexicon.LearnWordWithReceipt("shi jie",L"世界",true)')
    text=text.replace('_lexicon.LearnBigram("ni hao","shi jie",L"世界")','_lexicon.LearnBigramWithReceipt("ni hao","shi jie",L"世界",true)')
    for before,after in [('tip_learn.tsv','tip_windows_readings.tsv'),('tip_user_words.tsv','tip_windows_words.tsv'),('tip_user_bigrams.tsv','tip_windows_context.tsv')]:
        text=text.replace(before,after)
    (out/name).write_text(text,encoding='utf-8')
    manifest.append({'file':name,'original_sha256':hashlib.sha256(source.read_bytes()).hexdigest(),
                     'adapted_sha256':hashlib.sha256(text.encode()).hexdigest()})
(out/'manifest.json').write_text(json.dumps(manifest,indent=2)+'\n',encoding='utf-8')
baseline=root/'artifacts/windows-engine-20261021/baseline-release';baseline.mkdir(exist_ok=True)
for name in ['MMfreeIME-Setup.exe','MMfreeIME-Setup.json']:
    target=baseline/name
    if not target.exists():shutil.copy2(root/'dist'/name,target)
