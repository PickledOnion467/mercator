# Writes "liberty TAG date value" comparison lines: each subject's cached_liberty_desire in the 1444 (2-day) and 1445 saves.
import zipfile,re,sys
P=r'C:/Users/user/OneDrive/Documents/Paradox Interactive/Europa Universalis IV/save games/'
for fn,date in (('England1444_11_13.eu4','1444.11.13'),('France1445_02_02.eu4','1445.2.2')):
  d=zipfile.ZipFile(P+fn).read('gamestate').decode('latin1'); p1=d.find('\ncountries={'); seen=set()
  for m in re.finditer(r'\n\t(\w{3})=\{\n(.*?)\n\t\}',d[p1:],re.S):
    if m.group(1) in seen: continue
    seen.add(m.group(1)); x=re.search(r'cached_liberty_desire=([-\d.]+)',m.group(2))
    if x and re.search(r'\n\t\toverlord="',m.group(2)): print('liberty',m.group(1),date,x.group(1))
