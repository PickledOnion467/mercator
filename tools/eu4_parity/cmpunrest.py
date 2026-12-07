import zipfile,re,sys,collections
d=zipfile.ZipFile(r'C:/Users/user/OneDrive/Documents/Paradox Interactive/Europa Universalis IV/save games/France1445_02_02.eu4').read('gamestate').decode('latin1')
cs=d.find('\ncountries={'); ce=d.find('\nactive_advisors=',cs)
parts=dict(zip(*[iter(re.split(r'\n\t([A-Z0-9-]{3})=\{',d[cs:ce])[1:])]*2))
save={t:float(re.search(r'\n\t\taverage_unrest=([-\d.]+)',b).group(1)) for t,b in parts.items() if re.search(r'\n\t\taverage_unrest=',b)}
tot=collections.defaultdict(list)
for l in open(sys.argv[1]):
  f=l.split()
  if f and f[0]=='unrest': tot[f[2]].append(float(f[4].split('=')[1]))
ok=0; bad=[]
for t,v in tot.items():
  if t not in save: continue
  a=sum(v)/len(v)
  if abs(a-save[t])<=0.05: ok+=1
  else: bad.append((t,round(a,3),save[t],round(a-save[t],2)))
print('average unrest within 0.05:',ok,'of',ok+len(bad))
c=collections.Counter(round(b[3]*4)/4 for b in bad); print(sorted(c.items(),key=lambda x:-x[1])[:12])
for b in sorted(bad,key=lambda b:-abs(b[3]))[:int(sys.argv[2]) if len(sys.argv)>2 else 25]: print(b)
