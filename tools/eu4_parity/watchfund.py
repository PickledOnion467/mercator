# Read-only write-watch on EU4 country fields (hardware data breakpoints, no game memory is changed).
# Usage: python watchfund.py OUT "FRA:0x408,FRA:0x404,RIG:0x408,ALB:0x408" [stop_date e.g. 1444.12.20] [max_hits]
# Waits for eu4.exe, attaches as a debugger, sets DR0-DR3 (write, 4 bytes) on every thread, logs
# date, tag, field, old->new value, RIP and return addresses inside eu4.exe, then clears the
# registers and detaches (the game keeps running).
import ctypes, ctypes.wintypes as W, struct, sys, time, re
out = open(sys.argv[1], 'w'); specs = [s.split(':') for s in sys.argv[2].split(',')][:4]
stop = sys.argv[3] if len(sys.argv) > 3 else '1444.12.20'; maxhits = int(sys.argv[4]) if len(sys.argv) > 4 else 3000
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
while True:
    dv = dateval()
    if dv and dv > 1000000: break
    time.sleep(0.5)
TAGRE = re.compile(rb'([A-Z][A-Z0-9]{2})\x00')
while True:
    p = q(rel(0x14233d8d0)); arr = q(p + 0x118); n = i32(p + 0x120) or 0; tags = {}
    for i in range(n):
        cp = q(arr + 8 * i); m = TAGRE.search(read(cp + 0x20, 8) or b'')
        if m and m.group(1).decode() not in tags: tags[m.group(1).decode()] = cp
    if all(t in tags for t, _ in specs): break
    time.sleep(0.5)
addrs = []
for t, off in specs:
    addrs.append((t, int(off, 16), tags[t] + int(off, 16)))
out.write('attach %s date %s base %#x\n' % (pid, ymd(dateval()), base))
for t, o, a in addrs: out.write('watch %s +%#x at %#x value %s\n' % (t, o, a, i32(a)))
out.flush()
# x64 CONTEXT: flags 0x30, Dr0..Dr3 0x48..0x60, Dr6 0x68, Dr7 0x70, Rsp 0x98, Rip 0xf8; size 0x4d0, 16-aligned
raw = ctypes.create_string_buffer(0x4d0 + 16); ctxa = (ctypes.addressof(raw) + 15) & ~15
def ctx_get(th):
    ctypes.memset(ctxa, 0, 0x4d0); struct.pack_into('<I', (ctypes.c_char * 0x4d0).from_address(ctxa), 0x30, 0x100011)
    return k32.GetThreadContext(th, ctxa)
cbuf = lambda: (ctypes.c_char * 0x4d0).from_address(ctxa)
dr7 = 0
for i in range(len(addrs)): dr7 |= (1 << (2 * i)) | (0b1101 << (16 + 4 * i))  # write, 4 bytes
def setdr(th, on):
    k32.SuspendThread(th)
    if ctx_get(th):
        c = cbuf(); struct.pack_into('<I', c, 0x30, 0x100010)
        for i in range(4): struct.pack_into('<Q', c, 0x48 + 8 * i, addrs[i][2] if on and i < len(addrs) else 0)
        struct.pack_into('<Q', c, 0x70, dr7 if on else 0); struct.pack_into('<Q', c, 0x68, 0)
        k32.SetThreadContext(th, ctxa)
    k32.ResumeThread(th)
if not k32.DebugActiveProcess(pid): out.write('attach failed %d\n' % ctypes.get_last_error()); sys.exit(1)
k32.DebugSetProcessKillOnExit(False)
threads = {}; ev = ctypes.create_string_buffer(176); hits = 0; last = {a[2]: i32(a[2]) for a in addrs}; stopv = todv(stop)
textlo, texthi = base, base + 0x2400000
done = False; t0 = time.time()
while True:
    if not k32.WaitForDebugEvent(ev, 1000):
        dv = dateval()
        if done or (dv and dv >= stopv) or hits >= maxhits: break
        continue
    code, epid, tid = struct.unpack_from('<III', ev, 0); u = 16; cont = 0x00010002  # DBG_CONTINUE
    if code == 3:   # create process: hFile, hProcess, hThread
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
            th = threads[tid]; ctx_get(th); c = cbuf(); d6 = struct.unpack_from('<Q', c, 0x68)[0]
            rip = struct.unpack_from('<Q', c, 0xf8)[0]; rsp = struct.unpack_from('<Q', c, 0x98)[0]
            stk = read(rsp, 0x400) or b''; rets = []
            for k in range(0, len(stk), 8):
                v = struct.unpack_from('<Q', stk, k)[0]
                if textlo <= v < texthi: rets.append(v - base + 0x140000000)
            dv = dateval()
            for i, (t, o, a) in enumerate(addrs):
                if d6 & (1 << i):
                    nv = i32(a); out.write('%s %s +%#x %s->%s rip %#x ret %s\n' % (ymd(dv) if dv else '?', t, o, last[a], nv,
                        rip - base + 0x140000000, ' '.join('%#x' % r for r in rets[:14]))); last[a] = nv; hits += 1
            out.flush()
            c = cbuf(); struct.pack_into('<I', c, 0x30, 0x100010); struct.pack_into('<Q', c, 0x68, 0); k32.SetThreadContext(th, ctxa)
        elif ecode == 0x80000003 and eaddr and not (textlo <= eaddr < texthi): pass  # attach break-in
        else: cont = 0x80010001  # DBG_EXCEPTION_NOT_HANDLED
    k32.ContinueDebugEvent(epid, tid, cont)
    dv = dateval()
    if done or (dv and dv >= stopv) or hits >= maxhits: break
for th in list(threads.values()): setdr(th, False)
# drain pending events once so no thread is left waiting
while k32.WaitForDebugEvent(ev, 200):
    code, epid, tid = struct.unpack_from('<III', ev, 0)
    k32.ContinueDebugEvent(epid, tid, 0x00010002 if code != 1 else 0x80010001)
k32.DebugActiveProcessStop(pid)
out.write('detached hits %d date %s\n' % (hits, ymd(dateval() or 0))); out.close()
