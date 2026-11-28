# Differential vectors for the phaser data loader (0xa06b9, p_XXXXXX.bst), made by running the original in an emulator.
# usage: python phaser_vectors.py GAMEDIR vectors_out.txt golden_out.txt N
import struct, sys, os, random
from unicorn import *
from unicorn.x86_const import *
HERE = os.path.dirname(os.path.abspath(__file__))
code = open('/tmp/code.bin', 'rb').read()[8:]
DATA0 = open(os.path.join(HERE, 'sttng_data.bin'), 'rb').read()[8:]
ARENA = 0x1000000; STK = 0x600000; SENT = 0x700000
mu = None
S = {}
def build():
    global mu
    mu = Uc(UC_ARCH_X86, UC_MODE_32)
    mu.mem_map(0, 0x1000); mu.mem_map(0x10000, 0xe0000); mu.mem_write(0x10000, code); mu.mem_map(0xf0000, 0x190000); mu.mem_write(0xf0000, DATA0)
    mu.mem_map(ARENA, 0x200000); mu.mem_map(STK, 0x10000); mu.mem_map(SENT, 0x1000)
    for a in (0xb0b03, 0x2160c, 0x276ec, 0x21655, 0x27eac, 0x12e60, 0x1422c): mu.hook_add(UC_HOOK_CODE, hook, begin=a, end=a)
def u(n): return struct.unpack('<I', mu.mem_read(mu.reg_read(UC_X86_REG_ESP) + 4 + 4 * n, 4))[0]
def i32(a): return struct.unpack('<I', mu.mem_read(a, 4))[0]
def ret(v):
    sp = mu.reg_read(UC_X86_REG_ESP); ra = struct.unpack('<I', mu.mem_read(sp, 4))[0]
    mu.reg_write(UC_X86_REG_ESP, sp + 4); mu.reg_write(UC_X86_REG_EAX, v & 0xffffffff); mu.reg_write(UC_X86_REG_EIP, ra)
def cs(a):
    b = bytes(mu.mem_read(a, 300)); return b[:b.index(0)]
def alloc(n):
    a = S['brk']; S['brk'] += (n + 15) & ~15; return a
def hook(uc, addr, size, ud):
    r = 0
    if addr == 0xb0b03:
        mu.mem_write(u(0), (cs(u(1)).decode() % u(2)).encode() + b'\0'); S['name'] = (cs(u(1)).decode() % u(2)).encode()
    elif addr == 0x2160c:
        d = S['file']; n = cs(u(0)); a = alloc(len(d) + len(n) + 1); mu.mem_write(a, d + n + b'\0'); mu.mem_write(u(1), struct.pack('<I', len(d))); r = a
    elif addr == 0x276ec: r = alloc(u(0))
    elif addr == 0x21655: pass
    elif addr in (0x27eac, 0x12e60, 0x1422c): S['fatal'] = True; uc.emu_stop()
    ret(r)
def walk(head):
    out = []
    while head:
        out.append(i32(head)); head = i32(head + 8)
        if len(out) > 1000: raise UcError(UC_ERR_EXCEPTION)
    return out
def run(data, oid=7):
    build(); S.clear(); S.update(brk=ARENA, file=data, fatal=False)
    sp = STK + 0x8000
    for v in (oid, SENT): sp -= 4; mu.mem_write(sp, struct.pack('<I', v))
    mu.reg_write(UC_X86_REG_ESP, sp)
    mu.emu_start(0xa06b9, SENT, count=20_000_000)
    if S['fatal']: return 'fatal'
    if mu.reg_read(UC_X86_REG_EIP) != SENT: raise UcError(UC_ERR_EXCEPTION)
    p = mu.reg_read(UC_X86_REG_EAX); h = bytearray(mu.mem_read(p, 0x28)); lists = []
    for off in (0x10, 0x14, 0x18):
        blocks = walk(struct.unpack('<I', h[off:off + 4])[0]); h[off:off + 4] = bytes(4)
        lists.append(','.join('%d/%s' % (1 if i32(b) else 0, '.'.join(str(mu.mem_read(x + 0xb, 1)[0]) for x in walk(i32(b + 4))) or '-') for b in blocks) or '-')   # condition flag / result kinds in list order
    return 'hdr=%s stun=%s gtp=%s kill=%s' % (h.hex(), lists[0], lists[1], lists[2])
rnd = random.Random(8128)
def entry(n_results=0):
    body = bytes(rnd.randrange(256) for _ in range(rnd.randrange(0, 5)))
    return struct.pack('<HH', 0x1124, len(body)) + body + struct.pack('<H', 0x1123)
def section(tag):
    n = rnd.choice([0, 1, 1, 2, 3])
    return struct.pack('<H', tag) + bytes([n]) + b''.join(entry() for _ in range(n))
def gen():
    ln = rnd.choice([0x1e, 0x20, 0x40, 0x7e])
    body = bytes(rnd.randrange(256) for _ in range(ln))
    magic = rnd.choice([0x1139] * 12 + [0x1138])
    d = struct.pack('<HH', magic, ln) + body
    tags = rnd.choice([[0x1136, 0x1137, 0x1138], [0x1136], [0x1137, 0x1138], [], [0x1138, 0x1136], [0x1136, 0x1136], [0x1137, 0x1137, 0x1137], [0x1136, 0x113a]])
    for t in tags: d += section(t)
    return d
N = int(sys.argv[4]); GAME = sys.argv[1]
with open(sys.argv[2], 'w') as vo:
    vo.write('# phaser data loader vectors (p_XXXXXX.bst) from the original routine; see tools/verify/phaser_vectors.py\n')
    seen = 0
    while seen < N:
        d = gen()
        try: o = run(d)
        except UcError: continue
        vo.write('%s\nout %s\n' % (d.hex(), o)); seen += 1
with open(sys.argv[3], 'w') as go:
    go.write('# the phaser loader on the real p_*.bst files (reference for afu-golden-tests); see tools/verify/phaser_vectors.py\n')
    for f in sorted(os.listdir(GAME)):
        if f.lower().startswith('p_') and f.lower().endswith('.bst'):
            go.write('file %s\nout %s\n' % (f.lower(), run(open(os.path.join(GAME, f), 'rb').read(), int(f[2:8], 16))))
