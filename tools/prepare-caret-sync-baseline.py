"""Keep a reproducible copy of the seven failing caret behaviors and old production source."""
import hashlib
import json
from pathlib import Path

root = Path(__file__).resolve().parents[1]
baseline = root / 'artifacts/rea-20261021/caret-sync/baseline'
fixture = (root / 'tests/native-commit-transactions.cpp').read_text(encoding='utf-8')
fixture = fixture.replace('#include "../CandidateWindow.h"', '#include "CandidateWindow.h"')
fixture = fixture.replace('#include "../TextService.h"', '#include "TextService.h"')
fixture = fixture.replace('#include "../TextService.cpp"', '#include "TextService.cpp"')
test = (root / 'tests/native-composition-editing.cpp').read_text(encoding='utf-8')
test = test.replace('#include "native-commit-transactions.cpp"', '#include "frozen-commit-fixture.cpp"')
for name, content in [('frozen-commit-fixture.cpp', fixture), ('frozen-editing-52.cpp', test)]:
    target = baseline / name
    if not target.exists():
        target.write_text(content, encoding='utf-8')
records = {p.name: hashlib.sha256(p.read_bytes()).hexdigest() for p in baseline.glob('*') if p.is_file()}
(baseline / 'source-hashes.json').write_text(json.dumps(records, indent=2), encoding='utf-8')
print(json.dumps(records))
