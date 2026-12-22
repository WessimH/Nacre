from pathlib import Path
from base64 import b64encode
from shutil import copyfile
from zipfile import ZipFile, ZIP_DEFLATED
from html import escape
import wave
root=Path(__file__).resolve().parent
out=root.parent/"outputs"
guide=(root/"Guide-4.txt").read_text(encoding="utf-8-sig")
sections=guide.strip().split("\n\n")
body=""
for s in sections[1:]:
    title,content=s.split("\n",1)
    body+="<section><h2>"+escape(title)+"</h2><p>"+escape(content)+"</p>"
    img={"Mélo":"zone.png","Drums":"partial-kit.png"}.get(title)
    if img:body+='<img alt="Interface '+title+'" src="data:image/png;base64,'+b64encode((root/img).read_bytes()).decode()+'">'
    body+="</section>"
(out/"Guide-Nacre.html").write_text('<!doctype html><html lang="fr"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><title>Nacre 4 · Guide</title><style>body{background:#0e1110;color:#e4ece6;font:17px/1.65 Segoe UI,sans-serif;max-width:960px;margin:6vh auto;padding:0 24px}h1{font-size:52px;color:#75ff9b}h2{font-size:26px;margin:0}section{padding:24px 0;border-top:1px solid #38403a}img{width:100%;margin-top:8px}</style><main><h1>Nacre 4</h1>'+body+'</main></html>',encoding='utf-8')
for a,b in [('Nacre-4-x64.msi','Nacre-4-x64.msi'),('Guide-4.txt','Guide-Nacre.txt'),('topline.png','Nacre.png'),('kit.png','Nacre-Drums.png')]:copyfile(root/a,out/b)
with wave.open(str(out/'Nacre-Comparaison.wav'),'wb') as w:
    w.setparams((1,2,48000,0,'NONE',''))
    for src in ['Hijaz-A.raw','Part-1.raw']:w.writeframes((root/src).read_bytes()[:384000*2])
with ZipFile(out/'Nacre-Windows-x64.zip','w',ZIP_DEFLATED) as z:
    for name in ['Nacre-4-x64.msi','Guide-Nacre.html','Guide-Nacre.txt','Nacre-Comparaison.wav']:z.write(out/name,name)
    for p in (root/'src').glob('*.pyscript'):z.write(p,'Scripts/'+p.name)
    for kit in ['Cendre','Quartz']:
        z.write(root/'src'/(kit+'.nkit'),'Kits/'+kit+'.nkit')
        for p in (root/kit).glob('*.wav'):z.write(p,'Kits/'+kit+'/'+p.name)
    for i,name in enumerate(['Topline','Accords','Contre-melo','808'],1):z.write(root/f'Part-{i}.mid','Exemples/'+name+'.mid')
with ZipFile(out/'Nacre-Windows-x64.zip') as z:assert z.testzip() is None
