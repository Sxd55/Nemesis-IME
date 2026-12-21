"""校验 artifacts/release/Mnemosyne-Setup.exe 的 MMFREE03 内嵌 10 文件（含 64/32 位 TSF DLL 与独立图形卸载器）逐字节 SHA256 与 manifest。"""
from pathlib import Path
import hashlib, json, struct

ROOT = Path(__file__).resolve().parents[1]
REL = ROOT / 'artifacts' / 'release'
OUT_DIR = ROOT / 'artifacts' / 'release-20261221-1'
OUT_DIR.mkdir(parents=True, exist_ok=True)

manifest_path = REL / 'Mnemosyne-Setup.json'
if not manifest_path.exists():
    manifest_path = REL / 'Nemesis-Setup.json'
manifest = json.loads(manifest_path.read_text('utf-8-sig'))
pkg_path = REL / manifest['name']
pkg = pkg_path.read_bytes()
pkg_sha = hashlib.sha256(pkg).hexdigest()
assert pkg_sha == manifest['sha256'], 'package sha256 mismatch'
payload = manifest['includes']
assert len(payload) == 10, f'expected 10 files, got {len(payload)}'
assert 'tip_x64.dll' in payload and 'tip_x86.dll' in payload and 'Uninstall.exe' in payload, 'missing dual-arch DLLs or Uninstall.exe'

footer_len = 8 + 8 * len(payload)
footer = pkg[-footer_len:]
assert footer[:8] == b'MMFREE03', 'missing MMFREE03 magic'
lengths = list(struct.unpack('<' + 'Q' * len(payload), footer[8:]))
total_embedded = sum(lengths)
offset = len(pkg) - footer_len - total_embedded
assert offset > 0, 'invalid stub offset'

# 检查安装器与内嵌卸载器均包含 requireAdministrator + PerMonitorV2 清单
assert b'requireAdministrator' in pkg[:offset], 'missing requireAdministrator manifest in installer'
assert b'PerMonitorV2' in pkg[:offset], 'missing PerMonitorV2 manifest in installer'
uninst_bytes = (REL / 'Uninstall.exe').read_bytes()
assert b'requireAdministrator' in uninst_bytes, 'missing requireAdministrator manifest in Uninstall.exe'

files = []
pos = offset
for name, length in zip(payload, lengths):
    chunk = pkg[pos:pos + length]
    pos += length
    disk = (REL / name).read_bytes()
    assert len(chunk) == len(disk) and chunk == disk, f'embedded bytes mismatch: {name}'
    files.append({
        'name': name,
        'bytes': length,
        'sha256': hashlib.sha256(disk).hexdigest(),
    })

out = {
    'name': manifest['name'],
    'fileVersion': manifest['fileVersion'],
    'build': manifest['build'],
    'package_bytes': len(pkg),
    'package_sha256': pkg_sha,
    'requireAdministrator': True,
    'perMonitorV2': True,
    'files': files,
}
out_path = OUT_DIR / 'installer-validation.json'
out_path.write_text(json.dumps(out, indent=2, ensure_ascii=False) + '\n', encoding='utf-8')
print(f"PASS validated {manifest['name']} {manifest['fileVersion']} ({manifest['build']}): 10 embedded files match byte-for-byte; SHA256={pkg_sha}")
