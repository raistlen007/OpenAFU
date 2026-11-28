# Golden output of the original screen-list loader 0xa0da4 (STTNG.OVL) run on the real data files.
# usage: python screenlist_golden.py GAMEDIR out.txt
import struct, sys, os, hashlib
from unicorn import *
from unicorn.x86_const import *
code = open('/tmp/code.bin', 'rb').read()[8:]
GAME = sys.argv[1]
files = {f.lower(): os.path.join(GAME, f) for f in os.listdir(GAME)}
mu = Uc(UC_ARCH_X86, UC_MODE_32)
mu.mem_map(0, 0x1000); mu.mem_map(0x10000, 0xe0000); mu.mem_write(0x10000, code); mu.mem_map(0xf0000, 0x190000)
mu.mem_write(0xf0000, open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'sttng_data.bin'), 'rb').read()[8:])
ARENA = 0x1000000; STK = 0x600000; SENT = 0x700000; WORLD = 0x500000
mu.mem_map(ARENA, 0x1000000); mu.mem_map(STK, 0x10000); mu.mem_map(SENT, 0x1000); mu.mem_map(WORLD, 0x1000)
S = {}
def u(n): return struct.unpack('<I', mu.mem_read(mu.reg_read(UC_X86_REG_ESP) + 4 + 4 * n, 4))[0]
def ret(v):
    sp = mu.reg_read(UC_X86_REG_ESP); ra = struct.unpack('<I', mu.mem_read(sp, 4))[0]
    mu.reg_write(UC_X86_REG_ESP, sp + 4); mu.reg_write(UC_X86_REG_EAX, v & 0xffffffff); mu.reg_write(UC_X86_REG_EIP, ra)
def cs(a):
    b = bytes(mu.mem_read(a, 64)); return b[:b.index(0)].decode()
def alloc(n):
    a = S['brk']; S['brk'] += (n + 15) & ~15; return a
def hook(uc, addr, size, ud):
    r = 0
    if addr == 0xb0b03:
        fmt = cs(u(1)); args = [u(2), u(3)]; k = 0; o = ''; i = 0
        while i < len(fmt):
            if fmt[i] == '%':
                j = i + 1
                while fmt[j] not in 'dx': j += 1
                o += ('%' + fmt[i + 1:j] + fmt[j]) % args[k]; k += 1; i = j + 1
            else: o += fmt[i]; i += 1
        mu.mem_write(u(0), o.encode() + b'\0'); S['log'].append('open ' + o)
    elif addr == 0x2160c:
        n = cs(u(0)).lower()
        if n not in files: S['log'].append('missing ' + n); r = 0
        else:
            d = open(files[n], 'rb').read(); a = alloc(len(d) + 16)
            mu.mem_write(a, d); mu.mem_write(u(1), struct.pack('<I', len(d))); S['bufs'][n] = (a, len(d)); r = a
    elif addr == 0x21655: pass
    elif addr == 0x276ec: n = u(0); r = alloc(n); S['sizes'].append((r, n))
    elif addr == 0x2b4fa: S['list'].append(u(1)); r = 0x1234
    elif addr in (0x27eac, 0x12e60, 0x1422c): S['fatal'] = True; uc.emu_stop()
    ret(r)
for a in (0xb0b03, 0x2160c, 0x21655, 0x276ec, 0x2b4fa, 0x27eac, 0x12e60, 0x1422c): mu.hook_add(UC_HOOK_CODE, hook, begin=a, end=a)
out = open(sys.argv[2], 'w')
out.write('# golden output of the original screen-list loader 0xa0da4; see tools/verify/screenlist_golden.py\n')
for w in (2, 3, 4, 5, 6, 7, 0x10, 0x5f, 0):
    if 'w_%02xstrt.bst' % w not in files: continue
    S.clear(); S.update(brk=ARENA, log=[], bufs={}, sizes=[], list=[], fatal=False)
    mu.mem_write(ARENA, bytes(0x400000)); mu.mem_write(STK, bytes(0x10000))  # fresh memory: unwritten bytes are zero
    mu.mem_write(WORLD, bytes(0x400)); mu.mem_write(0x2115b8, struct.pack('<I', WORLD))
    sp = STK + 0x8000
    for v in (w, SENT): sp -= 4; mu.mem_write(sp, struct.pack('<I', v))
    mu.reg_write(UC_X86_REG_ESP, sp)
    mu.emu_start(0xa0da4, SENT, count=50_000_000)
    out.write('world %d fatal=%d records=%d\n' % (w, S['fatal'], len(S['list'])))
    for l in S['log']: out.write(' ' + l + '\n')
    for p in S['list']:
        # find allocation size
        n = [sz for a, sz in S['sizes'] if a == p][0]
        out.write(' rec %s\n' % bytes(mu.mem_read(p, n)).hex())
    wb = bytes(mu.mem_read(WORLD, 0x400))
    out.write(' sl %s\n' % (hashlib.md5(bytes(mu.mem_read(*[S['bufs']['sl%03d.scr' % w][0], S['bufs']['sl%03d.scr' % w][1]]))).hexdigest() if 'sl%03d.scr' % w in S['bufs'] else '-'))
    out.write(' advicesize %d\n' % struct.unpack('<I', wb[0xe0:0xe4])[0])
out.close()
