"""Reuse the existing PE/PDB verifier for the Windows conversion factory."""
from pathlib import Path
import importlib.util,json
ROOT=Path(__file__).resolve().parents[1]
spec=importlib.util.spec_from_file_location('ime_public_symbols',ROOT/'tools/acquire-windows-ime-symbols.py')
module=importlib.util.module_from_spec(spec);spec.loader.exec_module(module)
module.ROOT=ROOT/'artifacts/candidate-accuracy-20261022/symbols';module.ROOT.mkdir(parents=True,exist_ok=True)
results=[]
for target in [Path(r'C:\Windows\System32\Windows.Globalization.dll'),
               Path(r'C:\Windows\System32\mtf.dll'),
               Path(r'C:\Windows\System32\InputMethod\CHS\ChsEM.dll'),
               Path(r'C:\Windows\System32\InputMethod\CHS\ChsAdvancedDS.dll'),
               Path(r'C:\Windows\System32\InputMethod\CHS\ChsLexiconUpdateDS.dll')]:
    record=module.ROOT/(target.stem+'.json')
    existing=json.loads(record.read_text('utf-8')) if record.exists() else None
    if existing and existing.get('guid_and_dbi_age_match'):
        item=existing
        results.append(item)
        print(json.dumps({'reused':str(record),'symbols':len(item['symbols'])}))
    else:results.append(module.inspect(target))
(module.ROOT/'manifest.json').write_text(json.dumps([{k:v for k,v in item.items() if k!='symbols'} for item in results],indent=2)+'\n',encoding='utf-8')
