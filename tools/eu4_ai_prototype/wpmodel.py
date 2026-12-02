# Faithful model of FUN_140187c00 (eu4.exe AI wanted-province score), with unidentified predicates as options.
import json,collections,sys,itertools
D=json.load(open(sys.argv[1])); P={int(k):v for k,v in D['P'].items()}; C=D['C']; M={int(k):v for k,v in D['M'].items()}
owned=collections.defaultdict(set)
for p,v in P.items():
  if v['owner']: owned[v['owner']].add(p)
def land(q): return q in M and not M[q]['water']
SEAS={}
def score(t,p,opt):
  c=C[t]; pr=P[p]; m=M[p]; mine=owned[t]; o=C.get(pr['owner'],{}); pers=c['personality']
  mil=pers=='ai_militarist'; bal=pers=='ai_balanced'; dip=pers=='ai_diplomat'; capi=pers=='ai_capitalist'; col=pers=='ai_colonialist'
  cap=c['capital']; cm=M.get(cap,{})
  s=0
  core=t in pr['cores']; claim=t in pr['claims']
  if core: s+=150000 if (mil or bal) else 100000
  # border block
  nb=[q for q in m['nb'] if q in mine and land(q)]
  border=bool(nb); seaadj=False
  if not border and opt.get('sea') and m['coastal']:
    seas=SEAS.get(t)
    if seas is None:
      seas=SEAS[t]={q for m_ in mine if m_ in M for q in M[m_]['nb'] if q in M and M[q]['water']}
    sea_nb=[q for q in m['nb'] if q in seas]
    if sea_nb: seaadj=True

  if border:
    s+=opt.get('bmil',40000) if mil else opt.get('b',20000)
    if any(M[q]['area']==cm.get('area') for q in nb): s+=opt.get('capa',20000)
  areas={M[q]['area'] for q in nb}
  if len(areas)>1: s+=500000 if (cm.get('area') in areas and opt['big_area']) else 50000
  # trade
  if opt['trade'] and m['node']==cm.get('node') and (not border or opt.get('trade_border')) and (m['coastal'] or not opt.get('trade_coastal')): s+=opt.get('tcap',40000) if (col or capi) else opt.get('tv',20000)
  # claims
  if claim and not (capi or dip): s+=60000 if mil else 40000
  # coastal
  if m['coastal'] and (border or seaadj): s+=opt['coast']
  if seaadj: s+=opt.get('seaextra',0)
  # tail
  if s<1 and not opt.get('rival_before'): return 0
  if pr['owner'] in RIV.get(t,[]): s+=opt.get('rival',0)
  if s<1: return 0
  if border:
    s+=2*int(pr['tax'])*1000
  s=s*1.5 if opt['scale'](t,p) else s*0.5
  if not core: pass  # core-creation term ~0
  v=int((s+500)//1000) if s>=0 else 0
  return max(0,v)
opts=dict(big_area=False,trade=True,coast=0,scale=lambda t,p:True)
MIS=json.load(open(sys.argv[2])) if len(sys.argv)>2 else {}
RIV=json.load(open(sys.argv[4])) if len(sys.argv)>4 else {}
def evaluate(opts):
  n=ok=0; diff=collections.Counter()
  for t,c in C.items():
    if not c['conq'] or t not in owned: continue
    for p,val in c['conq']:
      if p not in P or p not in M: continue
      n+=1; v=score(t,p,opts)+int(MIS.get(t,{}).get(str(p),0)); ok+=(v==val); diff[val-v]+=1
  return n,ok,diff
import itertools
res=[]
for sea,coast,se in itertools.product((True,),(10000,20000,30000,40000),(0,20000)):
  o=dict(opts,trade=False,coast=coast,sea=sea,seaextra=se)
  n,ok,diff=evaluate(o); res.append((ok,sea,coast,se,diff.most_common(6)))
res.sort(reverse=True)
for r in res[:5]: print(r)
