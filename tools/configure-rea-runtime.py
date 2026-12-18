"""Limit the Codex runtime change to the already installed REA MCP entry."""
import copy
import json
from pathlib import Path
import re
import shutil
import sys
import tomllib

root = Path(__file__).resolve().parents[1]
runtime = json.loads((root / 'artifacts/rea-20261021/install/runtime-verified.json').read_text(encoding='utf-8'))
config = Path('C:/Users/24122/.codex/config.toml')
text = config.read_text(encoding='utf-8')
before = tomllib.loads(text)
assert 'rea' in before['mcp_servers']
env = dict(before['mcp_servers']['rea'].get('env', {}))
env.update(GHIDRA_INSTALL_DIR=runtime['ghidra'], JAVA_HOME=runtime['java'],
           REA_ANALYSIS_PROVIDER='ghidra', REA_GHIDRA_STARTUP_TIMEOUT_MS='900000')
section = '[mcp_servers.rea.env]\n' + ''.join(f'{key} = {json.dumps(value)}\n' for key, value in env.items())
pattern = r'(?ms)^\[mcp_servers\.rea\.env\]\s*\n.*?(?=^\[|\Z)'
if re.search(pattern, text):
    updated = re.sub(pattern, lambda match: section + '\n', text)
else:
    updated = text.rstrip() + '\n\n' + section
updated = re.sub(r'(?ms)(^\[mcp_servers\.rea\]\s*\n.*?)(?=^\[|\Z)',
                 lambda match: re.sub(r'^tool_timeout_sec\s*=\s*\d+', 'tool_timeout_sec = 960', match[1], flags=re.M), updated)
after = tomllib.loads(updated)
other_before, other_after = copy.deepcopy(before), copy.deepcopy(after)
other_before['mcp_servers'].pop('rea')
other_after['mcp_servers'].pop('rea')
assert other_before == other_after, 'Unrelated settings changed'
assert before['mcp_servers']['rea']['command'] == after['mcp_servers']['rea']['command']
assert before['mcp_servers']['rea']['args'] == after['mcp_servers']['rea']['args']
backup = config.with_suffix('.toml.rea-runtime-20261021.backup')
result = {'config': str(config), 'backup': str(backup), 'rea': after['mcp_servers']['rea'],
          'unrelated_settings_unchanged': True, 'applied': '--apply' in sys.argv}
if result['applied']:
    if not backup.exists():
        shutil.copyfile(config, backup)
    config.write_text(updated, encoding='utf-8')
output = root / ('artifacts/rea-20261021/install/runtime-config-' + ('applied' if result['applied'] else 'plan') + '.json')
output.write_text(json.dumps(result, ensure_ascii=False, indent=2), encoding='utf-8')
print(json.dumps(result, ensure_ascii=True))
