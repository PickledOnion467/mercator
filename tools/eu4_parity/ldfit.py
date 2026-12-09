# Offline liberty desire fit on a save's own inputs (docs: 'Liberty desire computed'). usage: python ldfit.py <save file name>
import zipfile,re,collections,statistics,sys
SAVE=sys.argv[1] if len(sys.argv)>1 else 'England1444_11_13.eu4'
d=zipfile.ZipFile(r'C:/Users/user/OneDrive/Documents/Paradox Interactive/Europa Universalis IV/save games/'+SAVE).read('gamestate').decode('latin1')
p0=d.find('\nprovinces={'); p1=d.find('\ncountries={')
dev=collections.Counter()
for b in re.split(r'\n-\d+=\{',d[p0:p1])[1:]:
  b=b.split('\n\t\thistory={')[0]
  o=re.search(r'\n\t\towner="(\w+)"',b)
  if o: dev[o.group(1)]+=sum(float(x) for x in re.findall(r'\n\t\tbase_(?:tax|production|manpower)=([\d.]+)',b))
C={}
for m in re.finditer(r'\n\t(\w{3})=\{\n(.*?)\n\t\}',d[p1:],re.S):
  t=m.group(1)
  if t in C: continue
  b=m.group(2)
  g=lambda k: (lambda x: float(x.group(1)) if x else 0.0)(re.search(r'\n\t\t'+k+r'=([-\d.]+)',b))
  s=lambda k: (lambda x: x.group(1) if x else None)(re.search(r'\n\t\t'+k+r'="?([\w]+)"?',b))
  ld=re.search(r'cached_liberty_desire=([-\d.]+)',b)
  regs=len(re.findall(r'\n\t\t\tregiment=\{',b))
  dt=re.search(r'dip_tech=(\d+)',b)
  hm=[x for x in re.finditer(r'\n\t\t\t\t(monarch|monarch_heir|heir|queen|monarch_consort)=\{(.*?)\n\t\t\t\t\}',b,re.S) if x.group(1) in ('monarch','monarch_heir')]
  dy=re.search(r'dynasty="([^"]+)"',hm[-1].group(2)) if hm else None
  C[t]=dict(b=b,mmp=g('max_manpower'),mp=g('manpower'),regs=regs,dev=dev[t],ld=float(ld.group(1)) if ld else None,rel=s('religion'),dyn=dy.group(1) if dy else None,dip=int(dt.group(1)) if dt else 0,pres=g('prestige'))
dp=d[d.find('\ndiplomacy={'):]
subs={}; RM=set()
for m in re.finditer(r'\n\troyal_marriage=\{\n\t\tfirst="(\w+)"\n\t\tsecond="(\w+)"',dp[:5000000]): RM|={(m.group(1),m.group(2)),(m.group(2),m.group(1))}
for m in re.finditer(r'\n\tdependency=\{\n\t\tfirst="(\w+)"\n\t\tsecond="(\w+)"(.*?)\n\t\}',dp[:5000000],re.S):
  st=re.search(r'subject_type="(\w+)"',m.group(3)); subs[m.group(2)]=(m.group(1),st.group(1) if st else '?')
ratio={'vassal':.25,'march':.25,'appanage':.25,'daimyo_vassal':.25,'personal_union':0}
base={'vassal':0,'march':-15,'appanage':35,'daimyo_vassal':10,'personal_union':0}
cls={'vassal':2,'march':2,'appanage':1,'daimyo_vassal':1,'personal_union':1}
def rel(s,o):
  r=re.search(r'\n\t\t\t'+o+r'=\{(.*?)\n\t\t\t\}',C[s]['b'],re.S); return r.group(1) if r else ''
rows=[]
for s,(o,ty) in subs.items():
  if ty not in base or C[s]['ld'] is None: continue
  grp=[x for x,(oo,tt) in subs.items() if oo==o and cls.get(tt)==cls[ty]] if cls[ty]==2 else [s]
  r=rel(s,o); tv=re.search(r'trust_value=(\d+)',r); trust=int(tv.group(1)) if tv else 85
  cs=re.search(r'cached_sum=(-?\d+)',r); cs=int(cs.group(1)) if cs else 0
  sd=C[s]['dyn'] is not None and C[s]['dyn']==C[o]['dyn']; rm=(s,o) in RM
  op=50+(25 if C[s]['rel']==C[o]['rel'] else -10)+(-20 if 'has_core_claim' in r else 0)+cs+15*sd+25*rm
  ldop= -0.1*op if op>0 else -0.2*op
  known=base[ty]+ratio[ty]*C[s]['dev']-0.4*(trust-50)+ldop+5*max(0,C[s]['dip']-C[o]['dip'])-5*sd*(ty in('vassal','march'))-5*rm-min(0,C[s]['pres'])*(ty=='personal_union')
  rows.append(dict(s=s,o=o,ty=ty,ld=C[s]['ld'],known=known,sd=sd,rm=rm,trust=trust,op=op,
    mp=sum(C[x]['mp'] for x in grp),mpo=C[o]['mp'],mm=sum(C[x]['mmp'] for x in grp),mmo=C[o]['mmp'],rg=sum(C[x]['regs'] for x in grp),rgo=C[o]['regs'],dv=sum(C[x]['dev'] for x in grp),dvo=C[o]['dev'],own=C[s]['dev']))

import itertools
def score(fn):
  e=[r['ld']-fn(r) for r in rows]; q=statistics.quantiles(e,n=4)
  return sum(abs(x)<5 for x in e),sum((r['ld']>=50)==(fn(r)>=50) for r in rows),[round(x,1) for x in q]
f=lambda a,b: a/max(a+b,1e-6)
for mpk in ['mp','mm']:
  for wm,wr in [(2,1),(1,1),(0,1),(1,0),(2,0)]:
    def fn(r):
      land=(wm*f(r[mpk],r[mpk[0]+mpk[1]+'o' if mpk=='mm' else 'mpo'])+wr*f(r['rg'],r['rgo']))/4
      return r['known']+75*land+75*f(r['dv'],r['dvo'])/4
    print(mpk,wm,wr,score(fn))
print(rows[0]['mm'],rows[0]['mmo'])
def fb(r): return r['known']+75*(2*f(r['mm'],r['mmo'])+f(r['rg'],r['rgo']))/4+75*f(r['dv'],r['dvo'])/4
print('n',len(rows),'wrong side:',[(r['s'],r['o'],r['ty'][:4],round(r['ld']),round(fb(r))) for r in rows if (r['ld']>=50)!=(fb(r)>=50)])
