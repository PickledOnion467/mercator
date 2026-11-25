import re,sys,glob,json
goods=None
def blk(t,i): # matching brace from i
    j=t.index('{',i);d=0
    for m in re.compile(r'[{}]').finditer(t,j):
        d+=1 if m.group()=='{' else -1
        if d==0: return t[j+1:m.start()]
for f in sorted(glob.glob('v2/*.v2')):
    t=open(f,encoding='latin1').read(); date=re.match(r'date="([\d.]+)"',t).group(1)
    w=blk(t,t.index('worldmarket=')); P=dict((a,float(b)) for a,b in re.findall(r'(\w+)=([\d.]+)',blk(w,w.index('price_pool='))))
    S=dict((a,float(b)) for a,b in re.findall(r'(\w+)=([\d.]+)',blk(w,w.index('supply_pool='))))
    pops=re.findall(r'\n\t(\w+)=\s*\{\s*\n\t\tid=\d+\s*\n\t\tsize=(\d+)(.*?)\n\t\}',t,re.S)
    agg={};tot=[0]*8
    for ty,sz,b in pops:
        sz=int(sz); g=lambda k:(lambda m: float(m.group(1)) if m else 0.0)(re.search(r'\n\t\t'+k+r'=([-\d.]+)',b))
        v=[sz,sz*g('life_needs'),sz*g('everyday_needs'),sz*g('luxury_needs'),sz*g('mil'),sz*g('con'),g('money'),sz if g('mil')>=8 else 0]
        a=agg.setdefault(ty,[0]*8)
        for i in range(8): a[i]+=v[i]; tot[i]+=v[i]
    print('==',date,'pops(4x)',tot[0],'life %.2f ev %.2f lx %.2f mil %.2f con %.2f cash/100k %.1f rebels>=8: %.2fM(adult)'%(*[tot[i]/tot[0] for i in range(1,6)],tot[6]/tot[0]*1e5,tot[7]/1e6))
    for k,a in sorted(agg.items(),key=lambda x:-x[1][0]): print('   %-12s %8.2fM life %.2f ev %.2f lx %.2f mil %.2f cash/100k %.1f'%(k,a[0]/1e6,*[a[i]/a[0] for i in (1,2,3,4)],a[6]/a[0]*1e5))
    json.dump([date,P,S],open('v2/'+date+'.json','w'))
    # countries
    rows=[]
    for m in re.finditer(r'\n([A-Z][A-Z0-9]{2})=\s*\{',t):
        c=blk(t,m.start())
        if len(c)<20000: continue
        inc=re.search(r'\n\tincomes=\s*\{\s*([\d. -]+)\}',c); ex=re.search(r'\n\texpenses=\s*\{\s*([\d. -]+)\}',c); tb=re.search(r'tax_base=([\d.]+)',c)
        if inc and ex: rows.append((float(tb.group(1)),m.group(1),inc.group(1).split(),ex.group(1).split(),re.search(r'\n\tmoney=([-\d.]+)',c).group(1)))
    for r in sorted(rows,reverse=True)[:8]: print('  ',r)
