import os,subprocess,sys
S=os.path.dirname(os.path.abspath(__file__)); G=r'D:\SteamLibrary\steamapps\common\Victoria 2'; T=r'C:\Users\user\OneDrive\Desktop\Project-Alice-1.1.4-Rust-Phase1-Full\Project-Alice-1.1.4\build-rust-shadow-fixed\tests\Release\tests_project.exe'
SC=os.path.join(S,'mpdata','scenarios')
for src,name in (('A04350B6-0.bin','EC0D0D00-0.bin'),('259E40B6-0.bin','EC0F0F00-0.bin')):
    b=open('C:/Users/user/OneDrive/Documents/Project Alice/scenarios/'+src,'rb').read(1200)
    m='mod\\'.encode('utf-16le'); i=b.index(m); ok=lambda p: 32<=int.from_bytes(b[p:p+2],'little')<127
    j=i
    while ok(j): j+=2
    k=i
    while ok(k-2): k-=2
    r=b[k:j].decode('utf-16le'); print(repr(r))
    p=subprocess.run([T,'[make-scenario]'],cwd=G,env=dict(os.environ,ALICE_MAKE_SCENARIO_ROOTS=r,ALICE_MAKE_SCENARIO_NAME=name,ALICE_DATA_DIR=os.path.join(S,'mpdata')),capture_output=True,text=True,errors='replace')
    print(p.returncode,p.stdout[-400:]); print([(x,os.path.getsize(os.path.join(SC,x))) for x in os.listdir(SC)])
