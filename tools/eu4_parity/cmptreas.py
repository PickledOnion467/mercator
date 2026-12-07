import sys,zipfile,re,collections
import os
d=zipfile.ZipFile(r'C:/Users/user/OneDrive/Documents/Paradox Interactive/Europa Universalis IV/save games/'+os.environ.get('SAVE','France1445_02_02.eu4')).read('gamestate').decode('latin1')
c0=d.find('\ncountries={'); sv={}
for m in re.finditer(r'\n\t(\w{3})=\{\n(.*?)\n\t\}',d[c0:],re.S):
  t=re.search(r'\n\t\ttreasury=([-\d.]+)',m.group(2))
  if t: sv[m.group(1)]=float(t.group(1))
mc={}
for l in open(sys.argv[1]):
  f=l.split()
  if len(f)>14 and f[0] in sv:
    try: mc[f[0]]=float(f[14])
    except: pass
diffs={k:mc[k]-sv[k] for k in mc}
print('within 1:',sum(abs(v)<1 for v in diffs.values()),'of',len(diffs),' within 5:',sum(abs(v)<5 for v in diffs.values()))
b=collections.Counter()
for v in diffs.values(): b['<-20' if v<-20 else '-20..-5' if v<-5 else '-5..-1' if v<-1 else '-1..1' if v<1 else '1..5' if v<5 else '5..20' if v<20 else '>20']+=1
print(dict(b))
for k,v in sorted(diffs.items(),key=lambda x:-abs(x[1]))[:int(sys.argv[2]) if len(sys.argv)>2 else 15]: print(k,round(mc[k],1),sv[k],round(v,1))
