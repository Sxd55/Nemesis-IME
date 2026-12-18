"""Run isolated frozen diagnostic comparisons; never loads personal memory."""
from pathlib import Path
import argparse
import collections
import hashlib
import json
import subprocess

ROOT = Path(__file__).resolve().parents[1]
CORPUS_SHA = 'e10071bcdb6fda4d978005f9fe36aee4543cf12f69c017095ea5ef3d0110402f'

def main():
    parser = argparse.ArgumentParser(__doc__)
    parser.add_argument('--baseline', type=Path, default=ROOT / 'artifacts/quality-next/baseline.exe')
    parser.add_argument('--engine', type=Path, default=ROOT / 'artifacts/quality-next/benchmark.exe')
    parser.add_argument('--lexicon', type=Path, default=ROOT / 'tip_lex.dat')
    parser.add_argument('--candidate-lexicon', type=Path)
    parser.add_argument('--output', type=Path, default=ROOT / 'artifacts/quality-reproduction')
    args = parser.parse_args()
    corpus = ROOT / 'tests/corpora/heldout-v1.jsonl'
    if hashlib.sha256(corpus.read_bytes()).hexdigest() != CORPUS_SHA:
        raise SystemExit('Frozen corpus changed; comparison rejected.')
    rows = [json.loads(line) for line in corpus.read_text('utf-8').splitlines()]
    if len(rows) != 500:
        raise SystemExit('Expected all 500 cases, including misses.')
    args.output.mkdir(parents=True, exist_ok=True)
    tsv = args.output.resolve() / 'heldout-v1.tsv'
    tsv.write_text(''.join(f"{r['category']}\t{r['input']}\t{r['expected']}\n" for r in rows), encoding='utf-8')
    runs = [('baseline', args.baseline, args.lexicon), ('current', args.engine, args.lexicon)]
    if args.candidate_lexicon:
        runs.append(('candidate_lexicon', args.engine, args.candidate_lexicon))
    result = {'schema': 1, 'corpus_sha256': CORPUS_SHA,
              'scope': 'Authored synthetic diagnostic; not representative commercial accuracy or TSF end-to-end latency.', 'runs': {}}
    for label, executable, lexicon in runs:
        executable, lexicon = executable.resolve(), lexicon.resolve()
        if not executable.is_file() or not lexicon.is_file():
            raise SystemExit(f'Missing {executable} or {lexicon}; archived baseline cannot be silently replaced with current code.')
        report = args.output.resolve() / f'{label}.json'
        subprocess.run([str(executable), str(tsv), str(lexicon), str(report)], cwd=ROOT, check=True)
        data = json.loads(report.read_text('utf-8'))
        if [(r['category'], r['input'], r['expected']) for r in data['cases']] != [(r['category'], r['input'], r['expected']) for r in rows]:
            raise SystemExit('Report case identity/order mismatch.')
        groups = collections.defaultdict(list)
        for row in data['cases']:
            groups[row['category']].append(row)
        result['runs'][label] = {
            'engine_sha256': hashlib.sha256(executable.read_bytes()).hexdigest(),
            'lexicon_sha256': hashlib.sha256(lexicon.read_bytes()).hexdigest(),
            'summary': data['summary'], 'cold_ms': data['cold_ms'],
            'categories': {key: {'n': len(group), 'top1': sum(r['rank'] == 1 for r in group),
                                 'top5': sum(0 < r['rank'] <= 5 for r in group)} for key, group in groups.items()}}
    (args.output / 'comparison.json').write_text(json.dumps(result, ensure_ascii=False, indent=2) + '\n', encoding='utf-8')

if __name__ == '__main__':
    main()
