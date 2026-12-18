#!/usr/bin/env python3
"""Read-only promotion gate; never copies dictionary data or edits expectations."""
from collections import Counter, defaultdict
import argparse
import hashlib
import json
from pathlib import Path


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def assess(baseline, candidate, development='unknown', minimum=500, budget_ms=8.0):
    reasons = []
    left, right = baseline.get('cases', []), candidate.get('cases', [])
    identity = lambda row: (row['category'], row['input'], row['expected'])
    if not left or [identity(row) for row in left] != [identity(row) for row in right]:
        return {'eligible': False, 'reasons': ['evaluation_cases_or_order_mismatch']}
    if len(right) < minimum:
        reasons.append('insufficient_independent_cases')
    if development != 'pass':
        reasons.append('development_regression_' + development)
    def metrics(cases):
        summary = Counter()
        for row in cases:
            rank = row.get('rank', 0)
            summary['cases'] += 1
            summary['top1'] += rank == 1
            summary['top5'] += 0 < rank <= 5
            summary['top7'] += 0 < rank <= 7
            summary['found105'] += 0 < rank <= 105
        return {key: summary[key] for key in ('cases', 'top1', 'top5', 'top7', 'found105')}
    before, after = metrics(left), metrics(right)
    for key in ('top1', 'top5', 'top7', 'found105'):
        if after[key] < before[key]:
            reasons.append('overall_' + key + '_regressed')
    categories = {}
    for category in sorted({row['category'] for row in right}):
        prior = metrics([row for row in left if row['category'] == category])
        current = metrics([row for row in right if row['category'] == category])
        categories[category] = {'baseline': prior, 'candidate': current}
        for key in ('top1', 'top5'):
            if current[key] < prior[key]:
                reasons.append(category + '_' + key + '_regressed')
    timing = candidate.get('summary', {}).get('all_queries_p95_ms')
    if timing is None:
        reasons.append('full_query_timing_unavailable')
    elif timing > budget_ms:
        reasons.append('engine_p95_budget_exceeded')
    payload = json.dumps([identity(row) for row in right], ensure_ascii=False, separators=(',', ':')).encode('utf-8')
    return {'eligible': not reasons, 'reasons': reasons, 'case_set_sha256': hashlib.sha256(payload).hexdigest(),
            'baseline': before, 'candidate': after, 'categories': categories,
            'candidate_all_queries_p95_ms': timing, 'engine_budget_ms': budget_ms,
            'development_status': development,
            'limitations': ['Synthetic local corpus, not a commercial-IME comparison',
                            'Gate acceptance still requires source/license, development and host review',
                            'Timing is engine collection, not keyboard-to-render TSF latency',
                            'No dictionary deployment, promotion or training occurs in this tool']}


if __name__ == '__main__':
    parser = argparse.ArgumentParser(__doc__)
    parser.add_argument('--baseline', type=Path, required=True)
    parser.add_argument('--candidate', type=Path, required=True)
    parser.add_argument('--candidate-build', type=Path, required=True)
    parser.add_argument('--development-status', choices=('pass', 'fail', 'unknown'), default='unknown')
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    baseline = json.loads(args.baseline.read_text(encoding='utf-8'))
    candidate = json.loads(args.candidate.read_text(encoding='utf-8'))
    build = json.loads(args.candidate_build.read_text(encoding='utf-8'))
    result = assess(baseline, candidate, args.development_status)
    if candidate.get('word_count') != build['word_count']:
        result['eligible'] = False; result['reasons'].append('candidate_build_word_count_mismatch')
    for name, item in build['files'].items():
        path = args.candidate_build.parent / name
        if not path.is_file() or sha(path) != item['sha256']:
            result['eligible'] = False; result['reasons'].append('candidate_artifact_hash_mismatch:' + name)
    result['inputs'] = {name: {'file': str(path), 'sha256': sha(path)} for name, path in (
        ('baseline_report', args.baseline), ('candidate_report', args.candidate), ('candidate_build', args.candidate_build))}
    result['candidate_artifacts'] = build['files']
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(result, ensure_ascii=False, indent=2) + '\n', encoding='utf-8')
    print(json.dumps({'eligible': result['eligible'], 'reasons': result['reasons'],
                      'baseline': result.get('baseline'), 'candidate': result.get('candidate')}, ensure_ascii=False))
    raise SystemExit(0 if result['eligible'] else 1)
