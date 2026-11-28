# Differential vectors for the "screen" result executor (original 0xa40ec). usage: python screen_vectors.py out.txt N
import struct, random, sys
from unicorn import *
from unicorn.x86_const import *
code = open('/tmp/code.bin', 'rb').read()[8:]
mu = Uc(UC_ARCH_X86, UC_MODE_32)
mu.mem_map(0, 0x1000); mu.mem_map(0x10000, 0xe0000); mu.mem_write(0x10000, code); mu.mem_map(0xf0000, 0x190000)
OBJ = 0x400000; MISC = 0x500000; STK = 0x600000; SENT = 0x700000
for a, s in ((OBJ, 0x10000), (MISC, 0x10000), (STK, 0x10000), (SENT, 0x1000)): mu.mem_map(a, s)
WORLD = MISC; CTX = MISC + 0x400; REC = MISC + 0x500; NODES = MISC + 0x1000; INFOS = MISC + 0x2000; ANODES = MISC + 0x800
S = {}
def u(n): return struct.unpack('<I', mu.mem_read(mu.reg_read(UC_X86_REG_ESP) + 4 + 4 * n, 4))[0]
def s(n): return struct.unpack('<i', mu.mem_read(mu.reg_read(UC_X86_REG_ESP) + 4 + 4 * n, 4))[0]
def ret(v):
    sp = mu.reg_read(UC_X86_REG_ESP); ra = struct.unpack('<I', mu.mem_read(sp, 4))[0]
    mu.reg_write(UC_X86_REG_ESP, sp + 4); mu.reg_write(UC_X86_REG_EAX, v & 0xffffffff); mu.reg_write(UC_X86_REG_EIP, ra)
def T(x): S['t'].append(x)
def hook(uc, addr, size, ud):
    r = 0
    if addr == 0xa908e: T('find(%d)' % s(0)); r = S['addr'].get(s(0), 0)
    elif addr == 0x3c405:
        x, y = struct.unpack('<hh', mu.mem_read(u(1), 4)); T('f3c405(%d,%d,%d,%d)' % (S['ids'].get(u(0), -999), x, y, s(2)))
    elif addr == 0x1be4d:
        T('pump()'); c = struct.unpack('<i', mu.mem_read(0x159554, 4))[0]; mu.mem_write(0x159554, struct.pack('<i', c + 0x20))
    elif addr == 0x24d94: T('f24d94(%d)' % s(0))
    elif addr == 0x23940: T('f23940(%d,%d)' % (s(0), s(1)))
    elif addr == 0x3b38c: T('f3b38c(%d,%d)' % (s(0), s(1)))
    elif addr == 0x3ccc4: T('f3ccc4(%d,%d)' % (s(0), s(1)))
    elif addr == 0xad435: T('fad435(%s)' % bytes(mu.mem_read(u(0), 36)).hex())
    elif addr == 0xad6d4: T('fad6d4(%s)' % bytes(mu.mem_read(u(0), 36)).hex())
    ret(r)
for a in (0xa908e, 0x3c405, 0x1be4d, 0x24d94, 0x23940, 0x3b38c, 0x3ccc4, 0xad435, 0xad6d4, 0x27eac): mu.hook_add(UC_HOOK_CODE, hook, begin=a, end=a)
rnd = random.Random(2468)
def pick(*o): return rnd.choice(o)
def sparse(b): return ','.join('%x:%02x' % (i, b[i]) for i in range(len(b)) if b[i]) or '-'
out = open(sys.argv[1], 'w'); N = int(sys.argv[2])
out.write('# screen executor vectors from the original routine; see tools/verify/screen_vectors.py\n')
for case in range(N):
    S.clear(); S.update(addr={}, ids={}, t=[])
    mu.mem_write(MISC, bytes(0x4000)); mu.mem_write(OBJ, bytes(0x2000)); mu.mem_write(STK, bytes(0x10000))
    ids = [1, 3, 0x20, 0x21]; objs = []
    for k, i in enumerate(ids):
        m = bytearray(0x108); m[0:4] = struct.pack('<i', i)
        m[0x10:0x18] = struct.pack('<ii', pick(0, 5, 70000, -3), pick(0, 9, 300))
        m[0xe8:0xec] = struct.pack('<I', pick(0, 0x9000 + k))
        a = OBJ + k * 0x200; S['addr'][i] = a; S['ids'][a] = i; objs.append((i, m, a)); mu.mem_write(a, bytes(m))
    leader = pick(1, 3, 0x20)
    away = rnd.sample(range(4), rnd.randint(0, 4))
    for j, k in enumerate(away): mu.mem_write(NODES + j * 0x10, struct.pack('<III', objs[k][2], 0, NODES + (j + 1) * 0x10 if j + 1 < len(away) else 0))
    w = bytearray(0x30)
    for off in (0x20, 0x24, 0x28): w[off:off + 4] = struct.pack('<i', pick(0, 1, 4, 0x5f, 20))
    w[0] = pick(0, 1)
    mu.mem_write(WORLD, bytes(w)); mu.mem_write(WORLD + 0x7c, struct.pack('<I', NODES if away else 0))
    infos = []
    for j, iid in enumerate(rnd.sample([1, 2, 3, 5], rnd.randint(0, 4))):
        d = bytearray(rnd.randrange(256) for _ in range(36)); node = ANODES + j * 0x10; sp_ = INFOS + j * 0x40
        mu.mem_write(sp_, struct.pack('<ii', iid, 0x77) + bytes(d))
        infos.append((iid, d, sp_))
    for j, (iid, d, sp_) in enumerate(infos): mu.mem_write(ANODES + j * 0x10, struct.pack('<III', sp_, 0, ANODES + (j + 1) * 0x10 if j + 1 < len(infos) else 0))
    mu.mem_write(0x21154c, struct.pack('<I', ANODES if infos else 0))
    infoids = [i[0] for i in infos]
    R = bytearray(0x90); R[0xc] = pick(0, 1)
    R[0x14:0x16] = struct.pack('<h', pick(-1, -1, 0, 0x5f, 3, 20, 1))
    R[0x16] = pick(0xff, 0xfe, 0, 1, 4); R[0x17] = pick(0xff, 0, 0x40, 0x41, 3, 0x7f)
    R[0x18] = pick(0xff, 0xff, 1, 2, 3, 9, 5)
    R[0x1a:0x1c] = struct.pack('<h', pick(-1, 0, 12)); R[0x1c:0x1e] = struct.pack('<h', pick(-1, -1, 5))
    for off in range(0x1e, 0x40): R[off] = rnd.randrange(256)
    R[0x40] = pick(0xff, 0, 3, 9); R[0x42:0x44] = struct.pack('<h', pick(-1, -1, 1, 2, 3, 5, 77))
    R[0x44] = pick(0xff, 0, 4); R[0x45] = pick(0xff, 0, 6); R[0x46:0x48] = struct.pack('<h', pick(-1, 0, 8))
    clk = rnd.randrange(0, 1000000); g = pick(0, 7)
    mu.mem_write(0x159554, struct.pack('<i', clk)); mu.mem_write(0x2114dc, struct.pack('<i', g)); mu.mem_write(0x2115bc, struct.pack('<i', leader))
    mu.mem_write(0x2115b8, struct.pack('<I', WORLD))
    mu.mem_write(REC, bytes(R)); mu.mem_write(CTX, struct.pack('<IIii', 0, objs[0][2], -1, 1))
    sp = STK + 0x8000
    for v in (REC, CTX, SENT): sp -= 4; mu.mem_write(sp, struct.pack('<I', v))
    mu.reg_write(UC_X86_REG_ESP, sp); mu.emu_start(0xa40ec, SENT, count=2_000_000)
    wa = bytes(mu.mem_read(WORLD, 0x30)); ra = bytes(mu.mem_read(REC, 0x90))
    ia = ';'.join('%d:%s' % (i[0], bytes(mu.mem_read(i[2] + 8, 36)).hex()) for i in infos) or '-'
    out.write(' '.join(['clk=%d' % clk, 'g=%d' % g, 'leader=%d' % leader, 'w=' + sparse(w),
        'objs=' + ';'.join(sparse(o[1]) for o in objs), 'away=' + (','.join(map(str, away)) or '-'),
        'infos=' + (';'.join('%d:%s' % (i[0], bytes(i[1]).hex()) for i in infos) or '-'), 'rec=' + sparse(R), '=>',
        'ret=%x' % mu.reg_read(UC_X86_REG_EAX), 'wafter=' + sparse(wa), 'recafter=' + sparse(ra), 'infosafter=' + ia,
        'g2=%d' % struct.unpack('<i', mu.mem_read(0x2114dc, 4))[0], 'trace=' + '|'.join(S['t']) + '|']) + '\n')
out.close()
