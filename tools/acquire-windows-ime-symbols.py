"""Read CodeView identities and Microsoft's public symbol records, without loading targets."""
import hashlib
import json
from pathlib import Path
import struct
import subprocess
import uuid

ROOT = Path(__file__).resolve().parents[1] / 'artifacts/rea-20261021/symbols'
ROOT.mkdir(exist_ok=True)
TARGETS = [Path('C:/Windows/System32/InputMethod') / item for item in
           ['CHS/ChsPinyinDS.dll', 'SHARED/ChxUserDictDS.dll', 'CHS/ChsIME.exe']]


def u16(data, at):
    return struct.unpack_from('<H', data, at)[0]


def u32(data, at):
    return struct.unpack_from('<I', data, at)[0]


def streams(data):
    if not data.startswith(b'Microsoft C/C++ MSF 7.00\r\n\x1aDS\0\0\0'):
        raise ValueError('Not an MSF 7 PDB')
    block, directory_size, map_block = u32(data, 32), u32(data, 44), u32(data, 52)
    if block not in (512, 1024, 2048, 4096, 8192) or directory_size > len(data):
        raise ValueError('Invalid PDB directory')
    count = (directory_size + block - 1) // block
    indices = struct.unpack_from(f'<{count}I', data, map_block * block)
    directory = b''.join(data[i * block:(i + 1) * block] for i in indices)[:directory_size]
    n = u32(directory, 0)
    sizes = struct.unpack_from(f'<{n}I', directory, 4)
    cursor, result = 4 + n * 4, []
    for size in sizes:
        count = 0 if size == 0xffffffff else (size + block - 1) // block
        indices = struct.unpack_from(f'<{count}I', directory, cursor)
        cursor += count * 4
        result.append(None if size == 0xffffffff else
                      b''.join(data[i * block:(i + 1) * block] for i in indices)[:size])
    return result


def inspect(target):
    data = target.read_bytes()
    pe = u32(data, 0x3c)
    sections_at = pe + 24 + u16(data, pe + 20)
    sections = []
    for i in range(u16(data, pe + 6)):
        at = sections_at + i * 40
        sections.append({'name': data[at:at + 8].rstrip(b'\0').decode('ascii'), 'rva': u32(data, at + 12)})
    record_at = data.find(b'RSDS')
    if record_at < 0:
        raise ValueError(f'No CodeView record: {target.name}')
    guid = uuid.UUID(bytes_le=data[record_at + 4:record_at + 20])
    age = u32(data, record_at + 20)
    name = data[record_at + 24:].split(b'\0', 1)[0].decode('utf-8').replace('\\', '/').split('/')[-1]
    key = guid.hex.upper() + format(age, 'X')
    url = f'https://msdl.microsoft.com/download/symbols/{name}/{key}/{name}'
    output = ROOT / name
    result = subprocess.run(['curl.exe', '--proxy', 'http://127.0.0.1:7897', '--location',
                             '--connect-timeout', '8', '--max-time', '50', '--max-filesize', '31457280',
                             '--silent', '--show-error', '--dump-header', str(ROOT / (name + '.headers')),
                             '--output', str(output), '--write-out', '%{http_code}', url],
                            capture_output=True, timeout=55, creationflags=subprocess.CREATE_NO_WINDOW)
    item = {'target': str(target), 'target_sha256': hashlib.sha256(data).hexdigest(),
            'codeview_offset': record_at, 'pdb_name': name, 'guid': str(guid), 'age': age,
            'url': url, 'curl_exit': result.returncode, 'http_status': result.stdout.decode('ascii'),
            'error': result.stderr.decode('utf-8', errors='replace')[:500], 'symbols': []}
    if result.returncode == 0 and item['http_status'] == '200':
        pdb = output.read_bytes()
        directory = streams(pdb)
        info, dbi = directory[1], directory[3]
        pdb_guid, pdb_age = uuid.UUID(bytes_le=info[12:28]), u32(info, 8)
        item.update(pdb_sha256=hashlib.sha256(pdb).hexdigest(), size=len(pdb),
                    pdb_guid=str(pdb_guid), pdb_info_age=pdb_age, pdb_dbi_age=u32(dbi, 8),
                    pdb_identity_matches=pdb_guid == guid and pdb_age == age,
                    guid_and_dbi_age_match=pdb_guid == guid and u32(dbi, 8) == age)
        # Public symbol stripping can leave Info and DBI ages different. Preserve
        # both observations; do not label this an exact full PDB identity match.
        if not item['guid_and_dbi_age_match']:
            (ROOT / (target.stem + '.json')).write_text(json.dumps(item, indent=2), encoding='utf-8')
            raise ValueError('Downloaded PDB GUID/DBI age does not match PE declaration')
        symbols = directory[u16(dbi, 20)]
        cursor = 0
        while cursor + 4 <= len(symbols):
            length, kind = u16(symbols, cursor), u16(symbols, cursor + 2)
            if length < 2 or cursor + length + 2 > len(symbols):
                raise ValueError('Invalid CodeView symbol record')
            payload = symbols[cursor + 4:cursor + length + 2]
            if kind == 0x110e and len(payload) >= 11:  # S_PUB32
                offset, section = u32(payload, 4), u16(payload, 8)
                rva = sections[section - 1]['rva'] + offset if 0 < section <= len(sections) else None
                item['symbols'].append({'name': payload[10:].split(b'\0', 1)[0].decode('utf-8', errors='replace'),
                                        'section': section, 'offset': offset, 'rva': hex(rva) if rva is not None else None})
            cursor += length + 2
    (ROOT / (target.stem + '.json')).write_text(json.dumps(item, ensure_ascii=False, indent=2), encoding='utf-8')
    print(json.dumps({k: v for k, v in item.items() if k != 'symbols'}), flush=True)
    print(json.dumps({'target': target.name, 'public_symbols': len(item['symbols'])}), flush=True)
    return item


if __name__ == '__main__':
    results = [inspect(target) for target in TARGETS]
    (ROOT / 'manifest.json').write_text(json.dumps([{k: v for k, v in i.items() if k != 'symbols'} for i in results],
                                                ensure_ascii=False, indent=2), encoding='utf-8')
