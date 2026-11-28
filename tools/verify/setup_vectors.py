# Differential vectors for object setup (0xa7eac, newobj/object.cpp): the ORIGINAL routine on random synthetic objects in an
# emulator with every callee hooked. Records the call trace and the changed object bytes. No game data.
# usage: python setup_vectors.py out.txt N      (needs /tmp/code.bin = dump of the original code object)
import struct, random, sys
from unicorn import *
from unicorn.x86_const import *
code = open('/tmp/code.bin', 'rb').read()[8:]
mu = Uc(UC_ARCH_X86, UC_MODE_32)
mu.mem_map(0x10000, 0xe0000); mu.mem_write(0x10000, code); mu.mem_map(0xf0000, 0x190000)
OBJ = 0x400000; MISC = 0x500000; STK = 0x600000; SENT = 0x700000; HND = 0xa00000
for a, sz in ((OBJ, 0x10000), (MISC, 0x10000), (STK, 0x10000), (SENT, 0x1000), (HND, 0x10000)): mu.mem_map(a, sz)
WORLD = MISC; NODES = MISC + 0x1000
NEWSPR = HND + 0x100; NEWREG = HND + 0x200; OLD = HND + 0x800
S = {}
def u(n): return struct.unpack('<I', mu.mem_read(mu.reg_read(UC_X86_REG_ESP) + 4 + 4 * n, 4))[0]
def s(n): return struct.unpack('<i', mu.mem_read(mu.reg_read(UC_X86_REG_ESP) + 4 + 4 * n, 4))[0]
def s16(n): return struct.unpack('<h', mu.mem_read(mu.reg_read(UC_X86_REG_ESP) + 4 + 4 * n, 2))[0]
def ret(v):
    sp = mu.reg_read(UC_X86_REG_ESP); ra = struct.unpack('<I', mu.mem_read(sp, 4))[0]
    mu.reg_write(UC_X86_REG_ESP, sp + 4); mu.reg_write(UC_X86_REG_EAX, v & 0xffffffff); mu.reg_write(UC_X86_REG_EIP, ra)
def T(x): S['t'].append(x)
def oid(a): return S['ids'].get(a, -999)
def lst(h): return h - 0x1000
def hook(uc, addr, size, ud):
    r = 0
    if addr == 0x2b80e: T('lcontains(%x)' % lst(u(0))); r = 0x222 if (S['cq'].pop(0) if S['cq'] else 0) else 0
    elif addr == 0x2b76f: T('lremove(%x)' % lst(u(0))); r = u(0)
    elif addr == 0x2b4c5: T('lpush(%x)' % lst(u(0))); r = u(0)
    elif addr == 0x2b4fa: T('lappend(%x)' % lst(u(0))); r = u(0)
    elif addr == 0x3fa61:
        T('f3fa61(%d,%d,%d)' % (u(0) & 0xff, s(1), s(2))); mu.mem_write(u(3), struct.pack('<i', 0x55))
        if u(4): mu.mem_write(u(4), struct.pack('<i', 7))
        r = S['r3fa'].pop(0) if S['r3fa'] else 0
    elif addr == 0xaa4bf: T('queue(%d,%d)' % (oid(u(0)), s(1)))
    elif addr == 0xa92ee: T('exec(%d,%d,%d,%d,%d,%d;%d)' % (u(1) & 0xff, oid(u(0)), s(3), s(2), s(4), s(5), struct.unpack('<i', mu.mem_read(WORLD + 8, 4))[0]))
    elif addr == 0x279a8: r = HND + 0x4000
    elif addr == 0x24e12: S['bmp'] = s(1); r = HND + 0x5000
    elif addr == 0x23ce6: T('sprite_create(%d)' % S['bmp']); r = S['spr']
    elif addr == 0x1ae45: T('region(%d,%d,%d,%d)' % (s16(2), s16(3), s16(4), s16(5))); r = NEWREG
    elif addr == 0x124b8: T('f124b8(%d,%d)' % (s(0), s(1)))
    elif addr == 0x24749: T('f24749(%d,%d)' % (s(0), s(1)))
    elif addr == 0x2421e: T('move(%d,%d,%d)' % (s(0), s(1), s(2)))
    elif addr == 0x24090: T('f24090(%d)' % s(0))
    elif addr == 0x20d30: T('f20d30(%d)' % s(0))
    elif addr == 0x24492: T('f24492(%d,%d)' % (s(0), s(1)))
    elif addr == 0x62b9c: T('owner(%d,%d)' % (s(0), oid(u(1))))
    elif addr == 0x240f2: T('f240f2(%d)' % u(0)); r = 0x333
    elif addr == 0x1af91: T('f1af91(%d)' % u(0)); r = 0x334
    elif addr == 0x279d0: T('free(%d)' % u(0))
    ret(r)
for a in (0x2b80e, 0x2b76f, 0x2b4c5, 0x2b4fa, 0x3fa61, 0xaa4bf, 0xa92ee, 0x279a8, 0x24e12, 0x23ce6, 0x1ae45, 0x124b8, 0x24749, 0x2421e, 0x24090,
          0x20d30, 0x24492, 0x62b9c, 0x240f2, 0x1af91, 0x279d0, 0x27eac): mu.hook_add(UC_HOOK_CODE, hook, begin=a, end=a)
rnd = random.Random(70707)
def pick(*o): return rnd.choice(o)
def sparse(b): return ','.join('%x:%02x' % (i, b[i]) for i in range(len(b)) if b[i]) or '-'
out = open(sys.argv[1], 'w'); N = int(sys.argv[2])
out.write('# object setup (0xa7eac) vectors from the original routine; see tools/verify/setup_vectors.py\n')
for case in range(N):
    screen = pick(0, 1, 2); 
    oid_ = pick(1, 0xf, 0x10, 0x11, 0x20105, 0x30a01, 0x5f0100, 0x5f0200, 0x20000 | (screen << 8) | 7)
    sector = pick(oid_ >> 16, oid_ >> 16, oid_ >> 16, -1, 2, 3)
    S.clear(); S.update(t=[], ids={OBJ: oid_}, cq=[pick(0, 1) for _ in range(14)], r3fa=[pick(0, 1)], spr=pick(NEWSPR, NEWSPR, NEWSPR, 0), bmp=None)
    cq0, r3fa0 = list(S['cq']), list(S['r3fa'])
    mu.mem_write(MISC, bytes(0x4000)); mu.mem_write(OBJ, bytes(0x1000)); mu.mem_write(STK, bytes(0x10000)); mu.mem_write(HND, bytes(0x1000))
    m = bytearray(0x108); m[0:4] = struct.pack('<i', oid_); m[4] = pick(0, 0x20, 0x20, 0x20, 0x60, 0xa0, 0x80, 0x40); m[5] = pick(0, 0x80)
    m[0xa:0x10] = struct.pack('<hhh', pick(-1, 5, 300), pick(-1, -2, 0, 7), pick(-1, -2, 3, 40, 40))
    m[0x10:0x18] = struct.pack('<ii', pick(-1, 0, 5, 100, 300, 300), pick(-1, 0, 100, 200, 200))
    m[0x30] = pick(screen, screen, screen, 0, 1, 0xff); m[0x38:0x3c] = struct.pack('<i', pick(0x5f, 2, 2))
    m[0x3e:0x42] = struct.pack('<hh', pick(-1, 0, 7, 40, 41, -9), pick(-1, 0, 10, 60))
    m[0xc4:0xc8] = struct.pack('<i', pick(0, 9, 0x55)); m[0xc9] = pick(0, 1, 1, 2, 3, 3)
    m[0xd2:0xd4] = struct.pack('<h', pick(-1, 0, 5, -3)); m[0x100:0x104] = struct.pack('<i', pick(0, 77))
    m[0xe8:0xf0] = struct.pack('<Ii', *pick((0, -1), (0, -1), (0, 0), (OLD, 1), (OLD, 1), (OLD, 0), (OLD, 2)))
    if rnd.random() < 0.45:   # steer into the branch that builds the sprite or region
        m[4] = pick(0x20, 0x20, 0xa0); m[0x30] = screen; sector = oid_ >> 16
        if rnd.random() < 0.7: m[0xe8:0xf0] = struct.pack('<Ii', 0, pick(-1, 0))
    mu.mem_write(OBJ, bytes(m))
    team = []
    for k in range(rnd.randint(0, 3)):
        tm = bytearray(0x108); tid = [1, 3, 5][k]; tm[0:4] = struct.pack('<i', tid); c4 = pick(0x55, 0x55, 9); tm[0xc4:0xc8] = struct.pack('<i', c4)
        a = OBJ + 0x200 * (k + 1); mu.mem_write(a, bytes(tm)); S['ids'][a] = tid; team.append((tid, c4))
        mu.mem_write(NODES + k * 0x10, struct.pack('<III', a, 0, 0)); 
        if k: mu.mem_write(NODES + (k - 1) * 0x10 + 8, struct.pack('<I', NODES + k * 0x10))
    w = bytearray(0x100); w[0] = pick(0, 0, 1); w[8:12] = struct.pack('<i', 3); w[0x20:0x28] = struct.pack('<ii', screen, sector)
    for off in (0x74, 0x78, 0x80, 0x84, 0x88, 0x8c, 0x90, 0x94, 0x9c, 0xa0, 0xa4, 0xa8): w[off:off + 4] = struct.pack('<I', 0x1000 + off)
    wfile = bytes(w[:0x30])
    w[0x7c:0x80] = struct.pack('<I', NODES if team else 0)
    mu.mem_write(WORLD, bytes(w)); mu.mem_write(0x2115b8, struct.pack('<I', WORLD)); mu.mem_write(0x159554, struct.pack('<i', 1000))
    sp = STK + 0x8000
    for v in (OBJ, SENT): sp -= 4; mu.mem_write(sp, struct.pack('<I', v))
    mu.reg_write(UC_X86_REG_ESP, sp); mu.emu_start(0xa7eac, SENT, count=1_000_000)
    ma = bytes(mu.mem_read(OBJ, 0x108))
    b = struct.unpack('<hhhh', mu.mem_read(NEWSPR + 0x18, 8))
    out.write(' '.join(['world=' + sparse(wfile), 'obj=' + sparse(m), 'team=' + (','.join('%d:%d' % t for t in team) or '-'), 'cq=' + ','.join(map(str, cq0)),
        'r3fa=%d' % r3fa0[0], 'spr=%d' % S['spr'], '=>', 'after=' + (','.join('%x:%02x' % (i, ma[i]) for i in range(0x108) if ma[i] != m[i]) or '-'),
        'bounds=' + ('%d,%d,%d,%d' % b if any(b) else '-'), 'regdis=%d' % (1 if mu.mem_read(NEWREG + 0x15, 1)[0] & 2 else 0), 'trace=' + '|'.join(S['t']) + '|']) + '\n')
out.close()
