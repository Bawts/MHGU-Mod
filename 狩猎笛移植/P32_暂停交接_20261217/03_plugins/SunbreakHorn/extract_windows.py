"""Regenerate P9 command windows from the local Sunbreak Switch v43 FSM."""
from build import BASE,WORKSPACE,CachedPakReader
from file_handlers.motfsm.motfsm_file import MotfsmFile
from utils.type_registry import TypeRegistry
import csv,struct,hashlib
path='natives/nsw/player/fsm/horn/horn.motfsm2.43'
reader=CachedPakReader.from_paks(sorted(map(str,(WORKSPACE/'Rise-Sunbreak/RomFS').glob('*.pak'))),game='MHRise')
reader.prepare([path])
data=reader.get_file(path).getvalue()
m=MotfsmFile()
m.read(data)
p=BASE/'P9'
ns=m.bhvt.nodes
# Parse condition blocks only. The PC action-flag type differs from Switch.
m._type_registry=TypeRegistry(str(p/'rszmhrise.json'))
m._registry_detected=True
from file_handlers.motfsm.transitions import TransitionTables
tab=TransitionTables(m)
def tr(x):
 idx=tab.resolve(x.TransitionMaps)
 if idx is None:return None
 return struct.unpack_from('<IIfff',data,m.transition_data_tbl_offset+36*idx)

states={10:235,11:233,12:234,13:238,101:3977,102:3973,103:3981,105:3990,106:3999,143:4006,144:4001,
        145:3998,146:3997,147:3997,148:3997,149:3982,151:4029,152:4030,160:4011,161:4012,166:4074,167:4022,168:4105,169:4104}
links={3974:351,3975:306,3976:349,3979:353,3985:352,3986:354,3993:356,3995:358,4002:355,
       4007:347,4008:350,4013:346,4014:357,4016:359,4017:361,4019:362,4020:363,4021:364,4075:365}
dest={236:0,266:102,267:101,269:105,270:145,271:106,272:144,273:143,278:152,282:151,289:365,
      3990:105,4074:166,**links}
forks={268:(103,149),3987:(352,354),292:(169,168),293:(168,169),3988:(346,357),
       3989:(359,361),3994:(346,363),4009:(362,364),4015:(167,160,161),4018:(357,346)}
def target(x):
 return m.references.node_index(x.mTransitions,x.mTransitionAttributes)
def commands(i):
 for x in ns[i].states:
  a=m.references.object_instance('conditions',x.TransitionConditions)
  if not a or not a.class_name.endswith(('PlayerFsm2Command','PlayerFsm2CommandHorn')):continue
  v={f.name:f.value for f in a.fields}
  c=v['CmdType']
  if c in (196,37,38,23):continue
  assert v['v2_Condition'] and c in (0,1,2,4,6,8,24,137,138,139,141,142,143)
  t=target(x)
  vals=[v['StartFrame'],v['EndFrame'],v['PreFrame'],*tr(x)[3:]]
  assert all(int(n)==n and 0<=n<=255 for n in vals)
  yield (c,t,*map(int,vals))
assert list(commands(4104))==list(commands(4107))==list(commands(4105))==list(commands(4108))
def mot(n):return 'MOT_'+str(n) if n else '0'
with (p/'windows.csv').open('w',newline='',encoding='utf-8-sig') as f,(p/'windows.h').open('w',encoding='ascii') as h:
 w=csv.writer(f)
 w.writerow(['MOT','node','command','target','open','close_0_unbounded','pre','start','blend','destination_MOT'])
 print('//',path,hashlib.sha256(data).hexdigest(),file=h)
 print('static const struct Window windows[] = {',file=h)
 for mid,i in states.items():
  for c,t,lo,hi,pre,start,blend in commands(i):
   choices=forks[t] if t in forks else (dest[t],)
   if mid==105 and t==266:choices=(351,)  # Left selector 601: previous action Front
   w.writerow([mid,i,c,t,lo,hi,pre,start,blend,'/'.join(map(str,choices))])
   print('    {'+','.join([mot(mid),str(c),str(t),str(lo),str(hi),str(pre),str(start),str(blend),*map(mot,choices+(0,)*(3-len(choices)))])+'},',file=h)
 print('};\nstatic const struct Link links[] = {',file=h)
 for i,mid in links.items():
  x,=ns[i].states
  end=next(s for s,n in states.items() if n==target(x))
  start,blend=tr(x)[3:]
  assert blend==0
  print('    {%s,%s,%d},'%(mot(mid),mot(end),start),file=h)
  w.writerow([mid,i,'MotionEnd',target(x),'','','',int(start),0,end])
 print('};',file=h)

