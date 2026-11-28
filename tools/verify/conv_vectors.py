# Differential vectors for the conversation loader (0x9c05f, w<world>c<number>.bst): the ORIGINAL routine in an emulator.
# usage: python conv_vectors.py GAMEDIR vectors_out.txt golden_out.txt N
import struct, sys, os, random, hashlib
from unicorn import *
from unicorn.x86_const import *
HERE = os.path.dirname(os.path.abspath(__file__))
code = open('/tmp/code.bin', 'rb').read()[8:]
DATA0 = open(os.path.join(HERE, 'sttng_data.bin'), 'rb').read()[8:]
HEAP = 0x1000000; STK = 0x600000; SENT = 0x700000; CONV = 0x500000
mu = None
S = {}
def u(n): return struct.unpack('<I', mu.mem_read(mu.reg_read(UC_X86_REG_ESP) + 4 + 4 * n, 4))[0]
def s(n): return struct.unpack('<i', mu.mem_read(mu.reg_read(UC_X86_REG_ESP) + 4 + 4 * n, 4))[0]
def u32(a): return struct.unpack('<I', mu.mem_read(a, 4))[0]
def i32(a): return struct.unpack('<i', mu.mem_read(a, 4))[0]
def u16(a): return struct.unpack('<H', mu.mem_read(a, 2))[0]
def i16(a): return struct.unpack('<h', mu.mem_read(a, 2))[0]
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
    if addr == 0xb0b03: mu.mem_write(u(0), (cs(u(1)).decode() % (s(2), s(3))).encode() + b'\0'); S['name'] = cs(u(0))
    elif addr == 0x2160c:
        d = S['file']; n = cs(u(0)); a = alloc(len(d) + len(n) + 1); mu.mem_write(a, d + n + b'\0'); mu.mem_write(u(1), struct.pack('<I', len(d))); r = a
    elif addr in (0x279e0, 0x279a8, 0x276ec): r = alloc(u(0))
    elif addr in (0x279d0, 0x21655): pass
    elif addr == 0xb2829: mu.mem_write(u(0), bytes(mu.mem_read(u(1), u(2)))); r = u(0)
    elif addr == 0xb14e0: r = len(cs(u(0)))
    elif addr == 0xb14f9: mu.mem_write(u(0), cs(u(1)) + b'\0'); r = u(0)
    elif addr == 0xb1560: mu.mem_write(u(0), bytes([u(1) & 0xff]) * u(2)); r = u(0)
    elif addr in (0x12e60, 0x1422c): S['fatal'] = True; uc.emu_stop()
    ret(r)
def build():
    global mu
    mu = Uc(UC_ARCH_X86, UC_MODE_32)
    mu.mem_map(0x10000, 0xe0000); mu.mem_write(0x10000, code); mu.mem_map(0xf0000, 0x190000); mu.mem_write(0xf0000, DATA0)
    for a, sz in ((HEAP, 0x400000), (STK, 0x10000), (SENT, 0x1000), (CONV, 0x1000)): mu.mem_map(a, sz)
    for a in (0xb0b03, 0x2160c, 0x279e0, 0x279a8, 0x276ec, 0x279d0, 0x21655, 0xb2829, 0xb14e0, 0xb14f9, 0xb1560, 0x27eac, 0x12e60, 0x1422c):
        mu.hook_add(UC_HOOK_CODE, hook, begin=a, end=a)
def walk(head, nxt):
    out = []
    while head:
        out.append(head); head = u32(head + nxt)
        if len(out) > 5000: raise UcError(UC_ERR_EXCEPTION)
    return out
def dump():
    n = i16(CONV + 2); arr = u32(CONV + 8); tok = []
    for k in range(n):
        e = arr + k * 0xc; cnt = i16(e); st = u32(e + 4)
        tok.append('S%d:n=%d:st=%s' % (k, cnt, bytes(mu.mem_read(st, cnt)).hex() if st and cnt > 0 else '-'))
        for r in walk(u32(e + 8), 0x40):
            ch = ['/'.join('%d.%d' % (u16(c), u16(c + 2)) for c in walk(u32(r + 0x20 + 4 * j), 4)) or '-' for j in range(4)]
            res = []
            for nd in walk(u32(r + 0x30), 8):
                b = u32(nd); res.append('%d/%s' % (1 if u32(b) else 0, '.'.join(str(mu.mem_read(u32(x) + 0xb, 1)[0]) for x in walk(u32(b + 4), 8)) or '-'))
            tx = ['%s|%d|%d|%d' % (cs(u32(t)).hex() or '-', i32(t + 4), i32(t + 8), i16(t + 12)) for t in walk(u32(r + 0x3c), 0x10)]
            tok.append('R:%d:%s:%d:%d:%d:%x:%d:%d:%s:%s:%d:%d:%s' % (i32(r), cs(u32(r + 4)).hex() or '-', i32(r + 8), i32(r + 0xc), u16(r + 0x10), u32(r + 0x14),
                       i32(r + 0x18), i32(r + 0x1c), ','.join(ch), ';'.join(res) or '-', i32(r + 0x34), i32(r + 0x38), ';'.join(tx) or '-'))
    return ' '.join(tok) or '-'
def run(loads, world=2, number=1):
    build(); S.clear(); S.update(brk=HEAP, fatal=False)
    mu.mem_write(CONV, struct.pack('<bbhiI', world, number, 0, 0, 0))
    for data, initial in loads:
        S['file'] = data
        sp = STK + 0x8000
        for v in (initial, CONV, SENT): sp -= 4; mu.mem_write(sp, struct.pack('<I', v))
        mu.reg_write(UC_X86_REG_ESP, sp)
        mu.emu_start(0x9c05f, SENT, count=50_000_000)
        if S['fatal']: return 'fatal'
        if mu.reg_read(UC_X86_REG_EIP) != SENT: raise UcError(UC_ERR_EXCEPTION)
    return dump()
rnd = random.Random(1128)
def pick(*o): return rnd.choice(o)
def rs(n): return bytes(rnd.randrange(1, 256) for _ in range(n))
def response():
    b = bytearray(0x13a); b[0:6] = struct.pack('<Hhh', 0x1128, pick(0, 0, 1, 2), pick(0, 1, 2, 4))
    t = rs(pick(0, 3, 20)); b[6:6 + len(t)] = t
    b[0x105] = rnd.randrange(256)
    for off in (0x108, 0x10a, 0x10c, 0x122, 0x124, 0x126, 0x130, 0x132, 0x134, 0x136, 0x138): b[off:off + 2] = struct.pack('<H', pick(0, 0xffff, rnd.randrange(65536)))
    return bytes(b)
def runs(tag, bodies, bad=False):
    out = b''
    for k, body in enumerate(bodies):
        out += struct.pack('<Hh', tag if not (bad and k) else tag ^ 3, len(body)) + body
    return out + struct.pack('<H', 0x1125)
def textbody():
    b = bytearray(0x10d); t = rs(pick(0, 5, 30)); b[0:len(t)] = t; b[0x103:0x10d] = struct.pack('<iih', rnd.randrange(-5, 99999), pick(-1, 7), pick(-1, 300)); return bytes(b)
def gen():
    d = b''
    for _ in range(rnd.randint(1, 4)):
        d += response()
        for _ in range(rnd.randint(0, 4)):
            k = pick('who', 'chg', 'txt', 'res', 'end')
            if k == 'who': d += runs(0x1129, [struct.pack('<i', pick(0, 1, 5, 0x10, 0x1f, 0x21)) + rs(pick(0, 4)) for _ in range(rnd.randint(1, 3))], rnd.random() < 0.03)
            elif k == 'chg': d += runs(pick(0x1130, 0x1131, 0x1132, 0x1133), [struct.pack('<HH', rnd.randrange(8), rnd.randrange(300)) + rs(pick(0, 4)) for _ in range(rnd.randint(1, 3))], rnd.random() < 0.03)
            elif k == 'txt': d += runs(0x1134, [textbody() for _ in range(rnd.randint(1, 2))], rnd.random() < 0.03)
            elif k == 'res':
                n = pick(0, 1, 2); d += struct.pack('<H', 0x1135) + bytes([n])
                for _ in range(n): body = rs(pick(0, 3)); d += struct.pack('<Hh', 0x1124, len(body)) + body + struct.pack('<H', 0x1123)
            else: d += struct.pack('<H', 0x1125)
    if rnd.random() < 0.04: d += struct.pack('<H', pick(0x1127, 0x112a, 0x1136, 0x1100))
    return d + pick(struct.pack('<HH', 0x1125, 0x1125), struct.pack('<HH', 0x1125, 0x1125), struct.pack('<H', 0x1125))
N = int(sys.argv[4]); GAME = sys.argv[1]
with open(sys.argv[2], 'w') as vo:
    vo.write('# conversation loader vectors from the original routine; see tools/verify/conv_vectors.py\n')
    seen = 0
    while seen < N:
        loads = [(gen(), 1)] + ([(gen(), pick(0, 1))] if rnd.random() < 0.3 else [])
        try: o = run(loads)
        except UcError: continue
        vo.write('%s\nout %s\n' % (' '.join('%d:%s' % (i, d.hex()) for d, i in loads), o)); seen += 1
with open(sys.argv[3], 'w') as go:
    go.write('# the conversation loader on the real files: sha256 of the dump text (afu-golden-tests); see tools/verify/conv_vectors.py\n')
    for f in sorted(os.listdir(GAME)):
        l = f.lower()
        if len(l) == 12 and l[0] == 'w' and l[4] == 'c' and l.endswith('.bst') and l[5:8].isdigit() and all(ch in '0123456789abcdef' for ch in l[1:4]):
            try: o = run([(open(os.path.join(GAME, f), 'rb').read(), 1)], int(l[1:4], 16), int(l[5:8]))
            except UcError as e: o = 'crash'
            go.write('file %s %s %d\n' % (l, hashlib.sha256(o.encode()).hexdigest() if o not in ('fatal', 'crash') else o, len(o)))
