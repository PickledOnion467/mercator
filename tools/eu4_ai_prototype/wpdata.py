import zipfile,re,collections,json,sys
f=sys.argv[1]
d=zipfile.ZipFile(f).read('gamestate').decode('latin1')
cs=d.find('\ncountries={'); ce=d.find('\nactive_advisors=',cs)
parts=dict(zip(*[iter(re.split(r'\n\t([A-Z0-9-]{3})=\{',d[cs:ce])[1:])]*2))
s=d.find('\nprovinces={'); e=d.find('\ncountries={',s)
blocks=re.split(r'\n-(\d+)=\{',d[s:e]); P={}
def g(b,k):
  m=re.search(r'\n\t\t%s=("?)([^"\n]*)\1'%k,b); return m.group(2) if m else None
for k in range(1,len(blocks),2):
  b=blocks[k+1]
  lst=lambda key: (re.search(r'\n\t\t%s=\{([^}]*)\}'%key,b).group(1).split() if re.search(r'\n\t\t%s=\{([^}]*)\}'%key,b) else [])
  P[int(blocks[k])]=dict(owner=g(b,'owner'),cores=lst('cores'),claims=lst('claims'),culture=g(b,'culture'),religion=g(b,'religion'),
    tax=float(g(b,'base_tax') or 0),prod=float(g(b,'base_production') or 0),mp=float(g(b,'base_manpower') or 0),hre=g(b,'hre')=='yes',trade=g(b,'trade'),autonomy=float(g(b,'local_autonomy') or 0))
C={}
for t,b in parts.items():
  ai=re.search(r'\n\t\tai=\{(.*?)\n\t\t\}',b,re.S)
  C[t]=dict(capital=int(g(b,'capital') or 0),culture=g(b,'primary_culture'),religion=g(b,'religion'),
    personality=(re.search(r'personality="(\w+)"',ai.group(1)).group(1) if ai and 'personality' in ai.group(1) else None),
    conq=[(int(i),int(v)) for i,v in re.findall(r'conquer_prov=\{\s*id=(\d+)\s*value=(-?\d+)',ai.group(1))] if ai else [],
    overlord=g(b,'overlord'), rank=int(g(b,'government_rank') or 0))
M={}
for l in open(sys.argv[2]):
  x=l.split(); M[int(x[0])]=dict(area=x[1],region=x[2],superregion=x[3],continent=x[4],node=int(x[5]),coastal=x[6]=='1',hre=x[7]=='1',water=x[8]=='1',x=float(x[9])*5632,y=float(x[10])*2048,nb=[int(v) for v in x[11:]])
json.dump(dict(P=P,C=C,M=M),open(sys.argv[3],'w'))
print(len(P),len(C),len(M))
