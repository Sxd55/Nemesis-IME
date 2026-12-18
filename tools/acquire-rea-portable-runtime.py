"""Fetch pinned, hash-verified portable prerequisites into this investigation only."""
from concurrent.futures import ThreadPoolExecutor, as_completed
import hashlib
import json
from pathlib import Path
import re
import shutil
import subprocess
import threading
import time
import zipfile

ROOT = Path(__file__).resolve().parents[1] / 'artifacts/rea-20261021/install'
JOBS = [
    {
        'name': 'microsoft-jdk-21.0.12.1-windows-x64.zip',
        'url': 'https://aka.ms/download-jdk/microsoft-jdk-21.0.12.1-windows-x64.zip',
        'official': 'https://learn.microsoft.com/en-us/java/openjdk/download',
        'size': 201096952,
        'sha256': '192441a9d27da813bada974bb88b4cf64d37a9589ed37f204374d411ca5ce07f',
        'probes': [('msjdk-proxy-probe.bin', 'msjdk-proxy-headers.txt', 0),
                   ('msjdk-second-probe.bin', 'msjdk-second-headers.txt', 1)],
    },
    {
        'name': 'ghidra_12.1.4_PUBLIC_20260921.zip',
        'url': 'https://api.github.com/repos/NationalSecurityAgency/ghidra/releases/assets/579530646?download=1',
        'official': 'https://github.com/NationalSecurityAgency/ghidra/releases/tag/Ghidra_12.1.4_build',
        'size': 569649598,
        'sha256': 'ddac49f903da9d5bac833e5cc79395098b9c33cfd3279be5f31bd00387d2d4db',
        'workers': 2,
        'timeout': 90,
        'probes': [('ghidra-mirror-probe.bin', 'ghidra-mirror-headers.txt', 0),
                   ('sf-proxy-probe.bin', 'sf-proxy-headers.txt', 1),
                   ('ghidra-ghproxy.probe', 'ghidra-ghproxy.headers', 2),
                   ('ghidra-urllib.probe', 'ghidra-urllib.headers', 4),
                   ('retry-api.probe', 'retry-api.headers', 8),
                   ('retry-openssl.probe', 'retry-openssl.headers', 9),
                   ('cdn-proxy.probe', 'cdn-proxy.headers', 10)],
    },
]


def say(value):
    print(json.dumps(value, ensure_ascii=False), flush=True)


def valid_prefix(data, header, start, end, total):
    """Only keep a prefix belonging to the exact requested HTTP range."""
    if not data.exists() or not header.exists():
        return False
    values = re.findall(r'^content-range:\s*bytes (\d+)-(\d+)/(\d+)\s*$',
                        header.read_text(encoding='utf-8', errors='replace'), re.M | re.I)
    return (bool(values) and tuple(map(int, values[-1])) == (start, end, total)
            and 0 < data.stat().st_size <= end - start + 1)


def acquire(job):
    path = ROOT / job['name']
    record_path = ROOT / (job['name'] + '.verified.json')
    if path.exists() and record_path.exists():
        with path.open('rb') as stream:
            if hashlib.file_digest(stream, 'sha256').hexdigest() == job['sha256']:
                return json.loads(record_path.read_text(encoding='utf-8'))
    pieces = ROOT / (job['name'] + '.verified-parts')
    pieces.mkdir(exist_ok=True)
    block = 1024 * 1024
    for data, headers, index in job['probes']:
        start, end = index * block, min(job['size'], (index + 1) * block) - 1
        source = ROOT / data
        header = ROOT / headers
        if source.exists() and header.exists() and source.stat().st_size == end - start + 1:
            if f'content-range: bytes {start}-{end}/{job["size"]}' in header.read_text(encoding='utf-8').lower():
                shutil.copyfile(source, pieces / str(index))

    # Reuse valid bytes from earlier timed-out transfers. These are provisional;
    # nothing is extracted or executed until the assembled archive SHA256 passes.
    for index in range((job['size'] + block - 1) // block):
        start, end = index * block, min(job['size'], (index + 1) * block) - 1
        prior, header = pieces / f'{index}.partial', pieces / f'{index}.headers'
        prefix = pieces / f'{index}.prefix'
        if (not (pieces / str(index)).exists()
                and valid_prefix(prior, header, start, end, job['size'])
                and (not prefix.exists() or prior.stat().st_size > prefix.stat().st_size)):
            shutil.copyfile(prior, prefix)

    url = job['url']
    if job['name'].startswith('ghidra'):
        # Signed CDN links expire. Obtain a fresh one once per resumed run,
        # without redownloading any complete archive parts or printing its token.
        redirect_header = ROOT / 'runtime-cdn-current.headers'
        result = subprocess.run([
            'curl.exe', '--proxy', 'http://127.0.0.1:7897', '--location',
            '--header', 'Accept: application/octet-stream', '--connect-timeout', '10',
            '--max-time', '40', '--silent', '--show-error', '--range', '0-0',
            '--dump-header', str(redirect_header), '--output', str(ROOT / 'runtime-cdn-current.probe'),
            job['url'] + '&rea_retry=' + str(time.time_ns()),
        ], capture_output=True, timeout=45, creationflags=subprocess.CREATE_NO_WINDOW)
        redirects = re.findall(r'^location:\s*(https://release-assets\.githubusercontent\.com/[^\r\n]+)',
                               redirect_header.read_text(encoding='utf-8'), re.M | re.I)
        if result.returncode != 0 or not redirects:
            raise RuntimeError('Could not acquire a fresh official CDN URL: ' +
                               result.stderr.decode('utf-8', errors='replace')[:200])
        url = redirects[-1]
    stop = threading.Event()
    progress_lock = threading.Lock()
    started = time.monotonic()
    progress = {'new_bytes': 0, 'completed': 0}

    def part(index):
        start, end = index * block, min(job['size'], (index + 1) * block) - 1
        target = pieces / str(index)
        if target.exists() and target.stat().st_size == end - start + 1:
            return
        prefix = pieces / f'{index}.prefix'
        last_error = ''
        timeout = job.get('timeout', 40)
        for attempt in range(8):
            if stop.is_set():
                return
            have = prefix.stat().st_size if prefix.exists() else 0
            if have == end - start + 1:
                prefix.replace(target)
                return
            resume_start = start + have
            output, header = pieces / f'{index}.tail', pieces / f'{index}.tail-headers'
            args = ['curl.exe', '--proxy', 'http://127.0.0.1:7897', '--location',
                    '--connect-timeout', '10', '--max-time', str(timeout), '--silent', '--show-error',
                    '--range', f'{resume_start}-{end}', '--dump-header', str(header),
                    '--output', str(output), url]
            if 'api.github.com/' in url:
                args[1:1] = ['--header', 'Accept: application/octet-stream']
            result = subprocess.run(args, capture_output=True, timeout=timeout + 5,
                                    creationflags=subprocess.CREATE_NO_WINDOW)
            last_error = result.stderr.decode('utf-8', errors='replace')[:200]
            if valid_prefix(output, header, resume_start, end, job['size']):
                added = output.stat().st_size
                with prefix.open('ab') as stream:
                    stream.write(output.read_bytes())
                output.unlink()
                with progress_lock:
                    progress['new_bytes'] += added
                if prefix.stat().st_size == end - start + 1:
                    prefix.replace(target)
                    return
            say({'file': job['name'], 'part': index, 'attempt': attempt + 1,
                 'preserved_bytes': prefix.stat().st_size if prefix.exists() else 0,
                 'error': last_error or 'range/length mismatch'})
        stop.set()
        raise RuntimeError(f'{job["name"]} part {index}: {last_error}')

    count = (job['size'] + block - 1) // block
    executor = ThreadPoolExecutor(max_workers=job.get('workers', 6))
    futures = [executor.submit(part, i) for i in range(count)]
    try:
        for done, future in enumerate(as_completed(futures), 1):
            future.result()
            if done % 2 == 0:
                say({'file': job['name'], 'parts_done': done, 'parts_total': count,
                     'new_bytes': progress['new_bytes'], 'elapsed': round(time.monotonic() - started, 1)})
    finally:
        # Cancel queued work after failure instead of waiting for every remaining download.
        executor.shutdown(wait=True, cancel_futures=True)

    with path.with_suffix('.assembled').open('wb') as output:
        for i in range(count):
            output.write((pieces / str(i)).read_bytes())
    assembled = path.with_suffix('.assembled')
    with assembled.open('rb') as stream:
        digest = hashlib.file_digest(stream, 'sha256').hexdigest()
    if digest != job['sha256']:
        raise RuntimeError(f'Full archive SHA256 mismatch: {job["name"]}: {digest}')
    assembled.replace(path)
    runtime = ROOT / 'runtime'
    runtime.mkdir(exist_ok=True)
    with zipfile.ZipFile(path) as archive:
        for item in archive.infolist():
            if not (runtime / item.filename).resolve().is_relative_to(runtime.resolve()):
                raise RuntimeError('Archive path escapes runtime')
        archive.extractall(runtime)
    record = {key: job[key] for key in ('name', 'url', 'official', 'size', 'sha256')}
    record['verified'] = True
    (ROOT / (job['name'] + '.verified.json')).write_text(json.dumps(record, indent=2), encoding='utf-8')
    say(record)
    return record


if __name__ == '__main__':
    with ThreadPoolExecutor(max_workers=2) as executor:
        results = list(executor.map(acquire, JOBS))
    runtime = ROOT / 'runtime'
    identity = {
        'downloads': results,
        'ghidra': str(next(runtime.glob('ghidra_12.1.4*'))),
        'java': str(next(runtime.glob('jdk-21*'))),
    }
    (ROOT / 'runtime-verified.json').write_text(json.dumps(identity, indent=2), encoding='utf-8')
    say(identity)
