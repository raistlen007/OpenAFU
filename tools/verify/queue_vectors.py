# Differential vectors for Delay (0xaa8fa) and the event queue (0xaa4bf): the ORIGINAL routines and the original list code
# run in an emulator; Execute (0xa92ee) is replaced by a scripted stand-in that returns a status and may re-enter Delay or the
# queue. Records the calls and the final queues. No game data.
# usage: python queue_vectors.py out.txt N      (needs /tmp/code.bin = dump of the original code object)
import struct, random, sys
from unicorn import *
from unicorn.x86_const import *
code = open('/tmp/code.bin', 'rb').read()[8:]
OBJ = 0x400000; MISC = 0x500000; STK = 0x600000; SENT = 0x700000; HEAP = 0x900000
WORLD = MISC
S = {}
mu = Uc(UC_ARCH_X86, UC_MODE_32)
mu.mem_map(0, 0x1000)   # Delay reads the id of a null object for its log line; DOS/4GW allows that
mu.mem_map(0x10000, 0xe0000); mu.mem_write(0x10000, code); mu.mem_map(0xf0000, 0x190000)
THUNK = 0x1000000; thunk_at = [THUNK]   # stand-in code is never written twice at one address: the emulator caches translated code
for a, sz in ((OBJ, 0x10000), (MISC, 0x10000), (STK, 0x10000), (SENT, 0x10000), (HEAP, 0x100000), (THUNK, 0x800000)): mu.mem_map(a, sz)
def u(n): return struct.unpack('<I', mu.mem_read(mu.reg_read(UC_X86_REG_ESP) + 4 + 4 * n, 4))[0]
def s(n): return struct.unpack('<i', mu.mem_read(mu.reg_read(UC_X86_REG_ESP) + 4 + 4 * n, 4))[0]
def ret(v):
    sp = mu.reg_read(UC_X86_REG_ESP); ra = struct.unpack('<I', mu.mem_read(sp, 4))[0]
    mu.reg_write(UC_X86_REG_ESP, sp + 4); mu.reg_write(UC_X86_REG_EAX, v & 0xffffffff); mu.reg_write(UC_X86_REG_EIP, ra)
def oid(addr): return S['ids'].get(addr, -999)
def T(x): S['trace'].append(x)
def i32(a): return struct.unpack('<i', mu.mem_read(a, 4))[0]
def ctx(a):
    ev, so, other, who, x, y = struct.unpack('<B3xIiiii', mu.mem_read(a, 0x18)); return '%d,%d,%d,%d,%d,%d' % (ev, oid(so), other, who, x, y)
def pack_ctx(c):
    ev, k, other, who, x, y = c; return struct.pack('<B3xIiiii', ev, S['objaddr'][k] if k >= 0 else 0, other, who, x, y)
def scratch(data):
    a = S['scr']; S['scr'] += (len(data) + 15) & ~15; mu.mem_write(a, data); return a
def hook(uc, addr, size, ud):
    r = 0
    if addr == 0x276ec: r = S['brk']; S['brk'] += (u(0) + 15) & ~15
    elif addr == 0x27714: pass
    elif addr == 0xb2829: mu.mem_write(u(0), bytes(mu.mem_read(u(1), u(2)))); r = u(0)
    elif addr == 0x24d94: T('f24d94(%d)' % s(0))
    elif addr == 0x24492: T('f24492(%d,%d)' % (s(0), s(1)))
    elif addr in (0x12e60, 0x1422c): S['fatal'] = True; uc.emu_stop()
    elif addr == 0xa92ee:
        T('exec(%d,%d,%d,%d,%d,%d;%d)' % (u(1) & 0xff, oid(u(0)), s(3), s(2), s(4), s(5), i32(WORLD + 8)))
        status, acts = S['script'].pop(0) if S['script'] else (0, [])
        t = b''
        for a in acts:
            if a[0] == 'd': args, target = (a[1], scratch(pack_ctx(a[2]))), 0xaa8fa
            else: args, target = (a[2], S['objaddr'][a[1]] if a[1] >= 0 else 0), 0xaa4bf
            t += b'\x68' + struct.pack('<I', args[0]) + b'\x68' + struct.pack('<I', args[1])
            here = thunk_at[0] + len(t)
            t += b'\xe8' + struct.pack('<i', target - (here + 5)) + b'\x83\xc4\x08'
        t += b'\xb8' + struct.pack('<I', status) + b'\xc3'
        mu.mem_write(thunk_at[0], t); uc.reg_write(UC_X86_REG_EIP, thunk_at[0]); thunk_at[0] += len(t) + 4   # run the stand-in; its ret returns to Execute's caller
        return
    ret(r)
for a in (0x276ec, 0x27714, 0xb2829, 0x24d94, 0x24492, 0x12e60, 0x1422c, 0xa92ee, 0x27eac): mu.hook_add(UC_HOOK_CODE, hook, begin=a, end=a)
def call(fn, *args):
    sp = STK + 0x8000
    for v in list(reversed(args)) + [SENT]: sp -= 4; mu.mem_write(sp, struct.pack('<I', v & 0xffffffff))
    mu.reg_write(UC_X86_REG_ESP, sp); mu.emu_start(fn, SENT, count=20_000_000)
    if mu.reg_read(UC_X86_REG_EIP) != SENT: raise UcError(UC_ERR_EXCEPTION)
def dump(head):
    out = []; n = i32(head) & 0xffffffff
    while n:
        out.append(ctx(i32(n) & 0xffffffff)); n = i32(n + 8) & 0xffffffff
        if len(out) > 200: raise UcError(UC_ERR_EXCEPTION)
    return '/'.join(out) or '-'
rnd = random.Random(4477)
def pick(*o): return rnd.choice(o)
def sparse(b): return ','.join('%x:%02x' % (i, b[i]) for i in range(len(b)) if b[i]) or '-'
IDS = [1, 3, 0x20, 0x30a01]
def rctx(): return (pick(0, 0, 1, 2, 3, 4, 4, 5, 6), pick(-1, 0, 1, 2, 3), pick(-1, 7), pick(1, 1, 3, 3, 0x20, 0x10, 0x30a01), pick(-1, 50), pick(-1, 60))
def cstr(c): return ':'.join(map(str, c))
out = open(sys.argv[1], 'w'); N = int(sys.argv[2])
out.write('# Delay / event-queue vectors from the original routines; see tools/verify/queue_vectors.py\n')
done = 0
while done < N:
    S.clear(); S.update(ids={}, objaddr=[], trace=[], fatal=False, brk=HEAP, scr=MISC + 0x2000)
    mu.mem_write(MISC, bytes(0x10000)); mu.mem_write(OBJ, bytes(0x1000)); mu.mem_write(STK, bytes(0x10000)); mu.mem_write(HEAP, bytes(0x4000))
    for a in (0x2115c4, 0x2115c8, 0x20fb8c, 0x2115ac): mu.mem_write(a, bytes(4))
    objs = []
    for k, i in enumerate(IDS):
        m = bytearray(0x108); m[0:4] = struct.pack('<i', i); m[8] = pick(0, 0, 2, 3)
        m[0xe8:0xf0] = struct.pack('<Ii', pick(0, 0x9000 + k, 0x9000 + k), pick(1, 1, 0))
        a = OBJ + k * 0x200; mu.mem_write(a, bytes(m)); S['ids'][a] = i; S['objaddr'].append(a); objs.append(bytes(m))
    w8 = pick(1, 3); mu.mem_write(WORLD + 8, struct.pack('<i', w8)); mu.mem_write(0x2115b8, struct.pack('<I', WORLD))
    setup = [(rctx(), pick(0, 0, 0, 1)) for _ in range(rnd.randint(0, 7))]
    script = []
    for _ in range(rnd.randint(0, 8)):
        acts = []
        for _ in range(pick(0, 0, 0, 1, 1, 2)):
            acts.append(('d', pick(0, 0, 1), rctx()) if rnd.random() < 0.7 else ('p', pick(0, 1, 2, 3), pick(2, 2, 3, 0, 1)))
        script.append((pick(0, 0, 0, 4, 0x8000, 0x8004), acts))
    S['script'] = list(script)
    op = (pick(0, 1, 2, 3), pick(0, 0, 0, 0, 1, 1, 2, 3))
    try:
        for c, q in setup: call(0xaa8fa, scratch(pack_ctx(c)), q)
        mid = dump(0x2115c8) + ' ' + dump(0x2115c4)
        call(0xaa4bf, S['objaddr'][op[0]], op[1])
        q0, q1 = dump(0x2115c8), dump(0x2115c4)
    except UcError:
        continue
    if S['fatal']: continue
    out.write(' '.join(['w8=%d' % w8, 'objs=' + ';'.join(sparse(o) for o in objs), 'setup=' + (';'.join(cstr(c) + ':%d' % q for c, q in setup) or '-'),
        'op=%d:%d' % op, 'script=' + (';'.join('%x~' % st + '+'.join(('d:%d:' % a[1] + cstr(a[2])) if a[0] == 'd' else 'p:%d:%d' % (a[1], a[2]) for a in acts) for st, acts in script) or '-'),
        '=>', 'q0=' + q0, 'q1=' + q1, 'w8after=%d' % i32(WORLD + 8), 'trace=' + '|'.join(S['trace']) + '|']) + '\n')
    done += 1
out.close()
