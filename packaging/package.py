"""Build the public binary bundle. Example from repo root after the standard SDK build:
python -I -B packaging/package.py cubays-timeline/dist/cubays_bridge-2.6.0.zip release
"""
import hashlib, shutil, sys, zipfile, json
from pathlib import Path

repo=Path(__file__).resolve().parents[1]
mod=Path(sys.argv[1]); dest=Path(sys.argv[2])
dest.mkdir(parents=True,exist_ok=True)
sha=lambda path:hashlib.sha256(path.read_bytes()).hexdigest().upper()
def dll(data):
    if not data.startswith(b'MZ') or b'dev_checkpoint' in data: raise ValueError('Unexpected development binary')
    for _ in data.split(b'RSDS')[1:]:
        path=_[20:].split(b'\0')[0]
        if b'.pdb' in path and (b'\\' in path or b'/' in path):raise ValueError('Use /PDBALTPATH to remove private paths')
mods=['cubays_bridge.dll','CHANGELOG.md','CHANGELOG.zh-CN.md','mod.json','README.md','README.en.md','client/cubays_mcp.py','client/cunductor.py','client/local_events.py','client/timeline.py','client/return_midi.py']
with zipfile.ZipFile(mod) as z:
    files=[n for n in z.namelist() if not n.endswith('/')]
    if sorted(files)!=sorted('cubays_bridge/'+n for n in mods) or z.testzip():raise ValueError('Unexpected mod payload')
    binary=z.read('cubays_bridge/cubays_bridge.dll')
    dll(binary)
    forbidden=(b'gCommandManager',b'BridgeTimelineFactory_v1',b'LocalTimelineCoreService_v1',b'cubays.internals',b'cubays_bridge.Transport')
    if b'cubays_bridge.monitor' not in binary or b'10:24:38' in binary:raise ValueError('Missing panel or demo fixture included')
    if any(k in binary for k in forbidden):raise ValueError('Native adapter detected in SDK-only package')
    for name in mods[1:]:
        if z.read('cubays_bridge/'+name)!=(repo/'cubays-timeline'/name).read_bytes():raise ValueError('Rebuild the mod first: '+name)
install=(repo/'packaging/Install.ps1').read_text(encoding='utf8').replace('__MOD_HASH__',sha(mod))
meta=json.loads((repo/'cubays-timeline/mod.json').read_text('utf8'))
if mod.name!=f"{meta['id']}-{meta['version']}.zip":raise ValueError("Manifest/archive mismatch")
def checksum(path):
    result=path.with_name(path.name+'.sha256')
    result.write_text(sha(path).lower()+'  '+path.name+'\n',encoding='ascii',newline='\n')
    return result
published=dest/mod.name
if mod.resolve()!=published.resolve():shutil.copyfile(mod,published)
manifest={mod.name+'.sha256':checksum(published),
 mod.name:mod,
 'README.md':repo/'README.md',
 'README.en.md':repo/'README.en.md',
 'Set-WriteTarget.ps1':repo/'packaging/Set-WriteTarget.ps1',
 'cubays-timeline/CHANGELOG.md':repo/'cubays-timeline/CHANGELOG.md',
 'cubays-timeline/CHANGELOG.zh-CN.md':repo/'cubays-timeline/CHANGELOG.zh-CN.md',
 'cubays-timeline/README.md':repo/'cubays-timeline/README.md',
 'cubays-timeline/README.en.md':repo/'cubays-timeline/README.en.md',
 'cubays-timeline/THIRD-PARTY.md':repo/'cubays-timeline/THIRD-PARTY.md',
 'cubays-timeline/Apache-2.0.txt':repo/'cubays-timeline/Apache-2.0.txt',
 'cubays-timeline/cubays-sdk/sdk/LICENSE':repo/'cubays-timeline/cubays-sdk/sdk/LICENSE',
}
package=dest/f"Cubase-Bridge-{meta['version']}-Windows-x64.zip"
with zipfile.ZipFile(package,'w',zipfile.ZIP_DEFLATED) as z:
    z.writestr('Install.ps1',install.replace('\n','\r\n'))
    for name,file in manifest.items():z.write(file,name)
with zipfile.ZipFile(package) as z:
    if z.testzip():raise RuntimeError('Damaged zip')
checksum(package)
print(package.name,sha(package))
