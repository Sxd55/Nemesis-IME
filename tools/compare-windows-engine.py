"""Frozen, synthetic, engine-only comparison. Never opens personal memory files."""
from pathlib import Path
from datetime import datetime, timezone
import argparse,collections,hashlib,json,math,platform,shutil,subprocess
root=Path(__file__).resolve().parents[1]
parser=argparse.ArgumentParser(__doc__)
parser.add_argument('--output',type=Path,default=root/'artifacts/windows-engine-20261021')
parser.add_argument('--engine',type=Path,default=root/'artifacts/windows-engine-20261021/windows-engine.exe')
args=parser.parse_args();out=args.output.resolve();out.mkdir(parents=True,exist_ok=True)
engine=args.engine.resolve();baseline=root/'artifacts/windows-engine-20261021'
def sha(p):return hashlib.sha256(p.read_bytes()).hexdigest()
def load(p):return json.loads(p.read_text('utf-8-sig'))
def stat(rows):return {'n':len(rows),'top1':sum(r['rank']==1 for r in rows),'top5':sum(0<r['rank']<=5 for r in rows),'top7':sum(0<r['rank']<=7 for r in rows),'found105':sum(r['rank']>0 for r in rows)}
def percentiles(values):
    values=sorted(values)
    return {'n':len(values),'p50_ms':values[max(0,math.ceil(len(values)*.5)-1)],'p95_ms':values[max(0,math.ceil(len(values)*.95)-1)],'max_ms':values[-1]}
corpora={};hashes={}
for version,expected in [('v1','e10071bcdb6fda4d978005f9fe36aee4543cf12f69c017095ea5ef3d0110402f'),('v2','e411f3a526fccc61178463e21c864a070c23a457cac6031cf0587cf24ca73e8a')]:
    path=root/f'tests/corpora/heldout-{version}.jsonl';assert sha(path)==expected
    corpora[version]=[json.loads(line) for line in path.read_text('utf-8').splitlines()];hashes[version]=expected
assert len(corpora['v1'])==500 and len(corpora['v2'])==160
assert sha(root/'tip_lex.dat')=='ad1d675f5f5cf7dc3593ff903ee369536ace4f3bb488f2ef31edf35be9a15b24'
all_cases=[dict(row,corpus=v) for v,rows in corpora.items() for row in rows]
inputs=out/'comparison-inputs.txt';inputs.write_text(''.join(r['input']+'\n' for r in all_cases),encoding='utf-8')
archived=baseline/'baseline-release/legacy-benchmark-source-build.exe';old_identity=sha(archived)
source_manifest=load(baseline/'baseline-source/source-manifest.json')
for name,value in source_manifest.items():
    if name.endswith(('.cpp','.h','.inc')):assert sha(baseline/'baseline-source'/name)==value
old={}
for version,rows in corpora.items():
    tsv=out/f'baseline-{version}.tsv';tsv.write_text(''.join(f"{r['category']}\t{r['input']}\t{r['expected']}\n" for r in rows),encoding='utf-8')
    result=out/f'baseline-{version}.json'
    with (out/f'baseline-{version}-stdout.txt').open('wb') as log:
        # The frozen legacy main(char**) accepts UTF-8 paths, while Windows
        # supplies ACP argv. ASCII relative arguments avoid changing that code.
        subprocess.run([str(archived),str(tsv.relative_to(root)),'tip_lex.dat',str(result.relative_to(root))],cwd=root,stdout=log,stderr=subprocess.STDOUT,check=True)
    old[version]=load(result)
    assert [(x['input'],x['expected']) for x in old[version]['cases']]==[(x['input'],x['expected']) for x in rows]
runs=[]
for repeat in range(3):
    file=out/f'adapter-final-run-{repeat+1}.jsonl'
    with file.open('wb') as log:
        subprocess.run([str(engine),str(inputs)],cwd=root,stdout=log,stderr=subprocess.DEVNULL,check=True)
    run=[json.loads(line) for line in file.read_text('utf-8-sig').splitlines()]
    assert len(run)==660 and all(q['input']==c['input'] and q['status']=='0x00000000' for c,q in zip(all_cases,run))
    runs.append(run)
new_cases=[];varied=[]
for index,case in enumerate(all_cases):
    first=runs[0][index];candidates=[r['text'] for r in first['candidates']]
    rank=next((i+1 for i,row in enumerate(first['candidates']) if row['text']==case['expected'] and not row['remaining']),0)
    new_cases.append(dict(case,rank=rank,first=candidates[0] if candidates else '',duration_ms=first['duration_ms'],unaligned=first['unaligned']))
    if any([r['text'] for r in run[index]['candidates']]!=candidates for run in runs[1:]):varied.append(case['input'])
seen={(r['input'],r['expected']) for r in corpora['v1']}
def novel(row):return row['input']!='jixuejiaoyu' and (row['input'],row['expected']) not in seen
summary={'created_utc':datetime.now(timezone.utc).isoformat(),'scope':'Previously seen authored synthetic regression, not natural/commercial accuracy. Local current-user Windows conversion service; no SetResult or application profile activation. No direct access to real user memory. Query latency excludes TSF, UI and document commit.',
         'os':platform.platform(),'corpus_sha256':hashes,'old_engine_sha256':old_identity,'old_baseline_provenance':'Explicit rebuild from frozen decoder/scorer plus .3 LocalMemoryStore; historical executable hash mismatch retained in source manifest.','new_engine_sha256':sha(engine),
         'provider':'Windows.Data.Text.TextConversionGenerator(zh-Hans); English words verified by ISpellChecker(en-US), observed provider MsSpell','order_policy':'Full-input conversions precede prefixes; Windows conversion order is stable within each group. OS-recognized English is prioritized only without an exact full-pinyin reading. Explicit local choices form a separate preference layer.',
         'same_input_candidate_variation':varied,'runs':{},'regressions':[],'old_baseline_reexecuted':True,
         'retired_lexicon_used_by_new_engine':False,'new_lexicon_promoted':False}
for version in corpora:
    before=old[version]['cases'];after=[r for r in new_cases if r['corpus']==version]
    entry={'before':stat(before),'after':stat(after),'categories':{}}
    if version=='v2':entry['novel148']={'before':stat([r for r in before if novel(r)]),'after':stat([r for r in after if novel(r)])}
    for category in dict.fromkeys(r['category'] for r in after):
        entry['categories'][category]={'before':stat([r for r in before if r['category']==category]),'after':stat([r for r in after if r['category']==category])}
    entry['old_query_latency']=old[version]['summary'];summary['runs'][version]=entry
    entry['new_query_latency']=percentiles([run[i]['duration_ms'] for run in runs for i,case in enumerate(all_cases) if case['corpus']==version])
    for a,b in zip(before,after):
        if a['rank']==1 and b['rank']!=1:summary['regressions'].append({'corpus':version,'input':a['input'],'expected':a['expected'],'old_first':a['first'],'new_first':b['first'],'new_rank':b['rank']})
summary['new_query_latency_all_1980']=percentiles([r['duration_ms'] for run in runs for r in run])
summary['unaligned_candidate_count_first_run']=sum(r['unaligned'] for r in runs[0])
summary['new_input_conversion_errors']=sum(q['status']!='0x00000000' for run in runs for q in run)
(out/'quality-results.json').write_text(json.dumps(summary,ensure_ascii=False,indent=2)+'\n',encoding='utf-8')
(out/'quality-cases.json').write_text(json.dumps(new_cases,ensure_ascii=False,indent=2)+'\n',encoding='utf-8')
print(json.dumps({'v1':summary['runs']['v1'],'v2_novel148':summary['runs']['v2']['novel148'],'new_query_latency_all_1980':summary['new_query_latency_all_1980'],'regressions':len(summary['regressions']),'variation':len(varied)},ensure_ascii=True))
