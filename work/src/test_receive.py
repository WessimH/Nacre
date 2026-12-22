from pathlib import Path
import runpy,sys,types
f=types.ModuleType("flpianoroll")
sys.modules[f.__name__]=f
class Note: pass
class Score:
    PPQ,tsnum,tsden=96,4,4
    def __init__(self): self.notes=[]
    noteCount=property(lambda self:len(self.notes))
    def addNote(self,n): self.notes.append(n)
    def getNote(self,i): return self.notes[i]
    def getTimelineSelection(self): return (384,768)
f.Note=Note
for path in sorted(Path("transfer-check").glob("[0-6].pyscript")):
    f.score=Score()
    messages=[]
    f.Utils=types.SimpleNamespace(ShowMessage=messages.append)
    data=runpy.run_path(str(path))
    assert len(f.score.notes)==len(data["events"])>0
    assert min(n.time for n in f.score.notes)>=384
    data["receive"]()
    assert messages and len(f.score.notes)==len(data["events"])
assert len(list(Path("transfer-check").glob("[0-6].pyscript")))==7
print("Seven receiver scores and duplicate-insertion guards passed")
