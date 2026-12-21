"""Run after NacreTest. Check VST3, exported MIDI and Piano Roll script agree."""
from pathlib import Path
import runpy
import sys
import types
import wave
flp=types.ModuleType('flpianoroll')
sys.modules['flpianoroll']=flp
drums=runpy.run_path(str(Path(__file__).with_name('Nacre Drums.pyscript')))


class Note:
    def __init__(self):
        self.number=60
        self.time=self.color=0
        self.selected=False


class Score:
    PPQ,tsnum,tsden=96,4,4
    def __init__(self):
        self.notes=[]
    noteCount=property(lambda self:len(self.notes))
    def addNote(self,n):self.notes.append(n)
    def getNote(self,i):return self.notes[i]
    def deleteNote(self,i):self.notes.pop(i)


class Form(dict):
    def __init__(self,*args):super().__init__()
    def addInputCombo(self,k,names,v):self[k]=v
    def addInputKnobInt(self,k,v,lo,hi):self[k]=v
    def getInputValue(self,k):return self[k]
    def setText(self,s):self.msg=s


def parse(path,channel):
    data=Path(path).read_bytes()
    assert data[:4]==b'MThd' and data[12:14]==bytes((3,192))
    assert int.from_bytes(data[18:22],'big')==len(data)-22
    assert data[22:30]==bytes([0,255,88,4,4,2,24,8])
    it=iter(data[30:])
    hits=[]
    open_notes={}
    tick=0
    while True:
        t=0
        while True:
            b=next(it)
            t=t*128+(b&127)
            if b<128:break
        tick+=t
        status=next(it)
        if status==255:
            assert list(it)==[47,0]
            break
        assert status%16==channel
        note,vel=next(it),next(it)
        if status>>4==9:
            assert note not in open_notes
            hits.append((tick,note,vel))
            open_notes[note]=tick
        else:
            assert status>>4==8 and tick==open_notes.pop(note)+120
    assert not open_notes and tick==4*4*960
    return hits


flp.Score=Score
flp.Note=Note
flp.ScriptDialog=Form
checks=Path('grids.tsv').read_text().splitlines()
assert len(checks)==168
for row in checks:
    bank,style,idea,*grid=map(int,row.split())
    assert grid==drums['pattern'](style,bank,idea)
for i in range(6):
    for lane in range(-1,5):
        flp.score=Score()
        form=drums['createDialog']()
        form['Style']=i
        form['Piste']=lane+1
        drums['apply'](form)
        hits=[(n.time*10,n.number,round(n.velocity*127)) for n in flp.score.notes]
        assert hits
        if lane<0:
            assert hits==parse(f'Drums-{i}.mid',9)
        elif not i:
            assert hits==parse(f'Lane-{lane}.mid',0)
        origin=Note()
        origin.selected=True
        origin.time=192
        origin.number=53
        flp.score.notes=[Note(),origin]
        drums['apply'](form)
        assert flp.score.notes[0].number==60 and flp.score.notes[1].time>=192
        if lane>=0:
            assert all(n.number==53 for n in flp.score.notes[1:])
print('168 drum grids match, 6 multi-note MIDI and 5 C5 exports parsed, selections OK.')


def audio(file, parts):
    with wave.open(str(file),'wb') as w:
        w.setparams((1,2,48000,0,'NONE','not compressed'))
        for path in parts:
            w.writeframes(Path(path).read_bytes())


for i,name in enumerate(drums['LANES']):
    audio(name+'.wav',[f'Shot-{i}.raw'])
audio('Nacre-2.wav',[f'Drums-{i}.raw' for i in [0,1,2,3,4,5]])
