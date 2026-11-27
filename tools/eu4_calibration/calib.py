import sys,re,collections,statistics,os
sys.path.insert(0,os.path.dirname(__file__)); import eu4save as e
E=r'D:/SteamLibrary/steamapps/common/Europa Universalis IV'
def blocks(text):
    # top-level key = { ... } blocks with brace matching
    out={}; i=0; n=len(text)
    for m in re.finditer(r'(?m)^(\w+)\s*=\s*\{',text):
        depth=0; j=m.end()-1
        for k in range(j,n):
            c=text[k]
            if c=='{': depth+=1
            elif c=='}':
                depth-=1
                if depth==0: out[m.group(1)]=text[j+1:k]; break
    return out
def strip(t): return re.sub(r'#[^\n]*','',t)
B={}
for f in os.listdir(E+'/common/buildings'): B.update(blocks(strip(open(E+'/common/buildings/'+f,encoding='latin-1').read())))
def bmod(name,key):
    b=B.get(name,''); total=0.0
    m=re.search(r'modifier\s*=\s*\{([^}]*)\}',b)
    if m:
        v=re.search(key+r'\s*=\s*([\d.\-]+)',m.group(1))
        if v: total+=float(v.group(1))
    # Manufactories (a `manufactory = { goods }` list) also carry the shared `manufactory` building's modifier.
    if name!='manufactory' and re.search(r'manufactory\s*=\s*\{',b): total+=bmod('manufactory',key)
    return total
def load(save):
    t,P=e.provinces(save)
    cs=t.index('\ncountries={'); ce=t.index('\n}\n',cs); sec=t[cs:ce]; C={}
    for m in re.finditer(r'\n\t(\w{3})=\{\n',sec):
        s=m.end(); en=sec.find('\n\t}\n',s); C[m.group(1)]=sec[s:en]
    return t,P,C
def ledger(b):
    l=re.search(r'\n\t\tledger=\{[^}]*?income=\{\s*([^}]*)\}',b); return [float(x) for x in l.group(1).split()] if l else None
def pbuildings(b):
    m=re.search(r'\n\t\tbuildings=\{([^}]*)\}',b); return re.findall(r'(\w+)=yes',m.group(1)) if m else []
