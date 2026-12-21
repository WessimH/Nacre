"""Run in the NacreTest working directory, after running NacreTest."""
from collections import defaultdict
from pathlib import Path
import runpy
import sys
import types
import wave
import struct

flp = types.ModuleType("flpianoroll")
sys.modules['flpianoroll'] = flp
plugin = runpy.run_path(str(Path(__file__).with_name('Nacre.pyscript')))


class Note:
    def __init__(self, p=60, t=0, selected=False, color=0):
        self.number, self.time, self.selected, self.color = p, t, selected, color


class Score:
    PPQ, tsnum, tsden = 96, 4, 4
    def __init__(self, *notes):
        self.notes = list(notes)

    noteCount = property(lambda self: len(self.notes))
    def addNote(self, note): self.notes.append(note)
    def getNote(self, i): return self.notes[i]
    def deleteNote(self, i): self.notes.pop(i)


class Form(dict):
    def __init__(self, *args): super().__init__()
    def addInputCombo(self, k, names, v): self[k] = v
    def addInputKnobInt(self, k, v, lo, hi): self[k] = v
    def addInputCheckbox(self, k, v): self[k] = v
    def getInputValue(self, k): return self[k]
    def setText(self, s): self.msg = s


flp.ScriptDialog = Form
flp.Note = Note
flp.score = Score()
form = plugin['createDialog']()
apply = plugin['apply']
melody = plugin['melody']
form['Humanize'] = 0
expected = defaultdict(list)
for row in Path('checks.tsv').read_text().splitlines():
    values = tuple(map(int, row.split()))
    expected[values[:8]].append(values[8:])
for params, result in expected.items():
    assert list(melody(*params)) == result

assert len(expected)==384
print('VST/script match on', len(expected), 'phrases,',sum(map(len,expected.values())),'notes.')
natural = defaultdict(list)
for row in Path('natural.tsv').read_text().splitlines():
    values = tuple(map(int, row.split()))
    natural[values[:4]].append(values[4:])
for (scale,part,idea,h), result in natural.items():
    assert list(plugin['natural'](62,scale,0,4,5,10,1,idea,h,part))==result
assert len(natural)==256
print("Humanized lead / topline match",len(natural))
for meter in [(4,4),(3,4),(6,8),(5,4)]:
    for ppq in [48,96,480,960]:
        for count in range(1,65):
            other = Note(53,0)
            s = flp.score = Score(other,Note(62,37,True,6))
            s.PPQ, s.tsnum, s.tsden = ppq,*meter
            form['Mesures']=count
            apply(form)
            assert s.notes[0] is other and s.notes[1].time==37 and s.notes[1].number==62
            assert all(n.color==6 and n.selected and 0<n.velocity<1 for n in s.notes[1:])
            assert s.notes[-1].time+s.notes[-1].length==37+count*ppq*4*meter[0]//meter[1]
print('Full duration, start position and other notes OK in 1024 script runs.')
s = flp.score = Score(Note(),Note(64,20))
apply(form)
assert s.noteCount==2
s=flp.score=Score()
form = plugin['createDialog']()
form['Clé']=12
form['Octaves +/-']=-1
apply(form)
assert s.notes[0].number==59
s=flp.score=Score(Note(62))
form=plugin['createDialog']()
form['Garder la note de départ']=True
apply(form)
assert s.notes[0].number==s.notes[1].number==62 and not s.notes[0].selected
for mood in range(6):
    for density in range(1,6):
        for bank in range(1,51):
            patterns = {tuple(n[0] for n in melody(62,0,mood,1,density,0,bank,i)) for i in range(4)}
            assert len(patterns)==4
print('Four distinct rhythms for all 1500 single-bar settings.')
for root in (0,1,126,127):
    for k in range(16):
        for pitch in (n[2] for n in melody(root,k,2,64,5,9,9999,3)):
            assert 0<=pitch<=127 and (pitch-root)%12 in plugin['SCALES'][k][1]


def verify_midi(path, idea):
    data = path.read_bytes()
    assert data[:14]==b'MThd'+struct.pack('>IHHH',6,0,1,960)
    assert data[14:18]==b'MTrk' and int.from_bytes(data[18:22],'big')==len(data)-22
    assert data[22:30]==bytes([0,255,88,4,4,2,24,8])
    it=iter(data[30:])
    beat=0
    events=[]
    while True:
        delta=0
        while True:
            byte=next(it)
            delta=delta*128+(byte&127)
            if byte<128:break
        beat+=delta
        code=next(it)
        if code==255:
            assert list(it)==[47,0]
            break
        events.append((beat,code,next(it),next(it)))
    expected=[]
    for t,d,p,v in melody(62,0,0,4,3,2,1,idea):
        expected.extend([(t*10,144,p,v),((t+d)*10,128,p,0)])
    assert events==expected and beat==4*4*960


with wave.open('Nacre - Re Hijaz.wav','wb') as wav:
    wav.setparams((1,2,48000,0,'NONE','not compressed'))
    for i, letter in enumerate('ABCD'):
        base = Path('Hijaz-'+letter)
        verify_midi(base.with_suffix('.mid'),i)
        wav.writeframes(base.with_suffix('.raw').read_bytes())
print('Four MIDI files parsed and compared. Recorded 34 seconds of plug-in audio.')
