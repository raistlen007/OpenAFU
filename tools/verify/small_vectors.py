# Differential vectors for the small result executors (beam down, planet, encounter, trigger, conversation, path).
# usage: python small_vectors.py out.txt N
import struct, random, sys
from unicorn import *
from unicorn.x86_const import *
code = open('/tmp/code.bin', 'rb').read()[8:]
mu = Uc(UC_ARCH_X86, UC_MODE_32)
mu.mem_map(0, 0x1000); mu.mem_map(0x10000, 0xe0000); mu.mem_write(0x10000, code); mu.mem_map(0xf0000, 0x190000)
OBJ = 0x400000; MISC = 0x500000; STK = 0x600000; SENT = 0x700000
for a, s in ((OBJ, 0x10000), (MISC, 0x10000), (STK, 0x10000), (SENT, 0x1000)): mu.mem_map(a, s)
WORLD = MISC; CTX = MISC + 0x400; REC = MISC + 0x500; TRIG = MISC + 0x700
S = {}
def u(n): return struct.unpack('<I', mu.mem_read(mu.reg_read(UC_X86_REG_ESP) + 4 + 4 * n, 4))[0]
def s(n): return struct.unpack('<i', mu.mem_read(mu.reg_read(UC_X86_REG_ESP) + 4 + 4 * n, 4))[0]
def s8(n): v = u(n) & 0xff; return v - 256 if v > 127 else v
def ret(v):
    sp = mu.reg_read(UC_X86_REG_ESP); ra = struct.unpack('<I', mu.mem_read(sp, 4))[0]
    mu.reg_write(UC_X86_REG_ESP, sp + 4); mu.reg_write(UC_X86_REG_EAX, v & 0xffffffff); mu.reg_write(UC_X86_REG_EIP, ra)
def T(x): S['t'].append(x)
def hook(uc, addr, size, ud):
    r = 0
    if addr == 0x3ff40: T('f3ff40(%d)' % s(0))
    elif addr == 0x3ff6e: T('f3ff6e(%d)' % s(0))
    elif addr == 0x24b72: T('f24b72(%d,%d,%s)' % (s(0), s(1), bytes(mu.mem_read(u(2), 0x10)).hex()))
    elif addr == 0xa6885: T('trigger_find(%d)' % s(0)); r = TRIG if S['trig'] else 0
    elif addr == 0x9cd76: T('conv(%d,%d,%d,%d,%d)' % (s(0), s(1), s(2), s(3), s8(4)))
    ret(r)
for a in (0x3ff40, 0x3ff6e, 0x24b72, 0xa6885, 0x9cd76, 0x27eac): mu.hook_add(UC_HOOK_CODE, hook, begin=a, end=a)
ADDR = {'beam': 0xa49bb, 'planet': 0xa5047, 'enc': 0xa50a6, 'trig': 0xa4a86, 'conv': 0xa4cd4, 'path': 0xa45f0}
rnd = random.Random(1357)
def pick(*o): return rnd.choice(o)
def sparse(b): return ','.join('%x:%02x' % (i, b[i]) for i in range(len(b)) if b[i]) or '-'
out = open(sys.argv[1], 'w'); N = int(sys.argv[2])
out.write('# small executor vectors from the original routines; see tools/verify/small_vectors.py\n')
for case in range(N):
    kind = pick(*ADDR); S.clear(); S.update(t=[], trig=pick(True, True, False))
    mu.mem_write(MISC, bytes(0x4000)); mu.mem_write(OBJ, bytes(0x1000)); mu.mem_write(STK, bytes(0x10000))
    m = bytearray(0x108); m[0xe8:0xf0] = struct.pack('<Ii', pick(0, 0x9001), pick(1, 1, 0)); mu.mem_write(OBJ, bytes(m))
    w = bytearray(0x40)
    for off in (0x24, 0x30, 0x34, 0x38): w[off:off + 4] = struct.pack('<i', pick(0, 3, 0x5f, -1, 70000))
    mu.mem_write(WORLD, bytes(w)); mu.mem_write(0x2115b8, struct.pack('<I', WORLD))
    t = bytearray(0x20)
    if S['trig']:
        t[0x10] = pick(0, 1); t[5] = pick(0, 1); t[8:12] = struct.pack('<i', pick(0, 1, 2)); t[0x18:0x1c] = struct.pack('<i', pick(0, 9))
    mu.mem_write(TRIG, bytes(t))
    R = bytearray(0x90); R[0xc] = pick(0, 1)
    for off in range(0x13, 0x1b): R[off] = pick(0xff, 0xff, 0, 1, 5, 0x80)
    if kind == 'beam':
        R[0x14:0x16] = struct.pack('<h', pick(-1, 0, 3)); R[0x26:0x28] = struct.pack('<h', pick(-1, 4, 700))
    elif kind == 'trig':
        R[0x14:0x18] = struct.pack('<i', pick(1, 5, 0x1234)); R[0x18] = pick(0, 1, 0xff, 7)
    elif kind == 'conv':
        R[0x14:0x16] = struct.pack('<h', pick(-1, 0, 3, 9)); R[0x16:0x1c] = struct.pack('<hhh', pick(-1, 0, 5), pick(0, 8), pick(-1, 2)); R[0x1c] = pick(0xff, 0, 3)
    elif kind == 'path':
        n = pick(0, 1, 2, 3, 5, 6, 7)
        R[0x1c:0x20] = struct.pack('<i', pick(-1, 0, 5, 9)) if n == 0 else struct.pack('<i', 4)
        for k in range(1, 7):
            R[0x1c + k * 0x10:0x20 + k * 0x10] = struct.pack('<i', -1 if k >= n else pick(0, 6, 33))
        if n == 0: R[0x1c:0x20] = struct.pack('<i', pick(-1, 7))
        for off in range(0x20, 0x1c + 0x10 * 7):
            if R[off] == 0 and rnd.random() < 0.3 and (off - 0x1c) % 0x10 >= 4: R[off] = rnd.randrange(256)
    mu.mem_write(REC, bytes(R)); mu.mem_write(CTX, struct.pack('<IIii', 0, OBJ, -1, 1))
    sp = STK + 0x8000
    for v in (REC, CTX, SENT): sp -= 4; mu.mem_write(sp, struct.pack('<I', v))
    mu.reg_write(UC_X86_REG_ESP, sp); mu.emu_start(ADDR[kind], SENT, count=200000)
    out.write(' '.join(['kind=' + kind, 'trig=%d' % S['trig'], 't=' + sparse(t), 'obj=' + sparse(m), 'w=' + sparse(w), 'rec=' + sparse(R), '=>',
        'ret=%x' % mu.reg_read(UC_X86_REG_EAX), 'wafter=' + sparse(bytes(mu.mem_read(WORLD, 0x40))), 'recafter=' + sparse(bytes(mu.mem_read(REC, 0x90))),
        'tafter=' + sparse(bytes(mu.mem_read(TRIG, 0x20))), 'trace=' + '|'.join(S['t']) + '|']) + '\n')
out.close()
