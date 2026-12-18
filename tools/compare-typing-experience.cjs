// Reproduce the 2026-10-21 isolated engine comparison; never reads user memory.
// The archived baseline is required and is never rebuilt or silently replaced.
const fs=require('node:fs');
const path=require('node:path');
const cp=require('node:child_process');
const crypto=require('node:crypto');
const root=path.resolve(__dirname,'..');
const options={baseline:'artifacts/typing-20261021/baseline/benchmark.exe',engine:'artifacts/typing-20261021/current/benchmark.exe',output:'artifacts/typing-20261021',lexicon:'tip_lex.dat'};
for(let i=2;i<process.argv.length;i+=2){const key=process.argv[i].replace(/^--/,'');if(!(key in options)||!process.argv[i+1])throw Error('Usage: node tools/compare-typing-experience.cjs [--baseline exe] [--engine exe] [--lexicon dat] [--output directory]');options[key]=process.argv[i+1];}
for(const key of Object.keys(options))options[key]=path.resolve(root,options[key]);
const hash=file=>crypto.createHash('sha256').update(fs.readFileSync(file)).digest('hex');
const corpora=[['v1','tests/corpora/heldout-v1.jsonl','e10071bcdb6fda4d978005f9fe36aee4543cf12f69c017095ea5ef3d0110402f',500],['v2','tests/corpora/heldout-v2.jsonl','e411f3a526fccc61178463e21c864a070c23a457cac6031cf0587cf24ca73e8a',160]];
const lexiconHash='ad1d675f5f5cf7dc3593ff903ee369536ace4f3bb488f2ef31edf35be9a15b24';
for(const key of ['baseline','engine','lexicon'])if(!fs.existsSync(options[key]))throw Error(`Missing ${key}: ${options[key]}; no automatic baseline rebuild is permitted.`);
if(hash(options.baseline)!=='90d56c573f0781bfa1c6b93cde841d0861455f2146ad227fad506b7f6d52fc2f')throw Error('Archived 2026.10.21 baseline executable identity mismatch.');
if(hash(options.lexicon)!==lexiconHash)throw Error('Original production lexicon changed; comparison rejected.');
const rows={};for(const [name,relative,expected,count]of corpora){const file=path.join(root,relative);if(hash(file)!==expected)throw Error(`Frozen ${name} corpus changed.`);rows[name]=fs.readFileSync(file,'utf8').trim().split(/\r?\n/).map(JSON.parse);if(rows[name].length!==count)throw Error(`${name} count mismatch`);}
const oldCases=new Set(rows.v1.map(x=>x.input+'\t'+x.expected));
const authorTypo=x=>x.category==='phrase_full'&&x.input==='jixuejiaoyu'&&x.expected==='继续教育';
if(rows.v2.filter(authorTypo).length!==1)throw Error('Author erratum identity mismatch.');
const valid=x=>!authorTypo(x),novel=x=>valid(x)&&!oldCases.has(x.input+'\t'+x.expected);
const stats=cases=>({n:cases.length,top1:cases.filter(x=>x.rank===1).length,top5:cases.filter(x=>x.rank>0&&x.rank<=5).length,top7:cases.filter(x=>x.rank>0&&x.rank<=7).length,found105:cases.filter(x=>x.rank>0).length});
const categories=cases=>Object.fromEntries([...new Set(cases.map(x=>x.category))].map(category=>[category,stats(cases.filter(x=>x.category===category))]));
fs.mkdirSync(options.output,{recursive:true});
const reports={},summary={schema:1,scope:'Synthetic engine-only diagnostic, no installed TIP/personal memory/network. V1 previously seen; V2 initial independent comparison is now observed regression. Entire frozen corpora and all raw 160 V2 results retained. One author-identified typo excluded without changing input/expected; novel148 also excludes 11 V1 overlaps. Timings are engine queries, not TSF end-to-end.',corpus_sha256:Object.fromEntries(corpora.map(([name,,expected])=>[name,expected])),lexicon_sha256:lexiconHash,excluded_v2:[{input:'jixuejiaoyu',expected:'继续教育',reason:'Author identified incorrect pinyin before inspecting any engine output; correct reading is ji xu jiao yu. Frozen data not edited.'}],runs:{}};
for(const [name,executable]of [['baseline',options.baseline],['current',options.engine]]){
    reports[name]={};summary.runs[name]={engine_sha256:hash(executable)};
    for(const corpus of ['v1','v2']){
        const tsv=path.join(options.output,`heldout-${corpus}.tsv`),reportPath=path.join(options.output,`${name}-${corpus}.json`);
        fs.writeFileSync(tsv,rows[corpus].map(x=>`${x.category}\t${x.input}\t${x.expected}\n`).join(''));
        // The archived benchmark uses narrow Win32 file APIs. Relative paths
        // keep the workspace's Chinese directory name out of its argv strings.
        cp.execFileSync(executable,[tsv,options.lexicon,reportPath].map(file=>path.relative(root,file)),{cwd:root,stdio:'inherit'});
        const report=JSON.parse(fs.readFileSync(reportPath,'utf8'));reports[name][corpus]=report;
        if(report.cases.length!==rows[corpus].length||!report.cases.every((x,i)=>['category','input','expected'].every(key=>x[key]===rows[corpus][i][key])))throw Error(`${name}/${corpus}: per-case identity/order mismatch`);
        summary.runs[name][`${corpus}_all`]=stats(report.cases);
        summary.runs[name][`${corpus}_categories`]=categories(corpus==='v2'?report.cases.filter(valid):report.cases);
        summary.runs[name][`${corpus}_queries`]=report.summary;summary.runs[name][`${corpus}_cold_ms`]=report.cold_ms;
        if(corpus==='v2'){summary.runs[name].v2_valid159=stats(report.cases.filter(valid));summary.runs[name].v2_novel148=stats(report.cases.filter(novel));}
    }
}
summary.transitions={};
for(const corpus of ['v1','v2']){
    const before=reports.baseline[corpus].cases,after=reports.current[corpus].cases;
    const regressions=after.filter((x,i)=>before[i].rank===1&&x.rank!==1).map(x=>({category:x.category,input:x.input,expected:x.expected,first:x.first,rank:x.rank}));
    summary.transitions[corpus]={top1_regressions:regressions.length,top1_improvements:after.filter((x,i)=>before[i].rank!==1&&x.rank===1).length,regression_cases:regressions};
}
summary.current_source_sha256=Object.fromEntries(['Lexicon.cpp','Lexicon.h','PinyinEngine.cpp','PinyinEngine.h','LocalMemoryStore.h','sentence-model.h','SentenceModelData.inc'].map(f=>[f,hash(path.join(root,f))]));
fs.writeFileSync(path.join(options.output,'comparison.json'),JSON.stringify(summary,null,2)+'\n');
console.log(JSON.stringify({baseline:summary.runs.baseline.v2_valid159,current:summary.runs.current.v2_valid159,novel148:summary.runs.current.v2_novel148,transitions:summary.transitions},null,2));
