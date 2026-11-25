import re,glob
for f in sorted(glob.glob('v2/*.v2')):
    t=open(f,encoding='latin1').read()
    c=re.split(r'\n(?=[A-Z][A-Z0-9]{2}=\n)',t); reb=[b for b in c if b.startswith('REB=')]
    n=sum(len(re.findall(r'\n\t\tregiment=',b)) for b in reb); a=sum(len(re.findall(r'\n\tarmy=',b)) for b in reb)
    allr=len(re.findall(r'\n\t\tregiment=',t)); occ=len(re.findall(r'\n\tcontroller="REB"',t))
    fac=re.findall(r'\nrebel_faction=\n\{(.*?)\n\}',t,re.S)
    print(t[:20].split()[0],'REB regiments',n,'armies',a,'all regiments',allr,'REB controlled provinces',occ,'factions',len(fac))
    if fac: print('   ',re.sub(r'\s+',' ',fac[0])[:500])
