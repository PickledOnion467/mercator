import re,glob
for f in sorted(glob.glob('v2/*.v2')):
    t=open(f,encoding='latin1').read(); print('==',t[:20].split()[0])
    c=re.split(r'\n(?=[A-Z][A-Z0-9]{2}=\n)',t); rows=[]
    for b in c[1:]:
        inc=re.search(r'\n\tincomes=\s*\{([^}]*)\}',b); ex=re.search(r'\n\texpenses=\s*\{([^}]*)\}',b); tb=re.search(r'\n\ttax_base=([\d.]+)',b)
        if inc and ex and tb:
            I=[float(x) for x in inc.group(1).split()];E=[float(x) for x in ex.group(1).split()]
            tx=[re.search(r'\n\t%s_tax=.*?current=([\d.]+).*?total=([\d.]+)'%k,b,re.S) for k in('poor','middle','rich')]
            sp=[re.search(r'\n\t%s=\s*\{.*?current=([\d.]+)'%k,b,re.S) for k in('education_spending','crime_fighting','social_spending','military_spending')]
            rows.append((float(tb.group(1)),b[:3],['%.0f'%x for x in I],['%.0f'%x for x in E],[m and m.group(1)[:4]for m in tx],[m and m.group(1)[:4] for m in sp]))
    for r in sorted(rows,reverse=True)[:10]: print(r)
    print('world incomes',[ '%.0f'%sum(float(r[2][i]) for r in rows if len(r[2])>i) for i in range(10)],'exp',['%.0f'%sum(float(r[3][i]) for r in rows if len(r[3])>i) for i in range(11)])
