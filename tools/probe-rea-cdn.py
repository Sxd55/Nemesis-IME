"""Small, bounded probes of the official artifact CDN; never execute downloads."""
from concurrent.futures import ThreadPoolExecutor
import json
from pathlib import Path
import re
import subprocess

root = Path(__file__).resolve().parents[1] / 'artifacts/rea-20261021/install'
headers = (root / 'retry-api.headers').read_text(encoding='utf-8')
url = re.findall(r'^location:\s*(https://release-assets\.githubusercontent\.com/[^\r\n]+)', headers, re.M | re.I)[-1]

def probe(mode):
    args = ['curl.exe', '--proxy', '' if mode == 'direct' else 'http://127.0.0.1:7897',
            '--connect-timeout', '8', '--max-time', '30', '--silent', '--show-error',
            '--range', '10485760-11534335', '--dump-header', str(root / f'cdn-{mode}.headers'),
            '--output', str(root / f'cdn-{mode}.probe'), '--write-out',
            'status=%{http_code} bytes=%{size_download} dns=%{time_namelookup} connect=%{time_connect} tls=%{time_appconnect} ttfb=%{time_starttransfer} total=%{time_total} speed=%{speed_download}', url]
    result = subprocess.run(args, capture_output=True, timeout=35, creationflags=subprocess.CREATE_NO_WINDOW)
    value = {'mode': mode, 'exit': result.returncode, 'timing': result.stdout.decode('utf-8', errors='replace'),
             'error': result.stderr.decode('utf-8', errors='replace')[:500]}
    (root / f'cdn-{mode}.json').write_text(json.dumps(value, indent=2), encoding='utf-8')
    print(json.dumps(value), flush=True)

with ThreadPoolExecutor(max_workers=2) as executor:
    list(executor.map(probe, ['direct', 'proxy']))
