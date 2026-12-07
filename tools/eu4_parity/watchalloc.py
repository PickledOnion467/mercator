# Read-only dump of EU4's AI budget allocator (hardware execute breakpoints; no game memory is changed).
# Usage: python watchalloc.py OUT [stop_date e.g. 1445.3.1] [max_hits]
# Breaks on FUN_140123ae0 (surplus allocation: RCX = &{country id, entries begin, end}, R8 = &surplus) and on
# FUN_140123190 (after the deficit cut; RCX = the same record). For each hit logs: date, A or B, tag, surplus (A),
# the 6-int entries {post, min, ?, max, priority, priority2} and the country's posts +0x430..+0x45c and treasury +0xbb0.
# Then clears the registers and detaches; the game keeps running.
import ctypes, ctypes.wintypes as W, struct, sys, time, re
out = open(sys.argv[1], 'w')
stop = sys.argv[2] if len(sys.argv) > 2 else '1445.3.1'; maxhits = int(sys.argv[3]) if len(sys.argv) > 3 else 20000
k32 = ctypes.WinDLL('kernel32', use_last_error=True); psapi = ctypes.WinDLL('psapi', use_last_error=True)
k32.ReadProcessMemory.argtypes = [W.HANDLE, ctypes.c_void_p, ctypes.c_void_p, ctypes.c_size_t, ctypes.POINTER(ctypes.c_size_t)]
k32.GetThreadContext.argtypes = [W.HANDLE, ctypes.c_void_p]; k32.SetThreadContext.argtypes = [W.HANDLE, ctypes.c_void_p]
k32.WaitForDebugEvent.argtypes = [ctypes.c_void_p, W.DWORD]; k32.ContinueDebugEvent.argtypes = [W.DWORD, W.DWORD, W.DWORD]
k32.SuspendThread.argtypes = [W.HANDLE]; k32.ResumeThread.argtypes = [W.HANDLE]; k32.CloseHandle.argtypes = [W.HANDLE]
def findpid():
    arr = (W.DWORD * 4096)(); nd = W.DWORD(); psapi.EnumProcesses(arr, ctypes.sizeof(arr), ctypes.byref(nd))
    for pid in arr[:nd.value // 4]:
        h = k32.OpenProcess(0x1F0FFF, False, pid)
        if not h: continue
        b = ctypes.create_unicode_buffer(260)
        if psapi.GetModuleBaseNameW(h, None, b, 260) and b.value.lower() == 'eu4.exe': return pid, h
        k32.CloseHandle(h)
    return None, None
pid, h = None, None
while not pid: pid, h = findpid(); time.sleep(1)
mods = (ctypes.c_void_p * 1024)(); nd = W.DWORD(); psapi.EnumProcessModulesEx(h, mods, ctypes.sizeof(mods), ctypes.byref(nd), 3); base = mods[0]
def read(a, n):
    b = ctypes.create_string_buffer(n); g = ctypes.c_size_t()
    return b.raw[:g.value] if k32.ReadProcessMemory(h, ctypes.c_void_p(a), b, n, ctypes.byref(g)) else None
def q(a):
    b = read(a, 8); return struct.unpack('<Q', b)[0] if b else 0
def i32(a):
    b = read(a, 4); return struct.unpack('<i', b)[0] if b else None
rel = lambda x: base + x - 0x140000000
def dateval():
    g = q(rel(0x14233fe78)); return i32(g + 0x1dd0) if g else None
def ymd(v):
    d = v // 24; y = d // 365; r = d % 365; cum = [0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334, 365]
    m = max(i for i in range(12) if cum[i] <= r); return '%d.%d.%d' % (y - 5000, m + 1, r - cum[m] + 1)
def todv(s):
    y, m, d = map(int, s.split('.')); cum = [0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334]
    return ((y + 5000) * 365 + cum[m - 1] + d - 1) * 24
while True:  # attach only once the game is running (attaching during loading makes eu4.exe quit)
    dv = dateval()
    if dv and dv >= todv('1444.11.11') and dv < todv('1821.1.1'): break
    time.sleep(0.5)
time.sleep(3)
TAGRE = re.compile(rb'([A-Z][A-Z0-9]{2})\x00')
tagcache = {}
def country(idx):
    p = q(rel(0x14233d8d0)); cp = q(q(p + 0x118) + 8 * idx)
    if cp not in tagcache:
        m = TAGRE.search(read(cp + 0x20, 8) or b''); tagcache[cp] = m.group(1).decode() if m else '?'
    return cp, tagcache[cp]
bps = [rel(0x140123ae0), rel(0x140123190)]
out.write('attach %s date %s base %#x\n' % (pid, ymd(dateval()), base)); out.flush()
# x64 CONTEXT: flags 0x30, EFlags 0x44, Dr0..Dr3 0x48.., Dr6 0x68, Dr7 0x70, Rcx 0x80, Rsp 0x98, R8 0xb8, Rip 0xf8
raw = ctypes.create_string_buffer(0x4d0 + 16); ctxa = (ctypes.addressof(raw) + 15) & ~15
cbuf = lambda: (ctypes.c_char * 0x4d0).from_address(ctxa)
def ctx_get(th):
    ctypes.memset(ctxa, 0, 0x4d0); struct.pack_into('<I', cbuf(), 0x30, 0x100013)
    return k32.GetThreadContext(th, ctxa)
dr7 = 0
for i in range(len(bps)): dr7 |= (1 << (2 * i))  # execute: RW=00, LEN=00
def setdr(th, on):
    k32.SuspendThread(th)
    if ctx_get(th):
        c = cbuf(); struct.pack_into('<I', c, 0x30, 0x100010)
        for i in range(4): struct.pack_into('<Q', c, 0x48 + 8 * i, bps[i] if on and i < len(bps) else 0)
        struct.pack_into('<Q', c, 0x70, dr7 if on else 0); struct.pack_into('<Q', c, 0x68, 0)
        k32.SetThreadContext(th, ctxa)
    k32.ResumeThread(th)
if not k32.DebugActiveProcess(pid): out.write('attach failed %d\n' % ctypes.get_last_error()); sys.exit(1)
k32.DebugSetProcessKillOnExit(False)
threads = {}; ev = ctypes.create_string_buffer(176); hits = 0; stopv = todv(stop)
textlo, texthi = base, base + 0x2400000
done = False
def posts(cp):
    b = read(cp + 0x430, 0x30) or b'\0' * 0x30
    return ' '.join(map(str, struct.unpack('<12i', b))) + ' T ' + str(i32(cp + 0xbb0))
while True:
    if not k32.WaitForDebugEvent(ev, 1000):
        dv = dateval()
        if done or (dv and dv >= stopv) or hits >= maxhits: break
        continue
    code, epid, tid = struct.unpack_from('<III', ev, 0); u = 16; cont = 0x00010002
    if code == 3:
        hf, hp, ht = struct.unpack_from('<QQQ', ev, u); threads[tid] = ht; setdr(ht, True)
        if hf: k32.CloseHandle(hf)
    elif code == 2:
        ht = struct.unpack_from('<Q', ev, u)[0]; threads[tid] = ht; setdr(ht, True)
    elif code == 4: threads.pop(tid, None)
    elif code == 6:
        hf = struct.unpack_from('<Q', ev, u)[0]
        if hf: k32.CloseHandle(hf)
    elif code == 5: done = True
    elif code == 1:
        ecode = struct.unpack_from('<I', ev, u)[0]; eaddr = struct.unpack_from('<Q', ev, u + 16)[0]
        if ecode == 0x80000004 and tid in threads:
            th = threads[tid]; ctx_get(th); c = cbuf()
            rip = struct.unpack_from('<Q', c, 0xf8)[0]; rcx = struct.unpack_from('<Q', c, 0x80)[0]; r8 = struct.unpack_from('<Q', c, 0xb8)[0]
            if rip in bps:
                rec = read(rcx, 24) or b'\0' * 24
                cid, beg, end = struct.unpack('<QQQ', rec); idx = (cid >> 32) & 0xffff
                if idx >= 0x8000: idx -= 0x10000
                cp, tag = country(idx)
                ents = []
                if beg and end and 0 < end - beg <= 24 * 20:
                    e = read(beg, end - beg) or b''
                    for k in range(0, len(e) // 24): ents.append('/'.join(map(str, struct.unpack_from('<6i', e, 24 * k))))
                dv = dateval()
                if rip == bps[0]:
                    out.write('%s A %s surplus %s ents %s posts %s\n' % (ymd(dv), tag, i32(r8), ' '.join(ents), posts(cp)))
                else:
                    out.write('%s B %s posts %s\n' % (ymd(dv), tag, posts(cp)))
                hits += 1
            # resume past the execute breakpoint: set RF
            c = cbuf(); struct.pack_into('<I', c, 0x30, 0x100011)
            ef = struct.unpack_from('<I', c, 0x44)[0]; struct.pack_into('<I', c, 0x44, ef | 0x10000); struct.pack_into('<Q', c, 0x68, 0)
            k32.SetThreadContext(th, ctxa)
            if hits % 200 == 0: out.flush()
        elif ecode == 0x80000003 and eaddr and not (textlo <= eaddr < texthi): pass
        else: cont = 0x80010001
    k32.ContinueDebugEvent(epid, tid, cont)
    if hits >= maxhits or done: break
    if hits % 50 == 0:
        dv = dateval()
        if dv and dv >= stopv: break
for th in list(threads.values()): setdr(th, False)
while k32.WaitForDebugEvent(ev, 200):
    code, epid, tid = struct.unpack_from('<III', ev, 0)
    k32.ContinueDebugEvent(epid, tid, 0x00010002 if code != 1 else 0x80010001)
k32.DebugActiveProcessStop(pid)
out.write('detached hits %d date %s\n' % (hits, ymd(dateval() or 0))); out.close()
