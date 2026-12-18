"""Run only the isolated synthetic probe against the exact inspected DLLs.

No product deployment, feedback calls or personal-memory files are involved.
The private ABI is an experiment pinned to this installed Windows build.
"""
from pathlib import Path
import hashlib,json,subprocess,sys

ROOT=Path(__file__).resolve().parents[1]
OUT=ROOT/'artifacts/candidate-accuracy-20261022'
for name,expected in {
    'mtf':'59719a4f59c902f09ef7083ca237da93d72f340648f0a4fb1fd206cd2e932ddb',
    'Windows.Globalization':'138c3e7d760ea721b4fe0783cd86cb89dd74122c7bab5946eb53cee417a34282',
    'ChsEM':'582ebcc4a2292f65f9b015d87088af32e599d811439f7c57a35d7b818b1b2f18',
}.items():
    meta=json.loads((OUT/'symbols'/f'{name}.json').read_text(encoding='utf-8'))
    actual=hashlib.sha256(Path(meta['target']).read_bytes()).hexdigest()
    if actual!=expected or actual!=meta['target_sha256']:
        raise SystemExit('DLL changed; do not invoke the recovered private ABI: '+name)
if len(sys.argv) not in (3,4):raise SystemExit('Usage: run-mtf-candidate-probe.py INPUT.txt OUTPUT.jsonl [MODE]')
advanced=Path('C:/Windows/System32/InputMethod/CHS/ChsAdvancedDS.dll')
if hashlib.sha256(advanced.read_bytes()).hexdigest()!='26a9a655614aecc1a8a6ca51cac8f514a41a6adfb59a0b3087f46ff12ab52815':
    raise SystemExit('Advanced data source changed; do not invoke this protocol experiment')
if hashlib.sha256(Path('C:/Windows/System32/InputMethod/CHS/ChsPinyinDS.dll').read_bytes()).hexdigest()!='9c339330fd989784ae0b9809f9f587fcfbff0833532c3b2d0c7878c373b95f60':
    raise SystemExit('Pinyin data source changed; do not invoke this protocol experiment')
source=Path(sys.argv[1]).resolve();destination=Path(sys.argv[2]).resolve()
if OUT.resolve() not in source.parents or OUT.resolve() not in destination.parents:
    raise SystemExit('Only this phase synthetic artifact inputs/outputs are allowed')
with destination.open('wb') as log:
    result=subprocess.run([str(OUT/'mtf-candidate-probe.exe'),str(source)]+sys.argv[3:],stdout=log,
                          stderr=subprocess.STDOUT,timeout=90,creationflags=subprocess.CREATE_NO_WINDOW)
print(json.dumps({'exit':result.returncode,'output':str(destination),'bytes':destination.stat().st_size}))
raise SystemExit(result.returncode)
