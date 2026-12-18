"""Describe failed candidate experiments; this is evidence, never a ranker."""
from pathlib import Path
import json

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT/'artifacts/typing-fixes-20261022'
def load(path):
    return json.loads(path.read_text('utf-8-sig'))
rows = [json.loads(line) for line in (OUT/'options-with-imm.jsonl').read_text('utf-8-sig').splitlines()]
known = load(ROOT/'artifacts/candidate-arrows-20261021/quality/quality-results.json')['regressions']
targets = {r['input']: r for r in known}
observations = []
for raw in dict.fromkeys(r['input'] for r in rows):
    modes = {r['mode']: r for r in rows if r['input'] == raw}
    item = {'input':raw, 'first105': modes[2]['words'][:1], 'first1024':modes[4]['words'][:1],
            'count105':len(modes[2]['words']), 'count1024':len(modes[4]['words']),
            'prediction_count':len(modes[5]['words']), 'prediction_correction_count':len(modes[6]['words']),
            'imm_required_bytes':modes.get(7,{}).get('required_bytes')}
    if raw in targets:
        expected = targets[raw]['expected']
        item['previously_seen_expected'] = expected
        item['expected_rank105_raw'] = next((i+1 for i,w in enumerate(modes[2]['words']) if w == expected),0)
        item['expected_rank1024_raw'] = next((i+1 for i,w in enumerate(modes[4]['words']) if w == expected),0)
    observations.append(item)

record = {
    'scope':'Previously seen synthetic failure investigation, not an independent accuracy benchmark. No SetResult, UI keys or input-history submission.',
    'probe_inputs':len(observations), 'public_service_rows':len(rows), 'observations':observations,
    'morphology_get_conversion_log':'morphology-getconversion.log',
    'tsf_search_get_function_provider_status':'0x80040503',
    'tsf_search_log':'search-provider-document-unsandboxed.log',
    'split_query_experiment':'consensus-options.json',
    'split_query_promoted':False, 'candidate_accuracy_fixed':False,
    'production_conversion_and_personal_memory_source_unchanged':True,
    'retired_decoder_restored':False, 'old_memory_migration_requested':False,
}
(OUT/'candidate-investigation.json').write_text(json.dumps(record,ensure_ascii=False,indent=2)+'\n',encoding='utf-8')
print(json.dumps({'inputs':len(observations),'rows':len(rows),'candidate_accuracy_fixed':False,
                  'known_targets':[{k:v for k,v in r.items() if k in ('input','expected_rank105_raw','expected_rank1024_raw')} for r in observations if 'previously_seen_expected' in r]}))
