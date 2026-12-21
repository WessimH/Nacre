from pathlib import Path
from base64 import b64encode
from hashlib import sha256
from shutil import copyfile
from zipfile import ZipFile, ZIP_DEFLATED
from html.parser import HTMLParser
import wave
root=Path(__file__).parent
out=root.parent/'outputs'
stage=root/'Release'/'Nacre 3'
stage.mkdir(parents=True,exist_ok=True)
def place(src, name):
    p=stage/name
    p.parent.mkdir(parents=True,exist_ok=True)
    copyfile(root/src,p)
for name in ['Nacre.png','Guide-Nacre.txt','Nacre-Sources.zip','Nacre-Windows-x64.zip']:
    p=out/name
    assert (not p.exists() or p.read_bytes()==(root/'v2'/name).read_bytes())
install=Path('C:/Program Files/Common Files/VST3/Nacre.vst3/Contents')
for tag,p in [('NacreModule','x86_64-win/Nacre.vst3'),('ModuleInfo','Resources/moduleinfo.json'),('SdkLicense','Resources/Steinberg-LICENSE.txt')]:
    assert (install/p).read_bytes()==(root/'msifinal/File'/tag).read_bytes()
msi='Nacre-3-x64.msi'
assert sha256((root/msi).read_bytes()).hexdigest().upper()=='492D43AB19A4D20F980CD0DD29510BE639E21852FEA71E344346ED3248946171'
place(msi,msi)
place('Guide-3.txt','LIRE EN PREMIER.txt')
guide=(root/'Guide3.html').read_text(encoding='utf-8')
for key,path in [('MELO_IMG','nacre.png'),('DRUM_IMG','kit.png')]:
    guide=guide.replace(key,'data:image/png;base64,'+b64encode((root/path).read_bytes()).decode())
assert guide.count('src="data:image/png;base64,')==2
HTMLParser().feed(guide)
(stage/'Guide-Nacre.html').write_text(guide, encoding='utf-8')
for name in ('Nacre','Nacre Drums'):
    p=name+'.pyscript'
    assert (root/'src'/p).read_bytes()==(Path('C:/Users/Admin/Documents/Image-Line/FL Studio/Settings/Piano roll scripts')/p).read_bytes()
    place('src/'+p,'Scripts/'+p)
for i,name in enumerate(('Kick','Snare','Clap','Hi-hat','Open hat')):
    place(name+'.wav','Kits/Nacre/'+name+'.wav')
    place(f'Lane-{i}.mid','Exemples/Trap par piste/'+name+'.mid')
for kit in ('Cendre','Quartz'):
    assert (root/(kit+'.nkit')).read_bytes()==(root/'src'/(kit+'.nkit')).read_bytes()
    place(kit+'.nkit','Kits/'+kit+'.nkit')
    for p in (root/kit).glob('*.wav'):place(p,'Kits/'+kit+'/'+p.name)
    loop=kit+'-Loop.wav'
    with wave.open(str(root/loop)) as w:
        assert (w.getframerate(),w.getnchannels(),w.getsampwidth(),w.getnframes())==(48000,2,3,384000)
    place(loop,'Exemples/'+kit+' - Trap 120 BPM.wav')
for i,name in enumerate(('Trap','Drill','Boom bap','House','Afro','Reggaeton')):
    place(f'Drums-{i}.mid','Exemples/Drums - '+name+'.mid')
for n in 'ABCD':
    place('Hijaz-'+n+'.mid','Exemples/Melo - Re Hijaz '+n+'.mid')
place('Nacre - Re Hijaz.wav','Exemples/Melo - Re Hijaz ABCD.wav')
for folder,dest in [(stage,'Nacre-Windows-x64.zip'),(root/'src','Nacre-Sources.zip')]:
    f=out/dest
    with ZipFile(f,'w',compression=ZIP_DEFLATED,compresslevel=8) as z:
        for p in sorted(folder.rglob('*')):
            if p.is_file():z.write(p,p.relative_to(folder.parent).as_posix())
    with ZipFile(f) as z:
        assert z.testzip() is None
        print(f.name,len(z.namelist()),'files OK')
        if folder==stage:
            assert z.read('Nacre 3/'+msi)==(root/msi).read_bytes()
            assert sum(n.endswith('.wav') for n in z.namelist())==18
for name,dest in [('nacre.png','Nacre.png'),('kit.png','Nacre-Drums.png'),('Cendre-Loop.wav','Nacre-Drums-Cendre.wav'),('Guide-3.txt','Guide-Nacre.txt'),('Release/Nacre 3/Guide-Nacre.html','Guide-Nacre.html'),(msi,msi)]:
    copyfile(root/name,out/dest)
print('Installed VST bundle, MSI and scripts match. Stereo loops and guide checked.')
