import zipfile,re,collections,glob,json,sys
MD="D:/SteamLibrary/steamapps/common/Europa Universalis IV/missions/"
# parse missions: series -> missions {key: (required, trigger_text, ai_weight_factor)}
def blocks(s,i):
  d=0; j=i
  while j<len(s):
    if s[j]=='{': d+=1
    elif s[j]=='}':
      d-=1
      if d==0: return j
    j+=1
  return j
series={}
for f in glob.glob(MD+'*.txt'):
  s=open(f,encoding='latin1').read(); s=re.sub(r'#[^\n]*','',s)
  for m in re.finditer(r'(?m)^(\w+)\s*=\s*\{',s):
    e=blocks(s,m.end()-1); body=s[m.end():e]
    ms={}
    for mm in re.finditer(r'(?m)^\t(\w+)\s*=\s*\{',body):
      k=mm.group(1)
      if k in ('potential','potential_on_load','ai','trigger','effect'): continue
      e2=blocks(body,mm.end()-1); mb=body[mm.end():e2]
      req=re.search(r'required_missions\s*=\s*\{([^}]*)\}',mb)
      tr=re.search(r'\n\t\ttrigger\s*=\s*\{',mb)
      trig=mb[tr.end()-1:blocks(mb,tr.end()-1)+1] if tr else ''
      aw=re.search(r'ai_weight\s*=\s*\{\s*factor\s*=\s*([\d.]+)',mb)
      ms[k]=(req.group(1).split() if req else [],trig,float(aw.group(1)) if aw else None)
    series[m.group(1)]=ms
d=zipfile.ZipFile('England1444_11_13.eu4').read('gamestate').decode('latin1')
cs=d.find('\ncountries={'); ce=d.find('\nactive_advisors=',cs)
parts=dict(zip(*[iter(re.split(r'\n\t([A-Z0-9-]{3})=\{',d[cs:ce])[1:])]*2))
D=json.load(open(sys.argv[1])); P={int(k):v for k,v in D['P'].items()}; C=D['C']; M={int(k):v for k,v in D['M'].items()}
MIS={}
hit=collections.Counter(); total=collections.Counter(); wvals=collections.Counter()
for t,b in parts.items():
  cm=re.search(r'country_missions=\{(.*?)\n\t\t\}',b,re.S)
  if not cm or t not in C: continue
  done=set(re.findall(r'"(\w+)"',(re.search(r'completed_missions=\{([^}]*)\}',b) or [None,''])[1] if re.search(r'completed_missions=\{([^}]*)\}',b) else ''))
  pred={}
  for ser in re.findall(r'(\w+)',cm.group(1)):
    if ser in ('mission_slot',): continue
    for k,(req,trig,aw) in series.get(ser,{}).items():
      if k in done or not all(r in done for r in req): continue
      ps=[int(x) for x in re.findall(r'(?<![\w.])(\d{1,4})\s*=\s*\{',trig)]
      ps+=[int(x) for x in re.findall(r'(?:owns|owns_core_province|owns_or_non_sovereign_subject_of|controls|owns_or_subject_of)\s*=\s*(\d{1,4})',trig)]
      for a in re.findall(r'(\w+_(?:area|region))\s*=\s*\{',trig):
        ps+=[q for q,mm in M.items() if mm['area']==a or mm['region']==a]
      for p in set(ps):
        if P.get(p,{}).get('owner') not in (t,None): pred[p]=pred.get(p,0)+(aw if aw else 1)
  MIS[t]=pred
  for p,val in C[t]['conq']:
    if True:
      total[val]+=1
      if p in pred: hit[val]+=1; wvals[(val,pred[p])]+=1
print('explained',sum(hit.values()),'of',sum(total.values()))
ex=collections.Counter((v if v in (1,2,30,60,400) else 'o', v==w) for (v,w),n in wvals.items() for _ in range(n)); print(ex)

json.dump({t:{str(k):v for k,v in d.items()} for t,d in MIS.items()},open(sys.argv[2],'w'))
