# Differential vectors for the object operations get/drop/activate/deactivate/f56c2/f570c/f57ad (original 0xa5193 ...).
# usage: python objops_vectors.py out.txt N
import struct, random, sys
from unicorn import *
from unicorn.x86_const import *
code = open('/tmp/code.bin', 'rb').read()[8:]
mu = Uc(UC_ARCH_X86, UC_MODE_32)
mu.mem_map(0, 0x1000); mu.mem_map(0x10000, 0xe0000); mu.mem_write(0x10000, code); mu.mem_map(0xf0000, 0x190000)
OBJ = 0x400000; MISC = 0x500000; STK = 0x600000; SENT = 0x700000
for a, s in ((OBJ, 0x10000), (MISC, 0x10000), (STK, 0x10000), (SENT, 0x1000)): mu.mem_map(a, s)
WORLD = MISC
S = {}
def u(n): return struct.unpack('<I', mu.mem_read(mu.reg_read(UC_X86_REG_ESP) + 4 + 4 * n, 4))[0]
def s(n): return struct.unpack('<i', mu.mem_read(mu.reg_read(UC_X86_REG_ESP) + 4 + 4 * n, 4))[0]
def ret(v):
    sp = mu.reg_read(UC_X86_REG_ESP); ra = struct.unpack('<I', mu.mem_read(sp, 4))[0]
    mu.reg_write(UC_X86_REG_ESP, sp + 4); mu.reg_write(UC_X86_REG_EAX, v & 0xffffffff); mu.reg_write(UC_X86_REG_EIP, ra)
def T(x): S['t'].append(x)
def lst(h): return h - 0x1000
def hook(uc, addr, size, ud):
    r = 0
    if addr == 0xad7e4: T('fad7e4(%d)' % s(0)); r = S['ad7'].pop(0) if S['ad7'] else -1
    elif addr == 0xad1a8: T('fad1a8(%d)' % s(0))
    elif addr == 0xad301: T('fad301(%d,%d)' % (S['id'], s(1)))
    elif addr == 0xa7eac: T('fa7eac(%d)' % S['id'])
    elif addr == 0x3986f: T('f3986f(%d)' % s(0))
    elif addr == 0x39be9: T('f39be9(%d)' % s(0))
    elif addr == 0x2b80e: T('lcontains(%x)' % lst(u(0))); r = 0x222 if (S['cq'].pop(0) if S['cq'] else 0) else 0
    elif addr == 0x2b76f: T('lremove(%x)' % lst(u(0))); r = u(0)
    elif addr == 0x2b4c5: T('lpush(%x)' % lst(u(0))); r = u(0)
    elif addr == 0x2b4fa: T('lappend(%x)' % lst(u(0))); r = u(0)
    elif addr == 0xaa4bf: T('queue(%d,%d)' % (S['id'], s(1)))
    elif addr == 0x24d94: T('f24d94(%d)' % s(0))
    ret(r)
for a in (0xad7e4, 0xad1a8, 0xad301, 0xa7eac, 0x3986f, 0x39be9, 0x2b80e, 0x2b76f, 0x2b4c5, 0x2b4fa, 0xaa4bf, 0x24d94, 0x27eac): mu.hook_add(UC_HOOK_CODE, hook, begin=a, end=a)
ADDR = {'get': 0xa5193, 'drop': 0xa5235, 'act': 0xa5546, 'deact': 0xa557d, 'f56c2': 0xa56c2, 'f570c': 0xa570c, 'f57ad': 0xa57ad}
rnd = random.Random(86420)
def pick(*o): return rnd.choice(o)
def sparse(b): return ','.join('%x:%02x' % (i, b[i]) for i in range(len(b)) if b[i]) or '-'
out = open(sys.argv[1], 'w'); N = int(sys.argv[2])
out.write('# object operation vectors from the original routines; see tools/verify/objops_vectors.py\n')
for case in range(N):
    kind = pick(*ADDR); screen = pick(0, 1, 2, 5)
    S.clear(); S.update(t=[], ad7=[pick(-1, -1, 5) for _ in range(2)], cq=[pick(0, 1) for _ in range(8)])
    S['ad70'] = list(S['ad7']); S['cq0'] = list(S['cq'])
    mu.mem_write(MISC, bytes(0x4000)); mu.mem_write(OBJ, bytes(0x1000)); mu.mem_write(STK, bytes(0x10000))
    oid = pick(1, 3, 0x0f, 0x10, 0x20, 0x500 | (screen << 8), 0x30a01, (screen << 8) | 0x20000)
    S['id'] = oid
    m = bytearray(0x108); m[0:4] = struct.pack('<i', oid); m[4] = pick(0, 0x20, 0x40, 0x60); m[5] = pick(0, 0x80, 0x01, 0x81); m[0x30] = pick(0, 1, 2)
    m[0xe8:0xf0] = struct.pack('<Ii', pick(0, 0x9001), pick(1, 1, 0))
    mu.mem_write(OBJ, bytes(m))
    w = bytearray(0x100); w[0x20:0x24] = struct.pack('<i', screen)
    for off in (0x74, 0x78, 0x7c, 0x80, 0x84, 0x88, 0x8c, 0xa4, 0xa8): w[off:off + 4] = struct.pack('<I', 0x1000 + off)
    mu.mem_write(WORLD, bytes(w)); mu.mem_write(0x2115b8, struct.pack('<I', WORLD))
    sp = STK + 0x8000
    for v in (OBJ, SENT): sp -= 4; mu.mem_write(sp, struct.pack('<I', v))
    mu.reg_write(UC_X86_REG_ESP, sp); mu.emu_start(ADDR[kind], SENT, count=300000)
    ma = bytes(mu.mem_read(OBJ, 0x108))
    out.write(' '.join(['kind=' + kind, 'screen=%d' % screen, 'obj=' + sparse(m), 'ad7=' + ','.join(map(str, S['ad70'])), 'cq=' + ','.join(map(str, S['cq0'])), '=>',
        'after=' + (','.join('%x:%02x' % (i, ma[i]) for i in range(0x108) if ma[i] != m[i]) or '-'), 'trace=' + '|'.join(S['t']) + '|']) + '\n')
out.close()
