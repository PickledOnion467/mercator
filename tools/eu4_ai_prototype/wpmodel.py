# Faithful model of FUN_140187c00 (eu4.exe AI wanted-province score), with unidentified predicates as options.
import json,collections,sys,itertools
D=json.load(open(sys.argv[1])); P={int(k):v for k,v in D['P'].items()}; C=D['C']; M={int(k):v for k,v in D['M'].items()}
owned=collections.defaultdict(set)
for p,v in P.items():
  if v['owner']: owned[v['owner']].add(p)
def land(q): return q in M and not M[q]['water']
def score(t,p,opt):
  c=C[t]; pr=P[p]; m=M[p]; mine=owned[t]; o=C.get(pr['owner'],{}); pers=c['personality']
  mil=pers=='ai_militarist'; bal=pers=='ai_balanced'; dip=pers=='ai_diplomat'; capi=pers=='ai_capitalist'; col=pers=='ai_colonialist'
  cap=c['capital']; cm=M.get(cap,{})
  s=0
  core=t in pr['cores']; claim=t in pr['claims']
  if core: s+=150000 if (mil or bal) else 100000
  # border block
  nb=[q for q in m['nb'] if q in mine and land(q)]
  border=bool(nb)
  if border:
    s+=40000 if mil else 20000
    if any(M[q]['area']==cm.get('area') for q in nb): s+=20000
  areas={M[q]['area'] for q in nb}
  if len(areas)>1: s+=500000 if (cm.get('area') in areas and opt['big_area']) else 50000
  # trade
  if opt['trade'] and m['node']==cm.get('node'): s+=60000 if (col or capi) else 30000
  # claims
  if claim and not (capi or dip): s+=60000 if mil else 40000
  # coastal
  if m['coastal'] and border: s+=opt['coast']
  # tail
  if s<1: return 0
  if border:
    s+=2*int(pr['tax'])*1000
  s=s*1.5 if opt['scale'](t,p) else s*0.5
  if not core: pass  # core-creation term ~0
  v=int((s+500)//1000) if s>=0 else 0
  return max(0,v)
opts=dict(big_area=False,trade=True,coast=0,scale=lambda t,p:True)
MIS=json.load(open(sys.argv[2])) if len(sys.argv)>2 else {}
def evaluate(opts):
  n=ok=0; diff=collections.Counter()
  for t,c in C.items():
    if not c['conq'] or t not in owned: continue
    for p,val in c['conq']:
      if p not in P or p not in M: continue
      n+=1; v=score(t,p,opts)+int(MIS.get(t,{}).get(str(p),0)); ok+=(v==val); diff[val-v]+=1
  return n,ok,diff
for trade in (False,True):
  for coast in (0,10000,20000):
    for big in (False,True):
      o=dict(opts,trade=trade,coast=coast,big_area=big)
      n,ok,diff=evaluate(o); print(trade,coast,big,n,ok,diff.most_common(6))
