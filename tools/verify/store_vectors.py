# Differential vectors for the conversation store (0x9d0fc open, 0x9ccb4, 0x9c9fd put away, 0x9cd76 set state, grow helper 0x14ae8):
# the ORIGINAL routines in an emulator with only the allocator, file loader and C library hooked.
# usage: python store_vectors.py vectors_out.txt N
import struct, sys, random
from unicorn import *
from unicorn.x86_const import *
HERE = __import__('os').path.dirname(__import__('os').path.abspath(__file__))
code = open('/tmp/code.bin', 'rb').read()[8:]
DATA0 = open(__import__('os').path.join(HERE, 'sttng_data.bin'), 'rb').read()[8:]
HEAP = 0x1000000; STK = 0x600000; SENT = 0x700000
mu = None; S = {}
def u(n): return struct.unpack('<I', mu.mem_read(mu.reg_read(UC_X86_REG_ESP) + 4 + 4 * n, 4))[0]
def s(n): return struct.unpack('<i', mu.mem_read(mu.reg_read(UC_X86_REG_ESP) + 4 + 4 * n, 4))[0]
def u32(a): return struct.unpack('<I', mu.mem_read(a, 4))[0]
def ret(v):
    sp = mu.reg_read(UC_X86_REG_ESP); ra = struct.unpack('<I', mu.mem_read(sp, 4))[0]
    mu.reg_write(UC_X86_REG_ESP, sp + 4); mu.reg_write(UC_X86_REG_EAX, v & 0xffffffff); mu.reg_write(UC_X86_REG_EIP, ra)
def cs(a):
    out = b''
    while True:
        b = bytes(mu.mem_read(a + len(out), 64))
        if 0 in b: return out + b[:b.index(0)]
        out += b
def alloc(n):
    a = S['brk']; S['brk'] += (n + 15) & ~15; return a
def hook(uc, addr, size, ud):
    r = 0
    if addr == 0xb0b03: mu.mem_write(u(0), (cs(u(1)).decode() % (s(2), s(3))).encode() + b'\0'); S['name'] = cs(u(0)).decode()
    elif addr == 0x2160c:
        d = S['files'].get(S['name'])
        if d is None: r = 0
        else:
            n = S['name'].encode(); a = alloc(len(d) + len(n) + 1); mu.mem_write(a, d + n + b'\0'); mu.mem_write(u(1), struct.pack('<I', len(d))); r = a
    elif addr in (0x279e0, 0x279a8, 0x276ec): r = alloc(u(0))
    elif addr in (0x279d0, 0x21655, 0x27714, 0xa50f3): pass
    elif addr == 0xb2829: mu.mem_write(u(0), bytes(mu.mem_read(u(1), u(2)))); r = u(0)
    elif addr == 0xb14e0: r = len(cs(u(0)))
    elif addr == 0xb14f9: mu.mem_write(u(0), cs(u(1)) + b'\0'); r = u(0)
    elif addr == 0xb1560: mu.mem_write(u(0), bytes([u(1) & 0xff]) * u(2)); r = u(0)
    elif addr == 0x27eac: S['log'] += 1
    elif addr in (0x12e60, 0x1422c):
        if addr == 0x1422c: S['fatal'] = True; uc.emu_stop()
    ret(r)
def build():
    global mu
    mu = Uc(UC_ARCH_X86, UC_MODE_32)
    mu.mem_map(0x10000, 0xe0000); mu.mem_write(0x10000, code); mu.mem_map(0xf0000, 0x190000); mu.mem_write(0xf0000, DATA0)
    for a, sz in ((HEAP, 0x400000), (STK, 0x10000), (SENT, 0x1000)): mu.mem_map(a, sz)
    for a in (0xb0b03, 0x2160c, 0x279e0, 0x279a8, 0x276ec, 0x279d0, 0x21655, 0x27714, 0xa50f3, 0xb2829, 0xb14e0, 0xb14f9, 0xb1560, 0x27eac, 0x12e60, 0x1422c):
        mu.hook_add(UC_HOOK_CODE, hook, begin=a, end=a)
    for a in (0x211540, 0x211534, 0x211528): mu.mem_write(a, b'\0' * 4)
def call(fn, *args):
    sp = STK + 0x8000
    for v in reversed((0,) + tuple(args)): pass
    sp -= 4
    for v in reversed(args): sp -= 4; mu.mem_write(sp, struct.pack('<I', v & 0xffffffff))
    sp -= 4; mu.mem_write(sp, struct.pack('<I', SENT))
    mu.reg_write(UC_X86_REG_ESP, sp)
    mu.emu_start(fn, SENT, count=20_000_000)
def dump():
    used, cap = u32(0x21153c), u32(0x211538); sused, scap = u32(0x211530), u32(0x21152c); bused, bcap = u32(0x211524), u32(0x211520)
    tab, sit, st = u32(0x211540), u32(0x211534), u32(0x211528)
    t = []
    for k in range(used):
        w, n, c, p = struct.unpack('<bbhh', mu.mem_read(tab + 12 * k, 6)); t.append('%d.%d.%d.%d' % (w, n, c, p))
    q = []
    for k in range(sused):
        c, o = struct.unpack('<hh', mu.mem_read(sit + 12 * k, 4)); q.append('%d.%d' % (c, o))
    b = bytes(mu.mem_read(st, bused)).hex() if bused else '-'
    return 'cap=%d,%d,%d used=%d,%d,%d T=%s P=%s B=%s' % (cap, scap, bcap, used, sused, bused, ','.join(t) or '-', ','.join(q) or '-', b)
def run(files, ops):
    build(); S.clear(); S.update(brk=HEAP, fatal=False, log=0, files={'w%03xc%03d.bst' % k: v for k, v in files.items()})
    res = []
    for op in ops:
        S['log'] = 0
        try:
            if op[0] == 'o': call(0x9d0fc, op[1], op[2], op[3], 0, 0, STK + 0x100); res.append('o')
            else:
                call(0x9cd76, *op[1:6])
                res.append('f' if S['fatal'] else ('b' if S['log'] else 'k'))
        except UcError: return None
        if S['fatal']: break
    return ' '.join(res) + ' | ' + dump()
rnd = random.Random(0x9d0fc)
def pick(*o): return rnd.choice(o)
def gen():
    d = b''; mx = 0
    for _ in range(rnd.randint(1, 5)):
        b = bytearray(0x13a); sit = rnd.randrange(4); rid = rnd.randrange(6); mx = max(mx, sit)
        b[0:6] = struct.pack('<Hhh', 0x1128, sit, rid); b[0x105] = pick(0, 1, 2, 3, 4, rnd.randrange(256))
        d += bytes(b) + struct.pack('<H', 0x1125)
    return d + struct.pack('<H', 0x1125), mx + 1
N = int(sys.argv[2])
with open(sys.argv[1], 'w') as vo:
    vo.write('# conversation store vectors from the original routines; see tools/verify/store_vectors.py\n')
    seen = 0
    while seen < N:
        keys = [(pick(1, 2, 0x5f, 7), rnd.randrange(4)) for _ in range(rnd.randint(1, 3))]
        files = {}; counts = {}
        for w, n in keys: files[(w, n)], counts[(w, n)] = gen()
        ops = []
        for _ in range(rnd.randint(1, 10)):
            w, n = rnd.choice(keys)
            if rnd.random() < 0.4: ops.append(('o', w, n, rnd.randrange(counts[(w, n)])))
            else: ops.append(('s', w, n, rnd.randrange(counts[(w, n)] + (1 if rnd.random() < 0.05 else 0)), rnd.randrange(-1, 7), rnd.randrange(6)))
        o = run(files, ops)
        if o is None: continue
        vo.write('F %s\nO %s\nout %s\n' % (' '.join('%d.%d:%s' % (w, n, d.hex()) for (w, n), d in files.items()),
                                          ' '.join(','.join(str(x) for x in op) for op in ops), o)); seen += 1
