import sys,zipfile,re,collections
# Usage: cmpledger.py <mercator economy dump> [TAGS] ; SAVE=<save.eu4> picks the save (default the 1445 comparison save).
import os
d=zipfile.ZipFile(os.environ.get('SAVE', r'C:/Users/user/OneDrive/Documents/Paradox Interactive/Europa Universalis IV/save games/France1445_02_02.eu4')).read('gamestate').decode('latin1')
c0=d.find('\ncountries={'); sv={}
for m in re.finditer(r'\n\t(\w{3})=\{\n(.*?)\n\t\}',d[c0:],re.S):
  b=m.group(2); li=re.search(r'lastyearincome=\{\s*([^}]*)\}',b); le=re.search(r'lastyearexpense=\{\s*([^}]*)\}',b)
  if li and le: sv[m.group(1)]=(list(map(float,li.group(1).split())),list(map(float,le.group(1).split())))
import os
key=os.environ.get('LEDGER','ledger')+' ' # LEDGER=yearledger: Mercator's emulation of EU4's rolling table
mc={}
for l in open(sys.argv[1]):
  if l.startswith(key):
    a,b=l.split('|'); f=a.split(); mc[f[1]]=(list(map(float,f[2:])),list(map(float,b.split())))
IN=['tax','prod','trade','gold','tariff','vassal','harbor','subs','repar','loan','gift','event','spoils','fleet','siphon','condot','know','blockade','loot']
EX=['adv_sal','interest','state','harbor','subs','repar','army','fleet','forts','colonial','mission','raise_army','build_fleet','build_fort','buildings','rebels','repaid','gift','hire_adv','events','peace','vassal','tariffs','loyal','officers','siphon','condot','corrupt','embrace','gp','know','tci']
for kind,names,idx in (('income',IN,0),('expense',EX,1)):
  print('==',kind,' slot: save total / merc total / countries with save>0 / merc>0 / |diff|<5% of the two')
  for i,n in enumerate(names):
    st=sum(sv[t][idx][i] for t in mc if t in sv and i<len(sv[t][idx])); mt=sum(mc[t][idx][i] for t in mc if i<len(mc[t][idx]))
    sn=sum(1 for t in mc if t in sv and i<len(sv[t][idx]) and sv[t][idx][i]>0); mn=sum(1 for t in mc if mc[t][idx][i]>0)
    sa=sum(v[idx][i] for v in sv.values() if i<len(v[idx])); ma=sum(v[idx][i] for v in mc.values() if i<len(v[idx]))
    if st or mt or sa or ma: print(f'{i:2} {n:11} {st:9.1f} {mt:9.1f} {sn:4} {mn:4}   all countries: save {sa:9.1f} merc {ma:9.1f}')
if len(sys.argv)>2:
  for t in sys.argv[2].split(','):
    print(t,'save inc',[round(x,1) for x in sv[t][0][:13]],'\n    merc inc',[round(x,1) for x in mc[t][0][:13]])
    print('    save exp',[(i,round(x,1)) for i,x in enumerate(sv[t][1]) if x],'\n    merc exp',[(i,round(x,1)) for i,x in enumerate(mc[t][1]) if x])
