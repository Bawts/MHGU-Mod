from pathlib import Path
import sys
root=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(root.parents[1]/'01_reference/04_tools/mhgu_mod_tool'))
from weapons_and_charms import extract_charms_domain
class Files:
    def read(self,path): return (Path('D:/MHGU/data/romfs')/path).read_bytes()
data=extract_charms_domain(Files())

names={}
lines=['// Generated from the installed base game by tools/tables.py.',
       'static const Range ranges[8][256] = {']
for table in data['skill_tables']:
    rows=table['rows']
    assert len({r['skill_tree_id'] for r in rows})==len(rows)
    for r in rows:
        i=r['skill_tree_id']
        name=r['skill_tree_zh']
        assert 0<i<256 and 0<r['max_pt']<=13 and len(name.encode())<=24
        names[i]=name
        lines.append(f"    [{table['table_id']}][{i}] = {{{r['min_pt']},{r['max_pt']}}},")
lines+=['};','static const unsigned char slot_mask[4][21] = {']
for table in data['slot_tables']:
    assert len(table['rows'])==21
    masks=[]
    for r in table['rows']:
        w=[r[f'slot{i}_weight'] for i in range(4)]
        assert sum(w)==100
        masks.append(str(sum(1<<i for i,x in enumerate(w) if x)))
    lines.append('    {'+','.join(masks)+'},')
lines+=['};','static const char names[256][25] = {']
for i,name in sorted(names.items()):
    lines.append(f'    [{i}] = "{name}",')
lines.append('};')
(root/'src/tables.inc').write_text('\n'.join(lines)+'\n',encoding='utf8')

