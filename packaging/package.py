"""Build the public binary bundle. Example from repo root after both CMake builds:
python -I -B packaging/package.py build-runtime/CubaysCore.dll cubays-timeline/dist/cubays_bridge-2.1.0.zip release
"""
import hashlib, io, sys, zipfile
from pathlib import Path

repo=Path(__file__).resolve().parents[1]
src=repo/'cubays-context'
rt=Path(sys.argv[1]); mod=Path(sys.argv[2]); dest=Path(sys.argv[3])
dest.mkdir(parents=True,exist_ok=True)
sha=lambda path:hashlib.sha256(path.read_bytes()).hexdigest().upper()
def dll(data):
    if not data.startswith(b'MZ') or b'dev_checkpoint' in data: raise ValueError('Unexpected development binary')
    for _ in data.split(b'RSDS')[1:]:
        path=_[20:].split(b'\0')[0]
        if b'.pdb' in path and (b'\\' in path or b'/' in path):raise ValueError('Use /PDBALTPATH to remove private paths')
dll(rt.read_bytes())
mods=['cubays_bridge.dll','mod.json','README.md','client/cubays_mcp.py','client/local_events.py','client/timeline.py','client/return_midi.py']
with zipfile.ZipFile(mod) as z:
    files=[n for n in z.namelist() if not n.endswith('/')]
    if sorted(files)!=sorted('cubays_bridge/'+n for n in mods) or z.testzip():raise ValueError('Unexpected mod payload')
    dll(z.read('cubays_bridge/cubays_bridge.dll'))
    for name in mods[1:]:
        if z.read('cubays_bridge/'+name)!=(repo/'cubays-timeline'/name).read_bytes():raise ValueError('Rebuild the mod first: '+name)
install=(repo/'packaging/Install.ps1').read_text(encoding='utf8').replace('__CORE_HASH__',sha(rt)).replace('__MOD_HASH__',sha(mod))
manifest={
 'CubaysCore.dll':rt,
 'cubays_bridge-2.1.0.zip':mod,
 'README.md':repo/'README.md',
 'README.en.md':repo/'README.en.md',
 'Set-WriteTarget.ps1':repo/'packaging/Set-WriteTarget.ps1',
 'cubays-timeline/README.md':repo/'cubays-timeline/README.md',
 'cubays-timeline/README.en.md':repo/'cubays-timeline/README.en.md',
 'cubays-timeline/THIRD-PARTY.md':repo/'cubays-timeline/THIRD-PARTY.md',
 'cubays-timeline/Apache-2.0.txt':repo/'cubays-timeline/Apache-2.0.txt',
 'cubays-timeline/cubays-sdk/sdk/LICENSE':repo/'cubays-timeline/cubays-sdk/sdk/LICENSE',
 'cubays-context/loader/src/core_main.cpp':src/'loader/src/core_main.cpp',
 'cubays-context/LICENSE':src/'LICENSE',
 'cubays-context/LICENSE-EXCEPTION':src/'LICENSE-EXCEPTION',
 'cubays-context/THIRD_PARTY_NOTICES.txt':src/'THIRD_PARTY_NOTICES.txt',
 'cubays-context/third_party/pluginterfaces/LICENSE.txt':src/'third_party/pluginterfaces/LICENSE.txt'
}
package=dest/'Cubase-Bridge-2.1.0-Windows-x64.zip'
with zipfile.ZipFile(package,'w',zipfile.ZIP_DEFLATED) as z:
    z.writestr('Install.ps1',install.replace('\n','\r\n'))
    for name,file in manifest.items():z.write(file,name)
with zipfile.ZipFile(package) as z:
    if z.testzip():raise RuntimeError('Damaged zip')
print(package.name,sha(package))
