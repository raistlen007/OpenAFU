# Differential vectors for the result executors general (0xa471b), communicate (0xa4b4f), choice (0xa4d91).
# usage: python misc_vectors.py out.txt N
import struct, random, sys
from unicorn import *
from unicorn.x86_const import *
code = open('/tmp/code.bin', 'rb').read()[8:]
mu = Uc(UC_ARCH_X86, UC_MODE_32)
mu.mem_map(0, 0x1000); mu.mem_map(0x10000, 0xe0000); mu.mem_write(0x10000, code); mu.mem_map(0xf0000, 0x190000)
OBJ = 0x400000; MISC = 0x500000; STK = 0x600000; SENT = 0x700000
for a, s in ((OBJ, 0x10000), (MISC, 0x10000), (STK, 0x10000), (SENT, 0x1000)): mu.mem_map(a, s)
WORLD = MISC; CTX = MISC + 0x400; REC = MISC + 0x500; LA = MISC + 0x900; LB = MISC + 0x910; ALLOC = MISC + 0xa00
S = {}
def u(n): return struct.unpack('<I', mu.mem_read(mu.reg_read(UC_X86_REG_ESP) + 4 + 4 * n, 4))[0]
def s(n): return struct.unpack('<i', mu.mem_read(mu.reg_read(UC_X86_REG_ESP) + 4 + 4 * n, 4))[0]
def ret(v):
    sp = mu.reg_read(UC_X86_REG_ESP); ra = struct.unpack('<I', mu.mem_read(sp, 4))[0]
    mu.reg_write(UC_X86_REG_ESP, sp + 4); mu.reg_write(UC_X86_REG_EAX, v & 0xffffffff); mu.reg_write(UC_X86_REG_EIP, ra)
def T(x): S['t'].append(x)
def cstr(a, mx):
    b = bytes(mu.mem_read(a, mx)); return (b[:b.index(0)] if 0 in b else b).hex()
def hook(uc, addr, size, ud):
    r = 0
    if addr == 0xa908e: T('find(%d)' % s(0)); r = S['addr'].get(s(0), 0)
    elif addr == 0xb09df:
        T('fb09df(%s)' % cstr(u(0), 0x20)); a, b = S['b09'].pop(0)
        mu.mem_write(u(1), struct.pack('<i', a)); mu.mem_write(u(2), struct.pack('<i', b))
    elif addr == 0x659b0: T('f659b0()')
    elif addr == 0x19ec1: T('f19ec1(%d)' % s(0))
    elif addr == 0x148f8: T('f148f8()')
    elif addr == 0x345ba: T('f345ba(%d,%d,%d,%d)' % (s(0), s(1), s(2), s(3)))
    elif addr == 0x14964: T('f14964()')
    elif addr == 0x23b58: T('f23b58(%d)' % s(0))
    elif addr == 0x505e4: T('f505e4(%d)' % s(0))
    elif addr == 0x628e0: T('f628e0(%d)' % s(0))
    elif addr == 0xa76c9: T('f76c9()')
    elif addr == 0x6ed42: T('f6ed42(%d,%d,%d)' % (s(0), s(1), s(2)))
    elif addr == 0x70173: T('f70173()')
    elif addr == 0x5732a: T('f5732a(%d,%d)' % (s(0), s(1)))
    elif addr == 0x572f8: T('f572f8(%d,%d)' % (s(0), s(1)))
    elif addr == 0x572c9: T('f572c9(%d,%d)' % (s(0), s(1)))
    elif addr in (0x12e60, 0x1422c): T('FATAL'); uc.emu_stop()
    elif addr == 0x279a8: r = ALLOC
    elif addr == 0x1ffb2:
        st = struct.unpack('<III', mu.mem_read(u(4), 12))
        T('dialog(%d,%d,%s,%s,%s,%d)' % (s(1), s(2), cstr(u(3), 100), cstr(st[0], 16), cstr(st[1], 16), s(5))); r = u(0)
    elif addr == 0x1be4d:
        if s(1) == 1: r = S['pick'] | (S['hi'] << 16)
        else: T('f1be4d(%d)' % s(1))
    elif addr == 0x20655: r = u(0)
    elif addr == 0xa27a7: T('run(%s)' % ('a' if u(1) == LA else 'b' if u(1) == LB else '?')); r = S['runret'].pop(0)
    ret(r)
for a in (0xa908e, 0xb09df, 0x659b0, 0x19ec1, 0x148f8, 0x345ba, 0x14964, 0x23b58, 0x505e4, 0x628e0, 0xa76c9, 0x6ed42, 0x70173, 0x5732a, 0x572f8, 0x572c9,
          0x12e60, 0x1422c, 0x279a8, 0x1ffb2, 0x1be4d, 0x20655, 0xa27a7, 0x279d0, 0x27eac): mu.hook_add(UC_HOOK_CODE, hook, begin=a, end=a)
rnd = random.Random(97531)
def pick(*o): return rnd.choice(o)
def sparse(b): return ','.join('%x:%02x' % (i, b[i]) for i in range(len(b)) if b[i]) or '-'
out = open(sys.argv[1], 'w'); N = int(sys.argv[2])
out.write('# general/communicate/choice vectors from the original routines; see tools/verify/misc_vectors.py\n')
ADDR = {'gen': 0xa471b, 'comm': 0xa4b4f, 'choice': 0xa4d91}
done = 0
while done < N:
    kind = pick('gen', 'comm', 'choice'); S.clear(); S.update(t=[], addr={}, b09=[(pick(123, 70000, -5), pick(4, -1)) for _ in range(2)], pick=pick(0, 1, 2, 0xffff), hi=pick(0, 0x1234),
                                                           runret=[pick(0, 0x8000, 0x2004, 0x800) for _ in range(2)])
    S['b09_0'] = list(S['b09']); S['runret0'] = list(S['runret'])
    mu.mem_write(MISC, bytes(0x4000)); mu.mem_write(OBJ, bytes(0x1000)); mu.mem_write(STK, bytes(0x10000))
    w = bytearray(0x40); w[0] = pick(0, 1); w[0x24:0x28] = struct.pack('<i', pick(0, 0x5f, 3, 20))
    mu.mem_write(WORLD, bytes(w)); mu.mem_write(0x2115b8, struct.pack('<I', WORLD))
    gl = {0x105340: pick(320, 640), 0x105344: pick(200, 480), 0x2107d8: pick(0, 5, 77)}
    g18 = pick(0, 1, 2)
    for a, v in gl.items(): mu.mem_write(a, struct.pack('<i', v))
    mu.mem_write(0x18955b, bytes([g18])); mu.mem_write(0x21066c, bytes(4))
    cg = bytes(rnd.randrange(256) for _ in range(9)); mu.mem_write(0x21157c, cg)
    objs = []
    for k, i in enumerate([1, 3]):
        m = bytearray(0x108); m[0:4] = struct.pack('<i', i)
        nm = pick(b'@12,34', b'@x', b'Bob', b'')
        m[0x5c:0x5c + len(nm)] = nm
        a = OBJ + k * 0x200; S['addr'][i] = a; objs.append((i, m, a)); mu.mem_write(a, bytes(m))
    R = bytearray(0xa8); R[0xc] = pick(0, 1)
    la = lb = 0
    if kind == 'gen':
        R[0x14:0x16] = struct.pack('<h', pick(-1, -1, 0, 7)); R[0x16:0x18] = struct.pack('<h', pick(-1, 0, 9)); R[0x18] = pick(0xff, 0, 1, 5)
        t = pick(-1, 1, 2, 3, 4, 7, 8, 9, 10); R[0x1a:0x1c] = struct.pack('<h', -1 if t == -1 else t * 1000 + pick(0, 7, 999))
    elif kind == 'comm':
        R[0x14:0x18] = struct.pack('<i', pick(-1, 1, 3, 0x99)); R[0x18:0x1c] = struct.pack('<hh', pick(-1, 5), pick(0, 9)); R[0x1c] = pick(0xff, 7, 8, 0, 2, 5)
    else:
        R[0x14:0x18] = struct.pack('<hh', pick(-1, 3), pick(0, 4))
        for off, t in ((0x18, b'Title text'), (0x7c, b'Yes'), (0x8c, b'No thanks')): R[off:off + len(t)] = t
        R[0x9c:0xa0] = struct.pack('<i', pick(0, 12345))
        la, lb = pick(0, 1), pick(0, 1)
        R[0xa0:0xa4] = struct.pack('<I', LA if la else 0); R[0xa4:0xa8] = struct.pack('<I', LB if lb else 0)
    mu.mem_write(REC, bytes(R)); mu.mem_write(CTX, struct.pack('<IIii', 0, OBJ, -1, 1))
    sp = STK + 0x8000
    for v in (REC, CTX, SENT): sp -= 4; mu.mem_write(sp, struct.pack('<I', v))
    mu.reg_write(UC_X86_REG_ESP, sp); mu.emu_start(ADDR[kind], SENT, count=300000)
    if 'FATAL' in S['t']: continue
    done += 1
    out.write(' '.join(['kind=' + kind, 'g18=%d' % g18, 'g340=%d' % gl[0x105340], 'g344=%d' % gl[0x105344], 'g7d8=%d' % gl[0x2107d8], 'w=' + sparse(w), 'cg=' + cg.hex(),
        'objs=' + ';'.join(sparse(o[1]) for o in objs), 'b09=' + ','.join('%d:%d' % x for x in S['b09_0']), 'pick=%d' % S['pick'], 'hi=%d' % S['hi'],
        'runret=' + ','.join(map(str, S['runret0'])), 'la=%d' % la, 'lb=%d' % lb, 'rec=' + sparse(R), '=>', 'ret=%x' % mu.reg_read(UC_X86_REG_EAX),
        'recafter=' + sparse(bytes(mu.mem_read(REC, 0xa8))), 'cgafter=' + bytes(mu.mem_read(0x21157c, 9)).hex(), 'g66c=%d' % mu.mem_read(0x21066c, 1)[0],
        'trace=' + '|'.join(S['t']) + '|']) + '\n')
out.close()
