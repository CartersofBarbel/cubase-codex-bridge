"""Static compatibility checks. Windows is only needed for the pipe fixture."""
import hashlib
import json
import sys
import zipfile
from pathlib import Path

root=Path(__file__).resolve().parents[1]
def read(folder,file):
    return json.loads((folder/file).read_text('utf8'))
manifest=read(root,'mod.json')
assert manifest['cubase']==[] and manifest['minCubays']=='0.16.3'
assert manifest['repo']=='CartersofBarbel/cubase-codex-bridge'
assert manifest['version'] in (root/'client/cubays_mcp.py').read_text('utf8')
assert manifest['version'] in (root/'src/model.cpp').read_text('utf8')
assert manifest['version'] in (root.parent/'packaging/Install.ps1').read_text('utf8')
classic=root/'classic'
for folder in [root,classic]:
    mod=read(folder,'mod.json')
    table=read(folder,'cubase.json')
    assert table['mod']==mod['id']==manifest['id']
    for kind in ['symbols','vtables','classes','probes']:
        for point in table.get(kind,{}).values():
            assert point['builds']==mod['cubase']
    assert all(k in table['probes'] for k in table['offsets'])
    for name,v in table['vtables'].items():
        if 'slot' in v:assert name in table['probes']
for f in ('CHANGELOG.md','CHANGELOG.zh-CN.md'):
    assert '## '+manifest['version']+' - ' in (root/f).read_text('utf8')
for p in (root/'src').glob('*'):
    if p.is_file():
        for call in ('->resolve(', '->vtable(', '->hook(', '->findPattern(', '::safeRead(', '::vcall<'):
            assert call not in p.read_text('utf8'), (p,call)
if len(sys.argv)>1:
    folder=Path(sys.argv[1])
    zips=list(folder.glob('*.zip'))
    assert len(zips)==2
    for z in zips:
        sha=hashlib.sha256(z.read_bytes()).hexdigest()
        assert Path(str(z)+'.sha256').read_text('ascii').strip()==sha+'  '+z.name
        with zipfile.ZipFile(z) as archive:
            assert not archive.testzip()
            for name in archive.namelist():
                assert name.lower().endswith(('/', '.py','.md','.dll','.zip','.ps1','.sha256','.txt','.json','license'))
                assert Path(name).name not in ['CubaysCore.dll','CubaseBridgeProvider.dll','write-target.txt','cubase.json']
                assert not name.lower().endswith(('.cpr','.mid','.wav','.bak'))
                if name.endswith('.dll'):assert Path(name).name=='cubays_bridge.dll'
                if name.endswith('.zip'):assert archive.read(name)==(folder/name).read_bytes()
print('Manifest, SDK boundary, classic build pins and package checks PASS')
