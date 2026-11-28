# Differential vectors for the conversation runner: 0x9d0fc with run=1 (real store, loader and step 0x9ac1c running);
# only objects, sprites, dialogs, menus, voice, rand and the result runner are scripted and traced.
# usage: python step_vectors.py vectors_out.txt N
import struct, sys, random, os
from unicorn import *
from unicorn.x86_const import *
HERE = os.path.dirname(os.path.abspath(__file__))
code = open('/tmp/code.bin', 'rb').read()[8:]
DATA0 = open(os.path.join(HERE, 'sttng_data.bin'), 'rb').read()[8:]
HEAP = 0x1000000; STK = 0x600000; SENT = 0x700000; OBJ = 0x500000; SPR = 0x580000; WORLD = 0x590000
mu = None; S = {}
def u(n): return struct.unpack('<I', mu.mem_read(mu.reg_read(UC_X86_REG_ESP) + 4 + 4 * n, 4))[0]
def s(n): return struct.unpack('<i', mu.mem_read(mu.reg_read(UC_X86_REG_ESP) + 4 + 4 * n, 4))[0]
def u32(a): return struct.unpack('<I', mu.mem_read(a, 4))[0]
def i32(a): return struct.unpack('<i', mu.mem_read(a, 4))[0]
def ret(v):
    sp = mu.reg_read(UC_X86_REG_ESP); ra = struct.unpack('<I', mu.mem_read(sp, 4))[0]
    mu.reg_write(UC_X86_REG_ESP, sp + 4); mu.reg_write(UC_X86_REG_EAX, v & 0xffffffff); mu.reg_write(UC_X86_REG_EIP, ra)
def cs(a):
    out = b''
    while True:
        b = bytes(mu.mem_read(a + len(out), 64))
        if 0 in b: return out + b[:b.index(0)]
        out += b
def hx(b): return b.hex() or '-'
def alloc(n):
    a = S['brk']; S['brk'] += (n + 15) & ~15; return a
def tok(h): return 'S' if h == 0x18aa44 else ('s%d' % h if h >= 0x1000 else 'h%d' % h)
def nextq(name, default=0):
    q = S['q'][name]; return q.pop(0) if q else default
def hook(uc, addr, size, ud):
    r = 0; T = S['trace']
    if addr == 0xb0b03: mu.mem_write(u(0), (cs(u(1)).decode() % (s(2), s(3))).encode() + b'\0'); S['name'] = cs(u(0)).decode()
    elif addr == 0x2160c:
        d = S['files'].get(S['name'])
        if d is not None:
            n = S['name'].encode(); a = alloc(len(d) + len(n) + 1); mu.mem_write(a, d + n + b'\0'); mu.mem_write(u(1), struct.pack('<I', len(d))); r = a
    elif addr in (0x279e0, 0x279a8, 0x276ec): r = alloc(u(0))
    elif addr in (0x279d0, 0x21655, 0x27714, 0xa50f3): pass
    elif addr == 0xb2829: mu.mem_write(u(0), bytes(mu.mem_read(u(1), u(2)))); r = u(0)
    elif addr == 0xb14e0: r = len(cs(u(0)))
    elif addr == 0xb14f9: mu.mem_write(u(0), cs(u(1)) + b'\0'); r = u(0)
    elif addr == 0xb1560: mu.mem_write(u(0), bytes([u(1) & 0xff]) * u(2)); r = u(0)
    elif addr == 0xb5935:
        st = cs(u(0)).decode('latin1'); pos = 0
        def sk():
            nonlocal pos
            while pos < len(st) and st[pos] in ' \t\n\v\f\r': pos += 1
        hexd = '0123456789abcdefABCDEF'
        sk(); n = 0
        if pos < len(st) and st[pos] in hexd:
            a = int(st[pos], 16); pos += 1; mu.mem_write(u(2), struct.pack('<I', a)); n = 1
            sk()
            if pos < len(st) and st[pos] in hexd:
                v = int(st[pos], 16); pos += 1
                if pos < len(st) and st[pos] in hexd: v = v * 16 + int(st[pos], 16); pos += 1
                mu.mem_write(u(3), struct.pack('<I', v)); n = 2
        r = n
    elif addr == 0xa908e:
        i = s(0); T.append('F%d' % i); r = OBJ + 0x200 * i if i in S['objs'] else 0
    elif addr == 0x2b80e:
        p = u(1); oid = S['ptr2id'].get(p, 0) if p else 0; T.append('T%d' % oid); r = 1 if p and oid in S['team'] else 0
    elif addr == 0x142c8: T.append('f%d' % u(0)); r = S['spr'][u(0)][0] if u(0) in S['spr'] else 0
    elif addr == 0x20cec: T.append('i%d' % u(0)); r = SPR + 0x20 * (u(0) - 0x1000)
    elif addr == 0x20d10: T.append('g%d' % u(0)); r = S['spr'][u(0)][1] if u(0) in S['spr'] else 0
    elif addr == 0x24492: T.append('p%d,%d' % (u(0), s(1)))
    elif addr == 0x275d0: T.append('n%d' % u(0)); r = nextq('anim')
    elif addr == 0x1be4d:
        h = u(0); m = s(1); T.append('r%s,%d' % (tok(h), m)); r = nextq('menu') if (h in S['menus'] and m == 6) else 0
    elif addr == 0x2769f: T.append('P')
    elif addr == 0x226b0: T.append('c%d' % s(1))
    elif addr == 0x1f472:
        n = s(4); arr = u(3); texts = [hx(cs(u32(arr + 4 * k))) for k in range(n)]
        S['hc'] += 1; S['menus'].add(S['hc']); T.append('M' + ','.join(texts)); r = S['hc']
    elif addr == 0x1fd66: T.append('m%d' % u(0)); r = 0x7000
    elif addr == 0x1e3d0:
        S['hc'] += 1; T.append('D%s,%d,%d,%d,%d' % (hx(cs(u(3))), s(4), s(5), s(6), s(7))); r = S['hc']
    elif addr == 0x1ebda: T.append('d%d' % u(0)); r = 0x7000
    elif addr == 0xb04fb:
        S['vc'] += 1; T.append('V%d,%d,%d,%d' % (s(1), s(2), s(3), s(4))); r = S['vc']
    elif addr == 0xb1b57: T.append('R'); r = nextq('rand')
    elif addr == 0xa26ec:
        c = u(0); T.append('X%d,%d,%d,%d,%d,%d' % (mu.mem_read(c, 1)[0], S['ptr2id'].get(u32(c + 4), 0), i32(c + 8), i32(c + 0xc), i32(c + 0x10), i32(c + 0x14)))
    elif addr == 0x27eac:
        m = cs(u(0)); T.append('L' + hx(m))
        if m.startswith(b'*FATAL'): S['fatal'] = True; uc.emu_stop()
    elif addr == 0x2678a: T.append('Z')
    elif addr in (0x12e60, 0x1422c):
        if addr == 0x1422c: S['fatal'] = True; uc.emu_stop()
    ret(r)
HOOKS = (0xb0b03, 0x2160c, 0x279e0, 0x279a8, 0x276ec, 0x279d0, 0x21655, 0x27714, 0xa50f3, 0xb2829, 0xb14e0, 0xb14f9, 0xb1560, 0xb5935, 0xa908e, 0x2b80e, 0x142c8,
         0x20cec, 0x20d10, 0x24492, 0x275d0, 0x1be4d, 0x2769f, 0x226b0, 0x1f472, 0x1fd66, 0x1e3d0, 0x1ebda, 0xb04fb, 0xb1b57, 0xa26ec, 0x27eac, 0x2678a, 0x12e60, 0x1422c)
def build():
    global mu
    mu = Uc(UC_ARCH_X86, UC_MODE_32)
    mu.mem_map(0x10000, 0xe0000); mu.mem_write(0x10000, code); mu.mem_map(0xf0000, 0x190000); mu.mem_write(0xf0000, DATA0)
    for a, sz in ((HEAP, 0x400000), (STK, 0x10000), (SENT, 0x1000), (OBJ, 0x10000), (SPR, 0x1000), (WORLD, 0x1000)): mu.mem_map(a, sz)
    for a in HOOKS: mu.hook_add(UC_HOOK_CODE, hook, begin=a, end=a)
def call(fn, *args):
    sp = STK + 0x8000; sp -= 4
    for v in reversed(args): sp -= 4; mu.mem_write(sp, struct.pack('<I', v & 0xffffffff))
    sp -= 4; mu.mem_write(sp, struct.pack('<I', SENT)); mu.reg_write(UC_X86_REG_ESP, sp)
    mu.emu_start(fn, SENT, count=3_000_000)
    if len(S['trace']) > 1500: raise UcError(UC_ERR_EXCEPTION)   # ran away (the instruction limit stops quietly)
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
    rl = []; node = u32(0x2114f0)
    while node:
        buf = u32(node); rl.append(bytes(mu.mem_read(buf, u32(buf))).hex()); node = u32(node + 8)
    return 'cap=%d,%d,%d used=%d,%d,%d T=%s P=%s B=%s RL=%s SP=%d,%d,%d,%d' % (cap, scap, bcap, used, sused, bused, ','.join(t) or '-', ','.join(q) or '-', b, '/'.join(rl) or '-',
        u32(0x2114dc), i32(0x2114e0), i32(0x1683ac), i32(0x1683b0))
def run(c):
    build(); S.clear()
    S.update(brk=HEAP, fatal=False, trace=[], hc=0, vc=0, menus=set(), files={'w%03xc%03d.bst' % k: v for k, v in c['files'].items()},
             objs=c['objs'], team=set(c['team']), spr=c['spr'], ptr2id={}, q={k: list(v) for k, v in c['q'].items()})
    for i, (fl, x, y, scr, sp, kind) in c['objs'].items():
        a = OBJ + 0x200 * i; S['ptr2id'][a] = i
        mu.mem_write(a, struct.pack('<IIIII', i, fl, 0, 0, x)); mu.mem_write(a + 0x14, struct.pack('<i', y)); mu.mem_write(a + 0x30, struct.pack('<b', scr))
        mu.mem_write(a + 0xe8, struct.pack('<I', sp)); mu.mem_write(a + 0xec, struct.pack('<I', kind))
        mu.mem_write(a + 0x10, struct.pack('<i', x))
    for h, (f1, f2, sid, x, y) in c['spr'].items():
        a = SPR + 0x20 * (h - 0x1000); mu.mem_write(a, struct.pack('<i', sid)); mu.mem_write(a + 0x10, struct.pack('<ii', x, y))
    wf, sector, screen, dspk = c['world']
    mu.mem_write(WORLD, struct.pack('<B', wf)); mu.mem_write(WORLD + 8, struct.pack('<i', dspk)); mu.mem_write(WORLD + 0x20, struct.pack('<ii', screen, sector)); mu.mem_write(WORLD + 0x7c, struct.pack('<I', 0x1234))
    mu.mem_write(0x2115b8, struct.pack('<I', WORLD))
    mu.mem_write(0x2115c0, struct.pack('<I', (OBJ + 0x200 * c['exec']) if c['exec'] >= 0 else 0))
    mu.mem_write(0x1683c0, struct.pack('<I', c['replay']))
    outs = []
    for (w, n, sit, who) in c['calls']:
        call(0x9d0fc, w, n, sit, who, 1, STK + 0x100)
        if S['fatal']: return None
        outs.append(mu.mem_read(STK + 0x100, 1)[0])
    return ' '.join(S['trace']) + ' | OUT=' + ','.join(map(str, outs)) + ' ' + dump()
rnd = random.Random(0x9ac1c)
def pick(*o): return rnd.choice(o)
def rs(n, alphabet='abcdefghijklmnop'): return bytes(ord(rnd.choice(alphabet)) for _ in range(n))
WHO = [0]
def long_text(kind):
    if kind == 'gt':   # 0xfe long, '>' at 0xfd
        return rs(0xfd) + b'>'
    m = rnd.randint(1, 3); ns = rnd.randint(2, 3); open_at = 0xfc - 4 * m
    ents = b''.join(bytes([ord('0') + (WHO[0] if rnd.random() < 0.7 else rnd.randrange(0, 4))]) + ('%1x%02x' % (rnd.randrange(16), rnd.randrange(256))).encode() for _ in range(m))
    if rnd.random() < 0.15: ents = ents[:-3] + b'zz!'   # a failing scan
    return rs(open_at - ns) + b' ' * ns + b'@' + ents + b'@'
RICH = [False]
def response(sit, rid, who_masks):
    b = bytearray(0x13a); b[0:6] = struct.pack('<Hhh', 0x1128, sit, rid)
    kind = pick('short', 'space', 'space', 'space', 'empty', 'at', 'at') if not RICH[0] else pick('short', 'space', 'at', 'at')
    t = {'short': rs(rnd.randint(1, 12)), 'empty': b'', 'space': b' ' + rs(5), 'at': long_text('at')}[kind]
    b[6:6 + len(t)] = t
    b[0x105] = pick(1, 2, 2, 2, 2, 0, 3) if not RICH[0] else pick(1, 2, 2, 2)
    b[0x10a:0x10c] = struct.pack('<h', pick(-1, 3, 0)); b[0x10c:0x10e] = struct.pack('<h', pick(-1, -1, -1, -1, 0, 1) if not RICH[0] else pick(-1, -1, -1, 1))
    b[0x122:0x126] = struct.pack('<i', pick(-1, 0x10, 1, 2, 0x21, 0x31, 0x35, 0x45, 3, 0x22) if not RICH[0] else pick(-1, 1, 2, 0x21, 0x10, 0x31, 3, 2))
    b[0x126:0x128] = struct.pack('<h', pick(-1, 7, 0))
    b[0x130:0x134] = struct.pack('<i', rnd.randrange(-4, 9999)); b[0x134:0x138] = struct.pack('<i', pick(0xfb, 0xfc, 0xfd, 0xfd, 0, 5, 0x100) if not RICH[0] else pick(0xfb, 0xfc, 0xfd, 0xfd, 0xfd, 0, 5)); b[0x138:0x13a] = struct.pack('<H', pick(0, 0xffff, rnd.randrange(65536)))
    return bytes(b)
def runs(tag, bodies): return b''.join(struct.pack('<Hh', tag, len(x)) + x for x in bodies) + struct.pack('<H', 0x1125)
def textbody():
    b = bytearray(0x10d); t = long_text('gt') if rnd.random() < 0.2 else rs(rnd.randint(1, 20)); b[0:len(t)] = t
    b[0x103:0x10d] = struct.pack('<iih', rnd.randrange(-5, 99999), pick(-1, 7, 3), pick(-1, 300, 1)); return bytes(b)
def gen_file():
    d = b''; rid = 0
    for _ in range(rnd.randint(2, 5)):
        sit = pick(0, 0, 0, 1); d += response(sit, rid, None); rid += 1
        if rnd.random() < 0.95: d += runs(0x1129, [struct.pack('<I', pick(0xffffffff, 0xffffffff, 0xffffffff, 1, 2, 0x10000, 0x10000, 0x1f, 0x1e)) + b'\0' * pick(0, 2)])
        for k in (0x1130, 0x1131, 0x1132, 0x1133):
            if rnd.random() < 0.25: d += runs(k, [struct.pack('<HH', rnd.randrange(2), rnd.randrange(5)) for _ in range(rnd.randint(1, 2))])
        if rnd.random() < 0.3:
            n = pick(1, 2); d += struct.pack('<H', 0x1135) + bytes([n])
            for _ in range(n): body = rs(pick(0, 3)); d += struct.pack('<Hh', 0x1124, len(body)) + body + struct.pack('<H', 0x1123)
        if rnd.random() < 0.6: d += runs(0x1134, [textbody() for _ in range(rnd.randint(1, 3))])
        d += struct.pack('<H', 0x1125)
    return d + struct.pack('<H', 0x1125)
def gen_case():
    RICH[0] = rnd.random() < 0.6
    WHO[0] = pick(0, 1, 2, 3)
    files = {}; keys = [(pick(1, 2, 0x20, 0x5f) if not RICH[0] else pick(1, 2, 2), rnd.randrange(3)) for _ in range(rnd.randint(1, 2))]
    for k in keys: files[k] = gen_file()
    ids = rnd.sample(range(0, 8), 6) + [0x11]
    objs = {}; spr = {}
    for h in range(4): spr[0x1000 + h] = (pick(0, 1, 1), pick(0, 2, 4, 0x10, 0x14), pick(0, 1, 2, 3), rnd.randrange(0, 100), rnd.randrange(0, 100))
    for i in ids: objs[i] = (pick(0x20, 0x20, 0, 0x60), rnd.randrange(0, 400), rnd.randrange(0, 100), pick(1, 2, 2), pick(0, 0x1000, 0x1001, 0x1002, 0x1003), pick(1, 1, 0, 2))
    c = dict(files=files, objs=objs, spr=spr, team=[i for i in ids if rnd.random() < (0.8 if not RICH[0] else 0.95)],
             world=(pick(0, 0, 0, 0, 0, 1) if not RICH[0] else 0, pick(0, 0, 0x5f, 0x20) if not RICH[0] else pick(0, 0x5f), pick(1, 2), pick(1, 2, 3)), exec=pick(-1, -1, ids[0]), replay=pick(0, 1),
             calls=[], q={'anim': [pick(0x29, 0x2a, 9, 0x21, 0x1b) for _ in range(rnd.randint(0, 6))], 'menu': [pick(0, 1) for _ in range(6)], 'rand': [rnd.randrange(0, 0x7fff) for _ in range(6)]})
    for _ in range(rnd.randint(1, 2)):
        w, n = rnd.choice(keys); c['calls'].append((w, n, 0, WHO[0] if RICH[0] and rnd.random() < 0.8 else pick(-1, 0, 1, 2, 3, 0x10, 0x11, 5)))
    return c
def fmt(c):
    o = ['F ' + ' '.join('%d.%d:%s' % (w, n, d.hex()) for (w, n), d in c['files'].items()),
         'K flag=%d sector=%d screen=%d dspk=%d exec=%d replay=%d' % (c['world'][0], c['world'][1], c['world'][3 - 1], c['world'][3], c['exec'], c['replay']),
         'O ' + ' '.join('%d,%d,%d,%d,%d,%d,%d' % ((i,) + v) for i, v in c['objs'].items()),
         'T ' + (' '.join(map(str, c['team'])) or '-'),
         'S ' + ' '.join('%d,%d,%d,%d,%d,%d' % ((h,) + v) for h, v in c['spr'].items()),
         'Q ' + ' '.join('%s:%s' % (k, ','.join(map(str, v)) or '-') for k, v in c['q'].items()),
         'A ' + ' '.join('%d,%d,%d,%d' % x for x in c['calls'])]
    return '\n'.join(o)
N = int(sys.argv[2])
with open(sys.argv[1], 'w') as vo:
    vo.write('# conversation runner vectors from the original (0x9d0fc run=1, step 0x9ac1c); see tools/verify/step_vectors.py\n')
    seen = tries = 0
    while seen < N and tries < N * 400:
        tries += 1; c = gen_case()
        try: o = run(c)
        except UcError: continue
        if o is None: continue
        if ' D' not in o and rnd.random() > 0.1: continue   # keep mostly cases where something is said
        vo.write(fmt(c) + '\nout ' + o + '\n'); seen += 1
    print('cases', seen, 'tries', tries)
