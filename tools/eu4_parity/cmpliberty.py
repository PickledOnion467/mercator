# Mercator's computed liberty desire (economy dump "vals TAG ... liberty=X") against a reference save's cached_liberty_desire.
# usage (from the save games dir): SAVE=France1445_02_02.eu4 python cmpliberty.py <eco dump> [list]
import os,re,sys,zipfile,statistics
d=zipfile.ZipFile(os.environ.get('SAVE','France1445_02_02.eu4')).read('gamestate').decode('latin1'); p1=d.find('\ncountries={')
E={}
for m in re.finditer(r'\n\t(\w{3})=\{\n(.*?)\n\t\}',d[p1:],re.S):
  if m.group(1) in E: continue
  x=re.search(r'cached_liberty_desire=([-\d.]+)',m.group(2))
  if x: E[m.group(1)]=float(x.group(1))
M={}
for l in open(sys.argv[1]):
  if l.startswith('vals '):
    x=re.search(r' liberty=([-\d.e]+)',l)
    if x and float(x.group(1))>=0: M[l.split()[1]]=float(x.group(1))
both=[t for t in M if t in E]
e=[M[t]-E[t] for t in both]
print('liberty: %d subjects, merc-save quartiles %s, within 5: %d, same side of 50: %d'%(len(both),[round(x,1) for x in statistics.quantiles(e,n=4)],sum(abs(x)<5 for x in e),sum((M[t]>=50)==(E[t]>=50) for t in both)))
if len(sys.argv)>2:
  for t in sorted(both,key=lambda t:M[t]-E[t]): print(t,round(M[t],1),E[t])
