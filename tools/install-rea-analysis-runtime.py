"""Acquire the official portable Ghidra/JDK prerequisites; verify before extraction."""
import hashlib
import json
from pathlib import Path
import urllib.request
import zipfile
from concurrent.futures import ThreadPoolExecutor, as_completed
import time
import subprocess

ROOT = Path(__file__).resolve().parents[1] / 'artifacts/rea-20261021/install'
ROOT.mkdir(parents=True, exist_ok=True)
# The user's existing local proxy completed the official range probe; do not
# change Windows proxy settings or route any IME data through this downloader.
OPENER = urllib.request.build_opener(urllib.request.ProxyHandler({'https': 'http://127.0.0.1:7897'}))

def request(url, headers=None):
    return OPENER.open(urllib.request.Request(url, headers={'User-Agent': 'Mnemosyne-REA-investigation/1.0', **(headers or {})}), timeout=45)

def metadata(url, name):
    if (ROOT / name).exists():
        return json.loads((ROOT / name).read_text(encoding='utf-8'))
    with request(url) as response:
        value = json.load(response)
    (ROOT / name).write_text(json.dumps(value, ensure_ascii=False, indent=2), encoding='utf-8')
    return value

def acquire(url, name, expected, size):
    path = ROOT / name
    if not path.exists() or hashlib.file_digest(path.open('rb'), 'sha256').hexdigest() != expected:
        partial = path.with_suffix('.download')
        pieces = ROOT / (name + '.parts')
        pieces.mkdir(exist_ok=True)
        chunk_size = 1024 * 1024
        def part(index):
            start = index * chunk_size
            end = min(size, start + chunk_size) - 1
            target = pieces / str(index)
            if target.exists() and target.stat().st_size == end - start + 1:
                return index
            for attempt in range(4):
                try:
                    headers = pieces / f'{index}.headers'
                    output = pieces / f'{index}.partial'
                    run = subprocess.run(['curl.exe', '--proxy', 'http://127.0.0.1:7897', '--location', '--range', f'{start}-{end}', '--connect-timeout', '10', '--max-time', '55', '--silent', '--show-error', '--dump-header', str(headers), '--output', str(output), url], capture_output=True, timeout=60, creationflags=subprocess.CREATE_NO_WINDOW)
                    if run.returncode:
                        raise RuntimeError(run.stderr.decode('utf-8', errors='replace'))
                    if f'content-range: bytes {start}-{end}/{size}' not in headers.read_text(encoding='utf-8').lower():
                        raise RuntimeError(f'Unexpected range response {index}')
                    if output.stat().st_size != end - start + 1:
                        raise RuntimeError(f'Incomplete part {index}: {output.stat().st_size}')
                    output.replace(target)
                    return index
                except Exception as error:
                    print(json.dumps({'part': index, 'attempt': attempt + 1, 'error': str(error)[:220]}), flush=True)
                    if attempt == 3:
                        raise
                    time.sleep(attempt + 1)
        indices = range((size + chunk_size - 1) // chunk_size)
        with ThreadPoolExecutor(max_workers=12) as executor:
            for done, future in enumerate(as_completed([executor.submit(part, i) for i in indices]), 1):
                future.result()
                if done % 8 == 0:
                    print(json.dumps({'download': name, 'parts_done': done, 'parts': len(indices)}), flush=True)
        with partial.open('wb') as output:
            for i in indices:
                output.write((pieces / str(i)).read_bytes())
        actual = hashlib.file_digest(partial.open('rb'), 'sha256').hexdigest()
        if actual != expected:
            raise RuntimeError(f'Hash mismatch: {name}: {actual}')
        partial.replace(path)
    target = ROOT / 'runtime'
    target.mkdir(exist_ok=True)
    with zipfile.ZipFile(path) as archive:
        for item in archive.infolist():
            if not (target / item.filename).resolve().is_relative_to(target.resolve()):
                raise RuntimeError('Archive path escapes runtime')
        archive.extractall(target)
    print(json.dumps({'name': name, 'sha256': expected, 'source': url, 'verified': True}), flush=True)
    return {'name': name, 'sha256': expected, 'source': url, 'verified': True}

ghidra = metadata('https://api.github.com/repos/NationalSecurityAgency/ghidra/releases/tags/Ghidra_12.1.4_build', 'ghidra-release.json')
asset = next(a for a in ghidra['assets'] if a['name'].endswith('.zip'))
# Published release SHA-256 independently recorded on the official release page.
ghidra_hash = 'ddac49f903da9d5bac833e5cc79395098b9c33cfd3279be5f31bd00387d2d4db'
if asset.get('digest') and asset['digest'] != 'sha256:' + ghidra_hash:
    raise RuntimeError('Official Ghidra release metadata disagrees')
jdk = metadata('https://api.adoptium.net/v3/assets/latest/21/hotspot?architecture=x64&heap_size=normal&image_type=jdk&jvm_impl=hotspot&os=windows&vendor=eclipse', 'temurin-release.json')[0]
package = jdk['binary']['package']
print(json.dumps({'ghidra': asset['name'], 'ghidra_bytes': asset['size'], 'jdk': package['name'], 'jdk_bytes': package['size']}), flush=True)
results = [acquire(package['link'], package['name'], package['checksum'], package['size']), acquire(asset['browser_download_url'], asset['name'], ghidra_hash, asset['size'])]
runtime = ROOT / 'runtime'
identity = {'downloads': results, 'ghidra': str(next(runtime.glob('ghidra_12.1.4*'))), 'java': str(next(runtime.glob('jdk-*')))}
(ROOT / 'runtime-verified.json').write_text(json.dumps(identity, indent=2), encoding='utf-8')
print(json.dumps(identity), flush=True)
