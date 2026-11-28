# Differential vectors for the "react" result executor: runs the ORIGINAL routine (0xa32ca) on random synthetic
# scenarios in an emulator; records inputs, the trace of calls it makes, and resulting object bytes. No game data.
# usage: python react_vectors.py out.txt N      (needs /tmp/code.bin = dump of the original code object, see tools/verify)
import struct, random, sys
from unicorn import *
from unicorn.x86_const import *

code = open('/tmp/code.bin', 'rb').read()[8:]
mu = Uc(UC_ARCH_X86, UC_MODE_32)
mu.mem_map(0, 0x1000); mu.mem_map(0x10000, 0xe0000); mu.mem_write(0x10000, code); mu.mem_map(0xf0000, 0x190000)
OBJ = 0x400000; MISC = 0x500000; STK = 0x600000; SENT = 0x700000
for a, s in ((OBJ, 0x10000), (MISC, 0x10000), (STK, 0x10000), (SENT, 0x1000)): mu.mem_map(a, s)
WORLD = MISC; CTX = MISC + 0x200; REC = MISC + 0x300; NODES = MISC + 0x1000; PH = OBJ + 0x8000
S = {}

def u(n): return struct.unpack('<I', mu.mem_read(mu.reg_read(UC_X86_REG_ESP) + 4 + 4 * n, 4))[0]
def s(n): return struct.unpack('<i', mu.mem_read(mu.reg_read(UC_X86_REG_ESP) + 4 + 4 * n, 4))[0]
def s8(n): v = u(n) & 0xff; return v - 256 if v > 127 else v
def ret(v):
    sp = mu.reg_read(UC_X86_REG_ESP); ra = struct.unpack('<I', mu.mem_read(sp, 4))[0]
    mu.reg_write(UC_X86_REG_ESP, sp + 4); mu.reg_write(UC_X86_REG_EAX, v & 0xffffffff); mu.reg_write(UC_X86_REG_EIP, ra)
def oid(addr): return S['ids'].get(addr, -999)
def T(x): S['trace'].append(x)
def pop(name, default=0):
    return S[name].pop(0) if S[name] else default

def hook(uc, addr, size, ud):
    r = 0
    if addr == 0xa908e: T('find(%d)' % s(0)); r = S['addr'].get(s(0), 0)
    elif addr == 0x20cec: r = S['spr'].get(u(0), 0)
    elif addr == 0xb1b57: r = pop('rand')
    elif addr == 0x275d0: T('f275d0(%d)' % s(0)); r = pop('r275')
    elif addr == 0xab389:
        T('fab389(%d,%d,%d)' % (oid(u(0)), s(1), s8(2)))
        ph = struct.unpack('<I', mu.mem_read(u(0) + 0x44, 4))[0]
        v = pop('p9')
        if ph: mu.mem_write(ph + 9, bytes([v]))
    elif addr == 0xab55e: T('fab55e(%d,%d)' % (oid(u(0)), oid(u(1))))
    elif addr == 0xa5415: T('fa5415(%d)' % oid(u(0)))
    elif addr == 0xa52f8: T('fa52f8(%d,%d)' % (oid(u(0)), s(1)))
    elif addr == 0xa7eac:
        T('fa7eac(%d)' % oid(u(0)))
        h, k = S['a7'].pop(0)
        mu.mem_write(u(0) + 0xe8, struct.pack('<Ii', h, k)); S['spr'][h] = u(0)
    elif addr == 0xad7e4: T('fad7e4(%d)' % s(0)); r = pop('ad7', -1)
    elif addr == 0xad1a8: T('fad1a8(%d)' % s(0))
    elif addr == 0xad301: T('fad301(%d,%d)' % (oid(u(0)), s(1)))
    elif addr == 0x62be4:
        n = s(1); hs = struct.unpack('<%dI' % n, mu.mem_read(u(0), 4 * n)) if n else ()
        T('f62be4(%s,%d,%d,%d,%d)' % (';'.join(str(h) for h in hs), n, s8(2), u(3), s8(4)))
    elif addr == 0x23940: T('f23940(%d,%d)' % (s(0), s(1)))
    elif addr == 0x3f7b5:
        T('f3f7b5(%d,%d,%d)' % (s(0), s(1), s(2)))
        x = 100 + s(0) * 7 + s(1) * 3 + s(2); y = 50 + s(0) * 5 + s(1) * 11 + s(2) * 2
        mu.mem_write(u(3), struct.pack('<i', x)); mu.mem_write(u(4), struct.pack('<i', y))
    elif addr == 0x3fa61:
        T('f3fa61(%d,%d,%d)' % (u(0) & 0xff, s(1), s(2)))
        mu.mem_write(u(3), struct.pack('<i', 0x55)); mu.mem_write(u(4), struct.pack('<i', 7))
    elif addr == 0x24749: T('f24749(%d,%d)' % (s(0), s(1)))
    elif addr == 0x2421e: T('move(%d,%d,%d)' % (s(0), s(1), s(2)))
    elif addr == 0x24090: T('f24090(%d)' % s(0))
    elif addr == 0x2b76f: T('rem(%d)' % oid(u(1))); r = u(0)
    elif addr == 0x2b4fa: T('rem74(%d)' % oid(u(1))); r = u(0)
    elif addr == 0x240f2: T('f240f2(%d)' % u(0)); r = 0x333
    elif addr == 0x279d0: T('free(%d)' % u(0))
    elif addr in (0x12e60, 0x1422c): T('FATAL'); uc.emu_stop()
    ret(r)

for a in (0xa908e, 0x20cec, 0xb1b57, 0x275d0, 0xab389, 0xab55e, 0xa5415, 0xa52f8, 0xa7eac, 0xad7e4, 0xad1a8, 0xad301, 0x62be4,
          0x23940, 0x3f7b5, 0x3fa61, 0x24749, 0x2421e, 0x24090, 0x2b76f, 0x2b4fa, 0x240f2, 0x279d0, 0x12e60, 0x1422c, 0x27eac):
    mu.hook_add(UC_HOOK_CODE, hook, begin=a, end=a)

rnd = random.Random(8181)
def pick(*o): return rnd.choice(o)
def sparse(b): return ','.join('%x:%02x' % (i, b[i]) for i in range(len(b)) if b[i]) or '-'

out = open(sys.argv[1], 'w'); N = int(sys.argv[2])
out.write('# react executor vectors from the original routine; see tools/verify/react_vectors.py\n')
done = 0
while done < N:
    n = rnd.randint(2, 4)
    ids = rnd.sample([1, 3, 0x0f, 0x20, 0x21, 0x5f0100, 0x30a01], n)
    S.clear(); S.update(addr={}, ids={}, spr={}, trace=[])
    screen = pick(0, 1, 2); sector = pick(1, 2)
    mode = pick(1, 1, 3, 3, 6, 6, 7, 7, 7, 2, 5)
    rtype = pick(0, 1, 2, 3, 3, 3, 4)
    flag2e = pick(0, 0, 0, 0x7f, 3, 0xfd)
    dest_world = pick(-1, sector, 0, 0)
    dest_screen = pick(0, 1, 2, screen, screen)
    entrance = pick(0, 1, 5)
    mu.mem_write(MISC, bytes(0x4000)); mu.mem_write(OBJ, bytes(0x9000))
    objs = []
    for k, i in enumerate(ids):
        m = bytearray(0x108); m[0:4] = struct.pack('<i', i); m[4] = pick(0, 0x20, 0x60); m[8] = pick(0, 1)
        for off in (0x10, 0x14): m[off:off + 4] = struct.pack('<i', pick(0, 3, 300))
        m[0x30] = pick(0, 1, 2, 0xff, screen, screen); m[0xc4:0xc8] = struct.pack('<i', pick(0, 9))
        m[0xc9] = pick(0, 2, 1) if dest_world != 0 else pick(0, 2)
        m[0x104] = pick(0, 1, 0x20)
        if rnd.random() < 0.85:
            h = 0x9000 + k; m[0xe8:0xec] = struct.pack('<I', h); m[0xec:0xf0] = struct.pack('<i', pick(1, 1, 1, 0, 2)); S['spr'][h] = OBJ + k * 0x200
        elif mode == 6 and rnd.random() < 0.7:
            m[0xe8:0xf0] = struct.pack('<Ii', 0, pick(1, 1, 0))
        has_ph = rnd.random() < 0.75
        ph = bytearray(16)
        if has_ph:
            for off in (4, 5, 6, 8, 10): ph[off] = rnd.randrange(256)
            ph[7] = pick(0, 1, 2, 3, 5, 0xfe); ph[9] = pick(0, 1, 2, 3, 4, 0xff, 0xfe)
            m[0x44:0x48] = struct.pack('<I', PH + k * 0x20)
        a = OBJ + k * 0x200; S['addr'][i] = a; S['ids'][a] = i; objs.append([i, m, a, ph, has_ph])
    away = rnd.sample(range(n), rnd.randint(0, n)); room = rnd.sample(range(n), rnd.randint(0, n))
    for lst, base, field in ((away, NODES, 0x7c), (room, NODES + 0x400, 0x78)):
        for j, k in enumerate(lst):
            mu.mem_write(base + j * 0x10, struct.pack('<III', objs[k][2], 0, base + (j + 1) * 0x10 if j + 1 < len(lst) else 0))
        mu.mem_write(WORLD + field, struct.pack('<I', base if lst else 0))
    for o in objs:
        mu.mem_write(o[2], bytes(o[1]))
        if o[4]: mu.mem_write(PH + objs.index(o) * 0x20, bytes(o[3]))
    R = bytearray(0x87)
    R[0xc] = pick(0, 1)
    R[0x14:0x18] = struct.pack('<i', pick(*ids))
    R[0x18:0x1a] = struct.pack('<h', dest_world); R[0x1a:0x1c] = struct.pack('<h', dest_screen); R[0x1c:0x1e] = struct.pack('<h', entrance)
    R[0x20:0x24] = struct.pack('<i', pick(0, 7, 200)); R[0x24:0x28] = struct.pack('<i', pick(0, 9, 100))
    R[0x2c] = mode; R[0x2d] = rtype; R[0x2e] = flag2e; R[0x2f] = pick(0, 1)
    who = pick(*ids); selfk = rnd.randrange(n)
    S['rand'] = [rnd.randrange(0x8000) for _ in range(2)]
    S['r275'] = [rnd.randrange(-30, 60) for _ in range(8)]
    S['p9'] = [rnd.randrange(256) for _ in range(8)]
    S['a7'] = [(0xa000 + j, pick(1, 1, 0)) for j in range(2)]
    S['ad7'] = [pick(-1, -1, 5, 0) for _ in range(8)]
    S['rand0'], S['r2750'], S['p90'], S['a70'], S['ad70'] = list(S['rand']), list(S['r275']), list(S['p9']), list(S['a7']), list(S['ad7'])
    mu.mem_write(WORLD + 0x20, struct.pack('<ii', screen, sector))
    mu.mem_write(0x2115b8, struct.pack('<I', WORLD))
    mu.mem_write(REC, bytes(R)); mu.mem_write(CTX, struct.pack('<IIii', 0, objs[selfk][2], -1, who))
    sp = STK + 0x8000
    for v in (REC, CTX, SENT): sp -= 4; mu.mem_write(sp, struct.pack('<I', v))
    mu.reg_write(UC_X86_REG_ESP, sp); mu.emu_start(0xa32ca, SENT, count=5_000_000)
    if 'FATAL' in S['trace']: continue
    r = mu.reg_read(UC_X86_REG_EAX)
    after = []; phafter = []
    for k, o in enumerate(objs):
        b = bytearray(mu.mem_read(o[2], 0x108)); b0 = o[1]
        after.append(','.join('%x:%02x' % (i, b[i]) for i in range(0x108) if b[i] != b0[i]) or '-')
        if o[4]:
            p = bytearray(mu.mem_read(PH + k * 0x20, 16)); phafter.append(sparse(p))
        else: phafter.append('-')
    out.write(' '.join(['screen=%d' % screen, 'sector=%d' % sector, 'who=%d' % who, 'self=%d' % selfk, 'rec=' + sparse(R),
        'objs=' + ';'.join(sparse(o[1]) for o in objs), 'ids=' + ','.join(str(o[0]) for o in objs),
        'ph=' + ';'.join(('p' + sparse(o[3])) if o[4] else '-' for o in objs),
        'away=' + (','.join(str(k) for k in away) or '-'), 'room=' + (','.join(str(k) for k in room) or '-'),
        'rand=' + (','.join(map(str, S['rand0'])) or '-'), 'r275=' + ','.join(map(str, S['r2750'])), 'p9=' + ','.join(map(str, S['p90'])),
        'a7=' + ','.join('%d:%d' % x for x in S['a70']), 'ad7=' + ','.join(map(str, S['ad70'])),
        '=>', 'ret=%x' % r, 'after=' + ';'.join(after), 'phafter=' + ';'.join(phafter), 'trace=' + '|'.join(S['trace']) + '|']) + '\n')
    done += 1
out.close()
