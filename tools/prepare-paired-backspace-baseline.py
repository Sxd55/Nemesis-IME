"""Rebuild the same 45 assertions using the immutable pre-fix TSF source."""
from pathlib import Path
import hashlib,json
ROOT=Path(__file__).resolve().parents[1]
OUT=ROOT/'artifacts/typing-fixes-20261022'
old=OUT/'source-before'
for name,value in json.loads((old/'source-manifest.json').read_text('utf-8')).items():
    assert hashlib.sha256((old/name).read_bytes()).hexdigest()==value,name
destination=OUT/'paired-baseline-src';destination.mkdir(exist_ok=True)
for name in ['native-commit-transactions.cpp','native-paired-backspace.cpp']:
    text=(ROOT/'artifacts/windows-engine-20261021/tsf-tests-src'/name).read_text('utf-8')
    for header in ['TextService.h','TextService.cpp']:
        text=text.replace((ROOT/header).as_posix(),(old/header).as_posix())
    (destination/name).write_text(text,encoding='utf-8')
print('Prepared frozen TSF implementation with identical paired-deletion assertions')
