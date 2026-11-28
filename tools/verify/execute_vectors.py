# Differential vectors for Execute (0xa92ee, newobj/object.cpp): runs the ORIGINAL routine on random synthetic scenarios in
# an emulator with every callee hooked; records the call trace, the return value and the changed bytes. No game data.
# usage: python execute_vectors.py out.txt N      (needs /tmp/code.bin = dump of the original code object)
import struct, random, sys
from unicorn import *
from unicorn.x86_const import *
import os
code = open('/tmp/code.bin', 'rb').read()[8:]
DATA0 = open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'sttng_data.bin'), 'rb').read()[8:]   # for the format strings
OBJ = 0x400000; MISC = 0x500000; STK = 0x600000; SENT = 0x700000
WORLD = MISC; NODES = MISC + 0x1000; PH = OBJ + 0x8000; LISTS = 0x800000
S = {}
mu = None
def u(n): return struct.unpack('<I', mu.mem_read(mu.reg_read(UC_X86_REG_ESP) + 4 + 4 * n, 4))[0]
def s(n): return struct.unpack('<i', mu.mem_read(mu.reg_read(UC_X86_REG_ESP) + 4 + 4 * n, 4))[0]
def ret(v):
    sp = mu.reg_read(UC_X86_REG_ESP); ra = struct.unpack('<I', mu.mem_read(sp, 4))[0]
    mu.reg_write(UC_X86_REG_ESP, sp + 4); mu.reg_write(UC_X86_REG_EAX, v & 0xffffffff); mu.reg_write(UC_X86_REG_EIP, ra)
def oid(addr): return S['ids'].get(addr, -999)
def T(x): S['trace'].append(x)
def cs(a):
    b = bytes(mu.mem_read(a, 200)); return b[:b.index(0)]
def ctx(a):
    ev, so, other, who, x, y = struct.unpack('<B3xIiiii', mu.mem_read(a, 0x18)); return '%d,%d,%d,%d,%d,%d' % (ev, oid(so), other, who, x, y)
def hook(uc, addr, size, ud):
    r = 0
    if addr == 0x3db6a: T('f3db6a(%d)' % (u(0) & 0xff))
    elif addr == 0xa9023: r = S['addr'].get(s(0), 0)
    elif addr == 0xa908e: T('find(%d)' % s(0)); r = S['addr'].get(s(0), 0)
    elif addr == 0xa26ec:
        own, idx = S['lists'].get(u(1), (-999, -1)); T('run(%s;%d,%d)' % (ctx(u(0)), own, idx)); r = S['runret'].pop(0) if S['runret'] else 0
    elif addr == 0xb14f9: mu.mem_write(u(0), cs(u(1)) + b'\0'); r = u(0)
    elif addr == 0xb0b03:
        f = cs(u(1)).decode()
        if f != '@95,34,%d': raise Exception('sprintf ' + f)
        mu.mem_write(u(0), (f % s(2)).encode() + b'\0')
    elif addr == 0xb14e0: r = len(cs(u(0)))
    elif addr == 0xafd5f: T('talk(%d,%d,%d,%s,%d,%d,%d)' % (s(0), oid(u(1)), s(2), cs(u(3)).hex(), s(4), s(5), s(6)))
    elif addr == 0xa52f8: T('fa52f8(%d,%d)' % (oid(u(0)), s(1)))
    elif addr == 0xaced6: T('faced6(%d)' % oid(u(0)))
    elif addr == 0xab55e: T('fab55e(%d,%d)' % (oid(u(0)), oid(u(1))))
    elif addr == 0xaaf8e: T('faaf8e(%d,%d)' % (s(0), oid(u(1))))
    elif addr == 0xaa8fa:
        T('delay(%s;%d)' % (ctx(u(0)), s(1)))
        if struct.unpack('<i', mu.mem_read(u(0) + 0xc, 4))[0] == 0x10: mu.mem_write(u(0) + 0xc, bytes(mu.mem_read(WORLD + 8, 4)))
    elif addr == 0x3c405:
        x, y = struct.unpack('<hh', mu.mem_read(u(1), 4)); T('walk(%d,%d,%d)' % (oid(u(0)), x, y))
        r, nx, ny = S['walk'].pop(0) if S['walk'] else (0, None, None)
        if nx is not None: mu.mem_write(u(1), struct.pack('<hh', nx, ny))
    elif addr == 0xaa4bf: T('queue(%d,%d)' % (oid(u(0)), s(1)))
    elif addr == 0xa139a: T('fa139a(%d,%d)' % (s(0), u(1) & 0xff)); mu.mem_write(WORLD + 0x24, struct.pack('<i', S['sect2']))
    elif addr == 0x3b13f: T('f3b13f()')
    elif addr in (0x12e60, 0x1422c): S['fatal'] = True; uc.emu_stop()
    ret(r)
HOOKS = (0x3db6a, 0xa9023, 0xa908e, 0xa26ec, 0xb14f9, 0xb0b03, 0xb14e0, 0xafd5f, 0xa52f8, 0xaced6, 0xab55e, 0xaaf8e, 0xaa8fa, 0x3c405,
         0xaa4bf, 0xa139a, 0x3b13f, 0xb0874, 0x27eac, 0x12e60, 0x1422c)
def build():
    global mu
    mu = Uc(UC_ARCH_X86, UC_MODE_32)
    mu.mem_map(0x10000, 0xe0000); mu.mem_write(0x10000, code); mu.mem_map(0xf0000, 0x190000); mu.mem_write(0xf0000, DATA0)   # page 0 unmapped: null reads fault
    for a, sz in ((OBJ, 0x10000), (MISC, 0x10000), (STK, 0x10000), (SENT, 0x1000)): mu.mem_map(a, sz)
    for a in HOOKS: mu.hook_add(UC_HOOK_CODE, hook, begin=a, end=a)
build()
rnd = random.Random(9200)
def pick(*o): return rnd.choice(o)
def sparse(b): return ','.join('%x:%02x' % (i, b[i]) for i in range(len(b)) if b[i]) or '-'
out = open(sys.argv[1], 'w'); N = int(sys.argv[2])
out.write('# Execute (0xa92ee) vectors from the original routine; see tools/verify/execute_vectors.py\n')
CH = [1, 3, 5, 0xf]; IT = [0x7000, 0x7001, 0x7003, 0x7004]; TH = [0x20105, 0x30a01, 0x5f0100, 0x20, 0x11]
done = 0
while done < N:
    focus = pick(None, None, None, 'ph', 'ph', 'med')   # steer some cases into the phaser and medical-item branches
    ids = rnd.sample(CH, 2) + rnd.sample(IT, 4 if focus else pick(1, 2, 2, 4)) + rnd.sample(TH, 2)
    n = len(ids)
    S.clear(); S.update(addr={}, ids={}, lists={}, trace=[], fatal=False)
    mu.mem_write(MISC, bytes(0x4000)); mu.mem_write(OBJ, bytes(0x10000)); mu.mem_write(STK, bytes(0x10000))
    objs = []
    for k, i in enumerate(ids):
        a = OBJ + k * 0x200
        m = bytearray(0x108); m[0:4] = struct.pack('<i', i); m[4] = pick(0, 0x20, 0x40, 0x60, 0x60)
        m[0x10:0x14] = struct.pack('<i', pick(0, 40, 300, 1000)); m[0x14:0x18] = struct.pack('<i', pick(0, 60, 250))
        m[0x34:0x3c] = struct.pack('<ii', pick(-1, 7), pick(-1, 0x5f, 3)); m[0x3c:0x40] = struct.pack('<hh', pick(-1, 12), pick(-1, 30, 9))
        t = pick(b'', b'Hi', b'@12', b'!x', b'Hello there'); m[0x5c:0x5c + len(t)] = t
        m[0xcc:0xd0] = struct.pack('<i', pick(-1, -1, -1, pick(*ids), 0x99999 if rnd.random() < 0.05 else -1))
        m[0xc4:0xc8] = struct.pack('<i', pick(0, 9)); m[0x104] = pick(0, 0x20)
        present = [1, 1, pick(0, 1, 1), 1, 0, 0, 0]
        has_ph = rnd.random() < (0.95 if i < 0x10 or focus == 'ph' else 0.6)
        if focus and 0x7000 <= i <= 0x7004 and rnd.random() < 0.9: m[4] = 0x60
        ph = bytearray(0x28)
        if has_ph:
            for off in (6, 7, 9, 0xc, 0xd, 0xe): ph[off] = pick(0, 1, 2, 3, 5, 0xff, 0xfe, 0x80)
            ph[4] = rnd.randrange(256); ph[0xa] = pick(0, 0, 1)
            if focus == 'ph' and i < 0x10 and rnd.random() < 0.9: ph[7] = pick(2, 5); ph[9] = pick(0, 1)
            if focus == 'ph' and i >= 0x10:
                for off in (0xc, 0xd, 0xe): ph[off] = pick(0, 1, 2, 3, 5, 0xff, 0xff)
                ph[7] = pick(0, 1, 3, 5, 9); ph[9] = pick(0, 2, 5)
            if focus == 'med' and i < 0x10: ph[7] = pick(0xfe, 0, 1, 2); ph[9] = pick(1, 2, 3, 5); ph[6] = pick(ph[7], 4, 4)
            present[4:7] = [pick(0, 1), pick(0, 1), pick(0, 1)]
        m0 = bytes(m)   # the form the vector file carries (no pointers)
        for j in range(4):
            if present[j]: m[0xd8 + 4 * j:0xdc + 4 * j] = struct.pack('<I', LISTS + k * 0x100 + j * 8)
        ph_mem = bytearray(ph)
        if has_ph:
            m[0x44:0x48] = struct.pack('<I', PH + k * 0x40)
            for j in range(3):
                if present[4 + j]: ph_mem[0x10 + 4 * j:0x14 + 4 * j] = struct.pack('<I', LISTS + k * 0x100 + (4 + j) * 8)
        for j in range(7): S['lists'][LISTS + k * 0x100 + j * 8] = (i, j)
        S['addr'][i] = a; S['ids'][a] = i
        mu.mem_write(a, bytes(m))
        if has_ph: mu.mem_write(PH + k * 0x40, bytes(ph_mem))
        objs.append(dict(id=i, m0=m0, mem=bytes(m), a=a, ph=bytes(ph), ph_mem=bytes(ph_mem), has_ph=has_ph, present=present))
    w = bytearray(0xb0); w[0] = pick(0, 0, 1); w[8:12] = struct.pack('<i', pick(1, 3)); w[0x18:0x1c] = struct.pack('<i', pick(0, 1, 2, 3, 8))
    w[0x20:0x28] = struct.pack('<ii', pick(0, 1, 2), pick(0, 2, 3, 0x5f, 12))
    l7c = rnd.sample(range(n), rnd.randint(0, 2)); l8c = rnd.sample(range(n), rnd.randint(0, 2))
    mu.mem_write(WORLD, bytes(w))
    for lst, base, field in ((l7c, NODES, 0x7c), (l8c, NODES + 0x400, 0x8c)):
        for j, k in enumerate(lst):
            mu.mem_write(base + j * 0x10, struct.pack('<III', objs[k]['a'], 0, base + (j + 1) * 0x10 if j + 1 < len(lst) else 0))
        mu.mem_write(WORLD + field, struct.pack('<I', base if lst else 0))
    mu.mem_write(0x2115b8, struct.pack('<I', WORLD)); mu.mem_write(0x159554, struct.pack('<i', 1000))   # clock
    depth0 = pick(0, 0, 0, 1); lead0 = 77
    mu.mem_write(0x2115ac, struct.pack('<i', depth0)); mu.mem_write(0x2115bc, struct.pack('<i', lead0)); mu.mem_write(0x2115c0, struct.pack('<I', 0))
    selfk = pick(*range(n), *range(n), -1) if rnd.random() < 0.9 else -1
    event = pick(0, 0, 0, 0, 1, 2, 2, 3, 4, 4, 5, 5, 6, 7)
    who = pick(*ids[:2], *ids[:2], *ids[:2], 0x10, -1, ids[-1])
    other = pick(-1, -1, *ids, *[i for i in ids if 0x7000 <= i <= 0x7004] * 3, 0x7002, ids[selfk] if selfk >= 0 else -1)
    x = pick(-1, 5, 300, 70000); y = pick(-1, 60, 250)
    if focus == 'ph' and rnd.random() < 0.9: event, other, who, selfk = 0, 0x7003, pick(*ids[:2]), pick(n - 1, n - 2, n - 1, n - 2, 0)
    if focus == 'med' and rnd.random() < 0.9: event, other, who, selfk = 0, pick(0x7000, 0x7004, 0x7004), pick(*ids[:2], 5), pick(0, 1)
    S['runret'] = [pick(0, 0x8000, 0x2000, 0x804, 4, 0x800, 2, 0xa000, 0x8002) for _ in range(6)]
    S['walk'] = [(pick(0, 1), *pick((None, None), (None, None), (41, 61), (300, 250))) for _ in range(2)]
    S['sect2'] = pick(struct.unpack('<i', w[0x24:0x28])[0], 0, 0x5f, 4)
    runret0, walk0 = list(S['runret']), list(S['walk'])
    sp = STK + 0x8000
    for v in (y, x, other, who, event, objs[selfk]['a'] if selfk >= 0 else 0, SENT): sp -= 4; mu.mem_write(sp, struct.pack('<I', v & 0xffffffff))
    mu.reg_write(UC_X86_REG_ESP, sp)
    try: mu.emu_start(0xa92ee, SENT, count=5_000_000)
    except UcError: build(); continue          # the original followed a null pointer: no defined result
    if S['fatal'] or mu.reg_read(UC_X86_REG_EIP) != SENT: continue
    r = mu.reg_read(UC_X86_REG_EAX)
    after = []; phafter = []
    for o in objs:
        b = bytes(mu.mem_read(o['a'], 0x108))
        after.append(','.join('%x:%02x' % (i, b[i]) for i in range(0x108) if b[i] != o['mem'][i]) or '-')
        if o['has_ph']:
            p = bytearray(mu.mem_read(PH + objs.index(o) * 0x40, 0x28)); p[0x10:0x1c] = bytes(12); phafter.append('p' + sparse(p))
        else: phafter.append('-')
    cur = struct.unpack('<I', mu.mem_read(0x2115c0, 4))[0]
    out.write(' '.join(['world=' + sparse(w), 'l7c=' + (','.join(map(str, l7c)) or '-'), 'l8c=' + (','.join(map(str, l8c)) or '-'),
        'self=%d' % selfk, 'event=%d' % event, 'who=%d' % who, 'other=%d' % other, 'x=%d' % x, 'y=%d' % y, 'depth=%d' % depth0, 'sect2=%d' % S['sect2'],
        'objs=' + ';'.join(sparse(o['m0']) for o in objs), 'lists=' + ';'.join(''.join(map(str, o['present'])) for o in objs),
        'ph=' + ';'.join(('p' + sparse(o['ph'])) if o['has_ph'] else '-' for o in objs),
        'runret=' + ','.join('%x' % v for v in runret0), 'walk=' + ','.join('%d:%s:%s' % (a, b, c) for a, b, c in walk0),
        '=>', 'ret=%x' % r, 'after=' + ';'.join(after), 'phafter=' + ';'.join(phafter),
        'depth2=%d' % struct.unpack('<i', mu.mem_read(0x2115ac, 4))[0], 'lead=%d' % struct.unpack('<i', mu.mem_read(0x2115bc, 4))[0],
        'cur=%d' % (oid(cur) if cur else 0), 'trace=' + '|'.join(S['trace']) + '|']) + '\n')
    done += 1
out.close()
