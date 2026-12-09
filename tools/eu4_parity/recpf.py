import sys,zipfile,re
d=zipfile.ZipFile(r'C:/Users/user/OneDrive/Documents/Paradox Interactive/Europa Universalis IV/save games/France1445_02_02.eu4').read('gamestate').decode('latin1')
c0=d.find('\ncountries={'); sv={}
for m in re.finditer(r'\n\t(\w{3})=\{\n(.*?)\n\t\}',d[c0:],re.S):
  le=re.search(r'lastyearexpense=\{\s*([^}]*)\}',m.group(2))
  if le: sv[m.group(1)]=list(map(float,le.group(1).split()))
# LEDGER=yearledger compares Mercator's emulation of EU4's rolling table (closed months, the start twice) instead of
# its cumulative ledger.
import os
key=os.environ.get('LEDGER','ledger')+' '
mc={}
for l in open(sys.argv[1]):
  if l.startswith(key):
    a,b=l.split('|'); mc[a.split()[1]]=list(map(float,b.split()))
S=sum(1 for t in mc if t in sv and sv[t][11]>0); M=sum(1 for t in mc if mc[t][11]>0)
both=sum(1 for t in mc if t in sv and sv[t][11]>0 and mc[t][11]>0)
print('save recruiters',S,'merc',M,'both',both,'save total',round(sum(sv[t][11] for t in mc if t in sv)),'merc total',round(sum(mc[t][11] for t in mc)))
import collections
c=collections.Counter(round(mc[t][11]/10) for t in mc if mc[t][11]>0); print('merc regiments-ish dist',sorted(c.items()))
