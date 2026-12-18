"""Read verified PE bytes for query keys and locate matching literal GUIDs.

Static research only: no DLL load, process attach, personal data, or writes to
Windows files. RVAs identify this captured build and are never callable APIs.
"""
from pathlib import Path
import hashlib
import json
import struct
import uuid

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / 'artifacts/candidate-accuracy-20261022'


class Image:
    def __init__(self, metadata):
        self.meta = json.loads(metadata.read_text('utf-8-sig'))
        self.path = Path(self.meta['target'])
        self.data = self.path.read_bytes()
        self.digest = hashlib.sha256(self.data).hexdigest()
        assert self.digest == self.meta['target_sha256'], self.path
        pe = struct.unpack_from('<I', self.data, 0x3c)[0]
        assert self.data[pe:pe + 4] == b'PE\0\0'
        count = struct.unpack_from('<H', self.data, pe + 6)[0]
        opt = struct.unpack_from('<H', self.data, pe + 20)[0]
        self.sections = []
        for i in range(count):
            at = pe + 24 + opt + i * 40
            self.sections.append(struct.unpack_from('<IIII', self.data, at + 8))

    def offset(self, rva):
        for virtual_size, start, size, offset in self.sections:
            if start <= rva < start + size:
                return offset + rva - start
        raise ValueError(hex(rva))

    def rva(self, offset):
        for virtual_size, start, size, begin in self.sections:
            if begin <= offset < begin + size:
                return start + offset - begin
        return None


sources = [ROOT / 'artifacts/rea-20261021/symbols' / (n + '.json')
           for n in ['ChsPinyinDS', 'ChsIME']]
sources += [OUT / 'symbols' / (n + '.json')
            for n in ['ChsEM', 'mtf', 'Windows.Globalization', 'ChsAdvancedDS']]
images = [Image(p) for p in sources]
keys = []
for rva in [0x88338, 0x883b8, 0x88428, 0x88450, 0x884f8, 0x88598, 0x88638]:
    at = images[0].offset(rva)
    raw = images[0].data[at:at + 16]
    matches = []
    for image in images:
        start = 0
        while (found := image.data.find(raw, start)) >= 0:
            address = image.rva(found)
            matches.append({'module': image.path.name,
                            'file_offset': hex(found),
                            'rva': hex(address) if address is not None else None})
            start = found + 1
    keys.append({'pinyin_rva': hex(rva), 'guid': str(uuid.UUID(bytes_le=raw)),
                 'raw': raw.hex(), 'matches': matches})
record = {'scope': __doc__, 'modules': [
    {'path': str(i.path), 'sha256': i.digest} for i in images], 'keys': keys}
output = OUT / 'pinyin-query-keys.json'
output.write_text(json.dumps(record, indent=2) + '\n', encoding='utf-8')
print(json.dumps(keys, indent=2))
