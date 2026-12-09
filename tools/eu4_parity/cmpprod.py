import zipfile,re
d=zipfile.ZipFile(r'C:/Users/user/OneDrive/Documents/Paradox Interactive/Europa Universalis IV/save games/France1445_02_02.eu4').read('gamestate').decode('latin1')
s=d.find('\ncountries={'); e=d.find('\nactive_advisors=',s); c=d[s:e]
save={}
parts=re.split(r'\n\t([A-Z0-9-]{3})=\{',c)
for k in range(1,len(parts),2):
  m=re.search(r'lastmonthincometable=\{\s*([0-9.\s]+)\}',parts[k+1])
  if m: save[parts[k]]=float(m.group(1).split()[1])
ok=0;bad=[]
for line in open(__import__('sys').argv[1]):
  f=line.split(); t=f[0]; tax=float(f[4])
  if t not in save or save[t]==0: continue
  r=tax/save[t]
  if abs(r-1)<=0.02: ok+=1
  else: bad.append((t,round(tax,2),round(save[t],2),round(r,3)))
print('production within 2%:',ok,'of',ok+len(bad)); bad.sort(key=lambda x:-abs(x[3]-1)); print(bad[:20])
import statistics; print('median ratio', statistics.median([b[3] for b in bad]))
