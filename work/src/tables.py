"""Refresh the shared music tables with Python 3."""
import sys, types, runpy, json
from pathlib import Path
sys.modules['flpianoroll'] = types.ModuleType('flpianoroll')
folder = Path(__file__).parent
db = runpy.run_path(str(folder/'Nacre.pyscript'))
def values(row):
    return '{' + ','.join(json.dumps(x, ensure_ascii=False) for x in row) + '}'
with (folder/'Tables.h').open('w',encoding='utf-8') as f:
    print('// Generated from Nacre.pyscript by tables.py\n#pragma once',file=f)
    print('struct Scale { const wchar_t* name; int n, notes[7]; };',file=f)
    print('inline constexpr Scale scales[] = {',file=f)
    for name, notes in db['SCALES']:
        print('    {L"%s",%s,%s},' % (name,len(notes),values(notes)),file=f)
    print('};\nstruct Mood { const wchar_t* name; const char* steps[4]; int contour[12], count, gate, accent; };',file=f)
    print('inline constexpr Mood moods[] = {',file=f)
    for name,steps,contour,count,gate,accent in db['MOODS']:
        assert all(len(set(a))==len(a)==12 for a in steps)
        assert all(len({tuple(sorted(a[:n])) for a in steps})==4 for n in range(3,13))
        print('    {L"%s",%s,%s,%d,%d,%d},' % (name,values(steps),values(contour),count,gate,accent), file=f)
    print('};',file=f)
    drum=runpy.run_path(str(folder/'Nacre Drums.pyscript'))
    print('struct Rhythm {const wchar_t* name; unsigned short pattern[4][5];};', file=f)
    print('inline constexpr Rhythm styles[]={',file=f)
    for i,(name,patterns) in enumerate(drum['STYLES']):
        print('    {L"%s",{'%name+','.join(values(drum['pattern'](i,1,v)) for v in range(4))+'}},',file=f)
    print('};',file=f)
