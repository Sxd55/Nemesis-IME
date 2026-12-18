"""Synthetic typing/editing trace. No UI input and no personal storage access."""
from pathlib import Path
import argparse, hashlib, json, math, subprocess

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / 'artifacts/windows-experience-20261021'

def quantiles(values):
    values = sorted(values)
    return {name: values[max(0, math.ceil(len(values) * q) - 1)]
            for name, q in [('p50_ms', .5), ('p95_ms', .95), ('max_ms', 1)]}

def main():
    parser = argparse.ArgumentParser(__doc__)
    parser.add_argument('--exe', type=Path, required=True)
    parser.add_argument('--label', required=True)
    args = parser.parse_args()
    OUT.mkdir(exist_ok=True)
    # Development examples of complete typing, backspace/retype, and a repeated
    # display refresh, not expected Chinese answers or a quality corpus.
    raw_inputs = ['shurufazhendehenhaoyong', 'woshizgr', "xi'an", 'jttqhh', 'browser']
    trace = []
    for _ in range(3):
        for raw in raw_inputs:
            for length in range(1, len(raw) + 1):
                trace.append(('typing', raw[:length]))
            for length in range(len(raw) - 1, max(0, len(raw) - 5), -1):
                trace.append(('backspace', raw[:length]))
            for length in range(max(1, len(raw) - 4), len(raw) + 1):
                trace.append(('retype', raw[:length]))
            trace.extend([('same_input_refresh', raw)] * 3)
    inputs = OUT / f'editing-{args.label}-inputs.txt'
    inputs.write_text(''.join(raw + '\n' for _, raw in trace), encoding='utf-8')
    output = OUT / f'editing-{args.label}.jsonl'
    with output.open('wb') as log:
        subprocess.run([str(args.exe.resolve()), str(inputs.resolve())], cwd=ROOT,
                       stdout=log, stderr=subprocess.DEVNULL, check=True)
    rows = [json.loads(line) for line in output.read_text('utf-8').splitlines()]
    assert len(rows) == len(trace)
    assert all(row['status'] == '0x00000000' and row['input'] == raw
               for row, (_, raw) in zip(rows, trace))
    result = {'scope': 'Synthetic query trace; not keyboard-to-screen latency.',
              'exe_sha256': hashlib.sha256(args.exe.read_bytes()).hexdigest(),
              'queries': len(rows), 'errors': 0, 'all': quantiles([r['duration_ms'] for r in rows]),
              'cache_hits': sum(bool(r.get('cache_hit')) for r in rows),
              'phases': {phase: quantiles([row['duration_ms'] for row, (p, _) in zip(rows, trace) if p == phase])
                         for phase in dict.fromkeys(p for p, _ in trace)},
              'output': output.name, 'real_user_data_accessed': False}
    (OUT / f'editing-{args.label}-results.json').write_text(
        json.dumps(result, indent=2) + '\n', encoding='utf-8')
    print(json.dumps(result, indent=2))

if __name__ == '__main__':
    main()
