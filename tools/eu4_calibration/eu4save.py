import re
def provinces(path):
    t=open(path,encoding='latin-1').read()
    out={}
    for m in re.finditer(r'\n-(\d+)=\{\n',t):
        start=m.end(); end=t.find('\n\t}\n',start); b=t[start:end]
        out[int(m.group(1))]=b
    return t,out
def num(b,key,default=0.0):
    m=re.search(r'\n\t\t'+key+r'=([\d.\-]+)',b); return float(m.group(1)) if m else default
def owner(b):
    m=re.search(r'\n\t\towner="(\w+)"',b); return m.group(1) if m else None
def cores(b):
    m=re.search(r'\n\t\tcores=\{([^}]*)\}',b); return m.group(1).replace('"','').split() if m else []
