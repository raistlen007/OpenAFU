# Differential vectors for the text-table loaders phaser.map (0xa0a45), icon.map (0x1a85c), movie.map (0x19998),
# made by running the original routines in an emulator.
# usage: python maps_vectors.py GAMEDIR vectors_out.txt golden_out.txt N
import struct, sys, os, random
from unicorn import *
from unicorn.x86_const import *
HERE = os.path.dirname(os.path.abspath(__file__))
code = open('/tmp/code.bin', 'rb').read()[8:]
DATA0 = open(os.path.join(HERE, 'sttng_data.bin'), 'rb').read()[8:]
ARENA = 0x1000000; STK = 0x600000; SENT = 0x700000
mu = None
def build():
    global mu
    mu = Uc(UC_ARCH_X86, UC_MODE_32)
    mu.mem_map(0, 0x1000); mu.mem_map(0x10000, 0xe0000); mu.mem_write(0x10000, code); mu.mem_map(0xf0000, 0x190000); mu.mem_write(0xf0000, DATA0)
    mu.mem_map(ARENA, 0x40000); mu.mem_map(STK, 0x10000); mu.mem_map(SENT, 0x1000)
    for a in (0xb14e0, 0xb5935, 0x2160c, 0x276ec, 0x279a8, 0x21aa9, 0x21655, 0x27eac, 0x12e60, 0x1422c): mu.hook_add(UC_HOOK_CODE, hook, begin=a, end=a)
S = {}
def u(n): return struct.unpack('<I', mu.mem_read(mu.reg_read(UC_X86_REG_ESP) + 4 + 4 * n, 4))[0]
def ret(v):
    sp = mu.reg_read(UC_X86_REG_ESP); ra = struct.unpack('<I', mu.mem_read(sp, 4))[0]
    mu.reg_write(UC_X86_REG_ESP, sp + 4); mu.reg_write(UC_X86_REG_EAX, v & 0xffffffff); mu.reg_write(UC_X86_REG_EIP, ra)
def cs(a):
    b = bytes(mu.mem_read(a, 600)); return b[:b.index(0)]
def alloc(n):
    a = S['brk']; S['brk'] += (n + 15) & ~15; return a
def hook(uc, addr, size, ud):
    r = 0
    if addr == 0x2160c:   # the engine's file loader puts the file name after the data
        n = cs(u(0)); d = S['file']; a = alloc(len(d) + len(n) + 1); mu.mem_write(a, d + n + b'\0'); mu.mem_write(u(1), struct.pack('<I', len(d))); r = a
    elif addr == 0x276ec: r = alloc(u(0))
    elif addr in (0x279a8,): r = 0x1000
    elif addr == 0x21aa9: r = 0x2000
    elif addr == 0x21655: pass
    elif addr == 0xb14e0: r = len(cs(u(0)))   # strlen (segment-register code the emulator lacks)
    elif addr == 0xb5935:   # sscanf: standard C semantics for "%lx", "%x" and "%lx %s" (the original uses segment tricks the emulator lacks)
        src = u(0); fmt = cs(u(1)); args = [u(2), u(3)]; ai = 0; n = 0; txt = bytes(mu.mem_read(src, 600)); i = 0; ok = True
        WS = b' \t\n\v\f\r'
        for spec in fmt.replace(b'%l', b'%').split(b'%')[1:]:
            kind = spec[:1]; rest = spec[1:]
            if kind not in (b'x', b's'): raise UcError(UC_ERR_EXCEPTION)
            while i < len(txt) and txt[i] in WS: i += 1
            if i >= len(txt) or txt[i] == 0: break
            if kind == b'x':
                j = i
                if txt[j:j + 1] in (b'+', b'-'): j += 1
                if txt[j:j + 2] in (b'0x', b'0X') and txt[j + 2:j + 3] and chr(txt[j + 2]) in '0123456789abcdefABCDEF': j += 2
                k = j
                while k < len(txt) and chr(txt[k]) in '0123456789abcdefABCDEF': k += 1
                if k == j: break
                v = int(txt[j:k], 16) * (-1 if txt[i:i + 1] == b'-' else 1)
                mu.mem_write(args[ai], struct.pack('<I', v & 0xffffffff)); i = k
            else:
                k = i
                while k < len(txt) and txt[k] != 0 and txt[k] not in WS: k += 1
                mu.mem_write(args[ai], txt[i:k] + b'\0'); i = k
            ai += 1; n += 1
        r = n
    elif addr in (0x27eac, 0x12e60, 0x1422c): S['fatal'] = True; uc.emu_stop()
    ret(r)
ENTRY = {'phaser': 0xa0a45, 'icon': 0x1a85c, 'movie': 0x19998}
def i32(a): return struct.unpack('<i', mu.mem_read(a, 4))[0]
def run(kind, data, flag):
    build()   # a fresh emulator per case: a crashed run leaves the old one unusable
    S.clear(); S.update(brk=ARENA, file=data, fatal=False)
    mu.mem_write(ARENA, bytes(0x40000)); mu.mem_write(STK, bytes(0x10000))
    for a in (0x18aa80, 0x18aa84, 0x18a62c, 0x18a630): mu.mem_write(a, bytes(4))
    mu.mem_write(0x18955b, bytes([flag]))
    for r_ in (UC_X86_REG_EAX, UC_X86_REG_EBX, UC_X86_REG_ECX, UC_X86_REG_EDX, UC_X86_REG_ESI, UC_X86_REG_EDI, UC_X86_REG_EBP): mu.reg_write(r_, 0)
    mu.reg_write(UC_X86_REG_EFLAGS, 2)
    sp = STK + 0x8000; sp -= 4; mu.mem_write(sp, struct.pack('<I', SENT)); mu.reg_write(UC_X86_REG_ESP, sp)
    mu.emu_start(ENTRY[kind], SENT, count=3_000_000)
    if not S["fatal"] and mu.reg_read(UC_X86_REG_EIP) != SENT: raise UcError(UC_ERR_EXCEPTION)
    if S['fatal']: return 'fatal'
    if kind == 'phaser':
        p = mu.reg_read(UC_X86_REG_EAX)
        if p == 0: return 'null'
        n = i32(p); return ','.join('%x' % (i32(p + 4 + 4 * i) & 0xffffffff) for i in range(n)) or '-'
    if kind == 'icon':
        n = i32(0x18aa80); t = i32(0x18aa84)
        return ';'.join('%x:%s' % (i32(t + 8 * i) & 0xffffffff, cs(i32(t + 8 * i + 4)).hex()) for i in range(n)) or '-'
    n = i32(0x18a62c); t = i32(0x18a630)
    return ';'.join('%d|%s|%s|%d' % (i32(t + 16 * i), cs(i32(t + 16 * i + 4)).hex(), cs(i32(t + 16 * i + 8)).hex(), mu.mem_read(t + 16 * i + 12, 1)[0]) for i in range(n)) or '-'
rnd = random.Random(424242)
def gen(kind):
    nl = rnd.choice([b'\r\n', b'\n', b'\r\n', b'\r\n'])
    lines = []
    for _ in range(rnd.randrange(0, 9)):
        t = rnd.randrange(10)
        ws = rnd.choice([b' ', b'  ', b'\t', b' \t '])
        idv = rnd.choice([b'%06x', b'%06X', b'%x', b'%02x'])
        id_ = idv % rnd.randrange(0, 0x1000000) if kind != 'movie' else b'%d' % rnd.choice([0, 3, 21, 47, 120])
        name = rnd.choice([b'a.spr', b'smhdpicard.spr', b'x', b'warp1.fvf', b'w6shgpic.spr'])
        com = rnd.choice([b'', b'', b'# talking head', b'Prologue', b'Warp Sequence 1', b'a b  c'])
        if t == 0: lines.append(b'# comment ' + id_)
        elif t == 1: lines.append(b'')
        elif t == 2: lines.append(rnd.choice([b' ', b'\t']) + (id_ if kind == 'phaser' else id_ + ws + name + ws + com))
        elif kind == 'phaser': lines.append(id_ + rnd.choice([b'', b' ', b'   # x']))
        elif kind == 'icon': lines.append(id_ + ws + name + rnd.choice([b'', ws + b'# c', ws]))
        else: lines.append(id_ + ws + name + ws + com + rnd.choice([b'', b' ']))
    d = nl.join(lines)
    d += rnd.choice([b'', nl, nl + b'\x1a', nl + nl + b'\x1a', b'\x1a'])
    if rnd.randrange(12) == 0: d = d.replace(b'\x1a', b'') + nl + b'\x1a' + nl + b'55 zz.spr' + nl
    return d
N = int(sys.argv[4]); GAME = sys.argv[1]
with open(sys.argv[2], 'w') as vo:
    vo.write('# text-table loader vectors (phaser.map, icon.map, movie.map) from the original routines; see tools/verify/maps_vectors.py\n')
    seen = 0
    while seen < N:
        kind = rnd.choice(['phaser', 'icon', 'movie']); d = gen(kind); flag = rnd.choice([0x7e, 0x7e, 0, 5])
        try: o = run(kind, d, flag)
        except UcError: continue   # the original ran off its buffer into unmapped memory: no defined result
        vo.write('%s %d %s\nout %s\n' % (kind, flag, d.hex() or '-', o)); seen += 1
with open(sys.argv[3], 'w') as go:
    go.write('# the same loaders on the real files (reference for afu-golden-tests); see tools/verify/maps_vectors.py\n')
    for kind, fn in (('phaser', 'phaser.map'), ('icon', 'icon.map'), ('movie', 'movie.map')):
        d = open(os.path.join(GAME, fn), 'rb').read()
        for flag in (0x7e, 0):
            go.write('file %s %d %s\nout %s\n' % (kind, flag, fn, run(kind, d, flag)))
