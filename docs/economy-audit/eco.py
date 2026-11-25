import os,sys
S=os.path.dirname(os.path.abspath(__file__)); name=sys.argv[1]; out=os.path.join(S,sys.argv[2]); days=[int(x) for x in sys.argv[3].split(',')]; save=sys.argv[4] if len(sys.argv)>4 else None; sys.argv=['x',name]
if os.path.exists(out): os.remove(out)
exec(open(os.path.join(S,'mptest.py')).read().split("try:\n    sv=run")[0])
try:
    sv=run('server',2985,'-server','-port','2984','-password','pw','-autosave','none'); time.sleep(3)
    if save: print(sv('load '+save)); time.sleep(2)
    sv('start'); wait(lambda:sv.st()['in_game'],30); done=0
    for d in days:
        while done<d: sv('step'); done+=1
        time.sleep(1); sv('econ '+out)
    print(sv.st()['date'])
finally:
    for p in procs.values():
        if p.poll() is None: p.kill()
