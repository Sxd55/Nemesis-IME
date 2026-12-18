"""Frozen synthetic .2 versus desktop conversion regression, no personal files."""
from pathlib import Path
from datetime import datetime,timezone
import collections,hashlib,json,math,platform,subprocess
ROOT=Path(__file__).resolve().parents[1]
OUT=ROOT/'artifacts/candidate-accuracy-20261022/quality';OUT.mkdir(exist_ok=True)
BEFORE=OUT.parent/'before-windows-engine.exe'
AFTER=ROOT/'artifacts/windows-engine-20261021/windows-engine.exe'
def sha(p):return hashlib.sha256(p.read_bytes()).hexdigest()
def read(p):return [json.loads(s) for s in p.read_text('utf-8-sig').splitlines() if s.strip()]
assert sha(BEFORE)=='452beaccb9d0199741575358627bbdad972e1c2947ee8dd7dc67f8f82bfdf834'
hashes={'v1':'e10071bcdb6fda4d978005f9fe36aee4543cf12f69c017095ea5ef3d0110402f',
        'v2':'e411f3a526fccc61178463e21c864a070c23a457cac6031cf0587cf24ca73e8a'}
cases=[]
for version,digest in hashes.items():
    path=ROOT/f'tests/corpora/heldout-{version}.jsonl';assert sha(path)==digest
    cases.extend(dict(c,corpus=version) for c in read(path))
assert len(cases)==660
inputs=OUT/'inputs.txt';inputs.write_text(''.join(c['input']+'\n' for c in cases),encoding='utf-8')
def run(exe,path):
    with path.open('wb') as output:
        subprocess.run([str(exe),str(inputs)],stdout=output,stderr=subprocess.DEVNULL,check=True,cwd=ROOT)
    rows=read(path);assert len(rows)==len(cases)
    for row,case in zip(rows,cases):
        assert row['input']==case['input'] and row['status']=='0x00000000' and row['candidates']
        for item in row['candidates']:
            assert 0<item['consumed']<=len(row['input']) and item['remaining']==row['input'][item['consumed']:]
    return rows
before=run(BEFORE,OUT/'public-before.jsonl')
runs=[run(AFTER,OUT/f'desktop-after-{i+1}.jsonl') for i in range(3)]
def rank(row,case):return next((i+1 for i,x in enumerate(row['candidates']) if x['text']==case['expected'] and not x['remaining']),0)
def stats(rows,ids):
    ranks=[rank(rows[i],cases[i]) for i in ids]
    return dict(n=len(ids),top1=ranks.count(1),top5=sum(0<x<=5 for x in ranks),top7=sum(0<x<=7 for x in ranks),found105=sum(x>0 for x in ranks))
def latency(rows):
    values=sorted(row['duration_ms'] for row in rows)
    return dict(n=len(values),p50_ms=values[math.ceil(len(values)*.5)-1],p95_ms=values[math.ceil(len(values)*.95)-1],max_ms=max(values))
summary=dict(created_utc=datetime.now(timezone.utc).isoformat(),os=platform.platform(),
    scope='Previously seen authored synthetic cases, not blind/natural/commercial accuracy; latency excludes TSF, UI and document commit.',
    before_engine_sha256=sha(BEFORE),after_engine_sha256=sha(AFTER),corpus_sha256=hashes,
    provider='Exact-build guarded MTF desktop PinyinDS + AdvancedDS; public WinRT fallback; no history/feedback or cloud source calls.',
    raw_personal_tables_read=False,old_decoder_restored=False,new_lexicon_promoted=False,
    metrics={},gains=[],regressions=[],lost_targets=[],new_targets=[],other_first_changes=[],
    candidate_or_boundary_variation=[],candidate_count=sum(len(x['candidates']) for x in runs[0]),
    before_latency=latency(before),after_latency=latency([row for run in runs for row in run]),
    desktop_queries=sum(row['desktop_used'] for run in runs for row in run))
seen={(c['input'],c['expected']) for c in cases if c['corpus']=='v1'}
for name in ('v1','v2','v2_novel148'):
    ids=[i for i,c in enumerate(cases) if (c['corpus']==name or
        name=='v2_novel148' and c['corpus']=='v2' and c['input']!='jixuejiaoyu' and (c['input'],c['expected']) not in seen)]
    summary['metrics'][name]={'before':stats(before,ids),'after':stats(runs[0],ids)}
summary['categories']={}
for v in ('v1','v2'):
    summary['categories'][v]={}
    for category in dict.fromkeys(c['category'] for c in cases if c['corpus']==v):
        ids=[i for i,c in enumerate(cases) if c['corpus']==v and c['category']==category]
        summary['categories'][v][category]={'before':stats(before,ids),'after':stats(runs[0],ids)}
for i,(old,new,case) in enumerate(zip(before,runs[0],cases)):
    ra,rb=rank(old,case),rank(new,case)
    record=dict(corpus=case['corpus'],input=case['input'],expected=case['expected'],
                old_first=old['candidates'][0]['text'],new_first=new['candidates'][0]['text'],old_rank=ra,new_rank=rb)
    if ra!=1 and rb==1:summary['gains'].append(record)
    if ra==1 and rb!=1:summary['regressions'].append(record)
    if ra and not rb:summary['lost_targets'].append(record)
    if not ra and rb:summary['new_targets'].append(record)
    if record['old_first']!=record['new_first'] and ra!=1 and rb!=1:summary['other_first_changes'].append(record)
    if any(run[i]['candidates']!=new['candidates'] for run in runs[1:]):summary['candidate_or_boundary_variation'].append(case['input'])
assert summary['metrics']['v1']['before']['top1']==441
assert not summary['regressions'] and not summary['lost_targets'] and not summary['candidate_or_boundary_variation']
(OUT/'results.json').write_text(json.dumps(summary,ensure_ascii=False,indent=2)+'\n',encoding='utf-8')
print(json.dumps({k:summary[k] for k in ('metrics','gains','regressions','lost_targets','new_targets','desktop_queries','before_latency','after_latency')},ensure_ascii=True))
