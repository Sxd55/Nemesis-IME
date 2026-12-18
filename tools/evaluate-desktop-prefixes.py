"""Synthetic key-prefix/edit replay only; no UI and no real learning files."""
from pathlib import Path
import hashlib,json,subprocess
ROOT=Path(__file__).resolve().parents[1];OUT=ROOT/'artifacts/candidate-accuracy-20261022'
sentences=['nihao','feiduichengjiami','lingzhishizhengming','zidchongs','bksy','woshizgr',
           'shurufazhendehenhaoyong',"qing'deng'wo'chong'xin'deng'lu",'hello','yihuir']
queries=list('abcdefghijklmnopqrstuvwxyz')
for sentence in sentences:
    queries.extend(sentence[:i] for i in range(1,len(sentence)+1))
    queries.extend(sentence[:i] for i in range(len(sentence)-1,0,-1))
path=OUT/'typing-prefix-inputs.txt';path.write_text(''.join(q+'\n' for q in queries),encoding='utf-8')
def run(exe,label):
    target=OUT/f'typing-prefix-{label}.jsonl'
    with target.open('wb') as f:subprocess.run([str(exe),str(path)],stdout=f,stderr=subprocess.DEVNULL,check=True,cwd=ROOT)
    rows=[json.loads(line) for line in target.read_text('utf-8-sig').splitlines()];assert len(rows)==len(queries)
    for raw,row in zip(queries,rows):
        assert row['input']==raw and row['status']=='0x00000000'
        for candidate in row['candidates']:assert 0<candidate['consumed']<=len(raw) and raw[candidate['consumed']:]==candidate['remaining']
    return rows
before=run(OUT/'before-windows-engine.exe','before')
after=run(ROOT/'artifacts/windows-engine-20261021/windows-engine.exe','after')
lost=[q for q,a,b in zip(queries,before,after) if a['candidates'] and not b['candidates']]
result=dict(scope='Previously seen synthetic prefixes/deletions and 26 single letters; no natural typing or UI latency claim.',
    queries=len(queries),input_sha256=hashlib.sha256(path.read_bytes()).hexdigest(),new_empty_candidate_regressions=lost,
    before_empty=sum(not r['candidates'] for r in before),after_empty=sum(not r['candidates'] for r in after),
    native_queries=sum(r['desktop_used'] for r in after),cache_hits=sum(r['cache_hit'] for r in after),
    consumption_invariants_passed=True,errors=0)
assert not lost
(OUT/'typing-prefix-results.json').write_text(json.dumps(result,indent=2)+'\n',encoding='utf-8')
print(json.dumps(result))
