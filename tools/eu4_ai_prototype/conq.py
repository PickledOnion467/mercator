import zipfile,re,collections,sys,json
f=sys.argv[1]
d=zipfile.ZipFile(f).read('gamestate').decode('latin1')
cs=d.find('\ncountries={'); ce=d.find('\nactive_advisors=',cs)
parts=dict(zip(*[iter(re.split(r'\n\t([A-Z0-9-]{3})=\{',d[cs:ce])[1:])]*2))
s=d.find('\nprovinces={'); e=d.find('\ncountries={',s)
blocks=re.split(r'\n-(\d+)=\{',d[s:e]); P={}
for k in range(1,len(blocks),2):
  b=blocks[k+1]; o=re.search(r'\n\t\towner="(\w+)"',b); n=re.search(r'name="([^"]*)"',b)
  cores=re.search(r'\n\t\tcores=\{([^}]*)\}',b); claims=re.search(r'\n\t\tclaims=\{([^}]*)\}',b)
  P[blocks[k]]=dict(owner=o.group(1) if o else None,name=n.group(1) if n else '',cores=cores.group(1).split() if cores else [],claims=claims.group(1).split() if claims else [])
out={}
for t,b in parts.items():
  m=re.search(r'\n\t\tai=\{(.*?)\n\t\t\}',b,re.S)
  if not m: continue
  out[t]=[(int(i),int(v)) for i,v in re.findall(r'conquer_prov=\{\s*id=(\d+)\s*value=(-?\d+)',m.group(1))]
json.dump({'conq':out,'prov':P},open(sys.argv[2],'w'))
for t in sys.argv[3:]:
  print(t,[(i,v,P[str(i)]['owner'],P[str(i)]['name'],'core' if t in P[str(i)]['cores'] else '', 'claim' if t in P[str(i)]['claims'] else '') for i,v in out.get(t,[])])
