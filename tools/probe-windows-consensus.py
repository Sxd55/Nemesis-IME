"""Explore fixed, target-independent split queries; never read personal tables."""
from pathlib import Path
from collections import Counter
import json, subprocess
ROOT=Path(__file__).resolve().parents[1]
OUT=ROOT/'artifacts/typing-fixes-20261022'
EXE=OUT/'before-windows-engine.exe'

def query(inputs,label):
    path=OUT/(label+'-inputs.txt');path.write_text('\n'.join(inputs)+'\n',encoding='utf-8')
    result=subprocess.run([str(EXE),str(path)],cwd=ROOT,stdout=subprocess.PIPE,stderr=subprocess.DEVNULL,check=True)
    (OUT/(label+'.jsonl')).write_bytes(result.stdout)
    return [json.loads(line) for line in result.stdout.decode('utf-8-sig').splitlines()]

def plan(row):
    raw=row['input']
    first=next((r for r in row['candidates'] if not r['remaining'] and r['pinyin']),None)
    if not first:return []
    syllables=first['pinyin'].split()
    # Only complete spelling with verifiable explicit syllable boundaries.
    if len(syllables)<4 or ''.join(syllables)!=raw:return []
    cuts=sorted({len(syllables[0]),sum(map(len,syllables[:len(syllables)//2]))})
    return [(raw[:cut],raw[cut:]) for cut in cuts]

inputs=['qingdengwochongxindenglu','feiduichengjiami','lingzhishizhengming','nizhunbeidehenchongfen',
        'qingbangwozhengliwenjian','jintianxiawukeyikaishi','womenmingtianzaishangliang',
        'zhegefangfafeichangshiyong','xinmimabunenggaosubieren','huanyingzaicilaidaozheli',
        'wozhejiubaogejieduan','kaishihuiy','dancchuangk','shisyul']
base=query(inputs,'consensus-base')
all_queries=list(dict.fromkeys(part for row in base for pair in plan(row) for part in pair))
parts={row['input']:row for row in query(all_queries,'consensus-parts')}
report=[]
for row in base:
    votes=Counter()
    for left,right in plan(row):
        a=next((r for r in parts[left]['candidates'] if not r['remaining']),None)
        b=next((r for r in parts[right]['candidates'] if not r['remaining']),None)
        if a and b:votes[a['text']+b['text']]+=1
    report.append({'raw':row['input'],'base':row['candidates'][0]['text'] if row['candidates'] else '',
                   'alternates':votes.most_common()})
(OUT/'consensus-options.json').write_text(json.dumps(report,ensure_ascii=False,indent=2)+'\n',encoding='utf-8')
print(json.dumps(report))
