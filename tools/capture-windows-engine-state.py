from pathlib import Path
import hashlib,json,sys,re
from datetime import datetime,timezone
root=Path(__file__).resolve().parents[1];out=root/'artifacts/windows-engine-20261021'
installed=Path('C:/Users/24122/AppData/Local/MMfreeIME')
def sha(p):return hashlib.sha256(p.read_bytes()).hexdigest()
data={'captured_utc':datetime.now(timezone.utc).isoformat(),'files':{str(installed/n):sha(installed/n) for n in ['tip_x64.dll','MMfreeSetup.exe','MMfreeWebUI.exe','cand_web.html','tip_lex.dat']},'options':{}}
with (installed/'tip_config.ini').open(encoding='utf-8-sig') as config:
    for line in config:
        match=re.fullmatch(r'(style|font_size|smart_punct)=([0-9]+)\s*',line)
        if match:data['options'][match[1]]=int(match[2])
assert len(data['options'])==3
# Hash visual sources and image assets. Settings path adaptations are recorded
# separately, not misrepresented as unchanged source files.
names=['cand_web.html','build-ui.cjs','approved-settings-native.h','approved-settings-thumbnails.h','mnemosyne-brand.rc','brand-icons.h']
names += [p.name for p in root.glob('approved-*.css')]+[p.name for p in root.glob('approved-*.js')]
data['visuals']={name:sha(root/name) for name in names if (root/name).is_file()}
target=out/f'runtime-{sys.argv[1]}.json';target.write_text(json.dumps(data,ensure_ascii=False,indent=2)+'\n',encoding='utf-8')
print(f'{len(data["files"])} installed hashes; {len(data["visuals"])} visual source hashes')
