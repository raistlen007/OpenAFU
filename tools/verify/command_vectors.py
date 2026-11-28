# Differential vectors for the "command" result executor (original 0xa3ff5). usage: python command_vectors.py out.txt N
import struct, random, sys
from unicorn import *
from unicorn.x86_const import *
code = open('/tmp/code.bin', 'rb').read()[8:]
mu = Uc(UC_ARCH_X86, UC_MODE_32)
mu.mem_map(0, 0x1000); mu.mem_map(0x10000, 0xe0000); mu.mem_write(0x10000, code); mu.mem_map(0xf0000, 0x190000)
OBJ = 0x400000; MISC = 0x500000; STK = 0x600000; SENT = 0x700000
for a, s in ((OBJ, 0x10000), (MISC, 0x10000), (STK, 0x10000), (SENT, 0x1000)): mu.mem_map(a, s)
WORLD = MISC; CTX = MISC + 0x200; REC = MISC + 0x300
S = {}
def u(n): return struct.unpack('<I', mu.mem_read(mu.reg_read(UC_X86_REG_ESP) + 4 + 4 * n, 4))[0]
def s(n): return struct.unpack('<i', mu.mem_read(mu.reg_read(UC_X86_REG_ESP) + 4 + 4 * n, 4))[0]
def ret(v):
    sp = mu.reg_read(UC_X86_REG_ESP); ra = struct.unpack('<I', mu.mem_read(sp, 4))[0]
    mu.reg_write(UC_X86_REG_ESP, sp + 4); mu.reg_write(UC_X86_REG_EAX, v & 0xffffffff); mu.reg_write(UC_X86_REG_EIP, ra)
def hook(uc, addr, size, ud):
    r = 0
    if addr == 0xa908e: S['t'].append('find(%d)' % s(0)); r = S['addr'].get(s(0), 0)
    elif addr == 0xa92ee: S['t'].append('exec(%d,%d,%d,%d,%d,%d)' % (S['ids'].get(u(0), -999), s(1), s(2), s(3), s(4), s(5)))
    ret(r)
for a in (0xa908e, 0xa92ee, 0x27eac): mu.hook_add(UC_HOOK_CODE, hook, begin=a, end=a)
rnd = random.Random(31337)
def pick(*o): return rnd.choice(o)
out = open(sys.argv[1], 'w'); N = int(sys.argv[2])
out.write('# command executor vectors from the original routine; see tools/verify/command_vectors.py\n')
for case in range(N):
    S.clear(); S.update(addr={}, ids={}, t=[])
    ids = [1, 3, 0x20]
    for k, i in enumerate(ids): S['addr'][i] = OBJ + k * 0x200; S['ids'][OBJ + k * 0x200] = i
    R = bytearray(0x87); R[0xc] = pick(0, 1)
    R[0x14:0x18] = struct.pack('<i', pick(-1, 1, 3, 0x20, 0x99))
    R[0x18:0x1c] = struct.pack('<i', pick(0x10, 0x20, 0x20, 5, -1, 0x1234))
    R[0x1c:0x20] = struct.pack('<i', pick(-1, 0, 77, 100000))
    R[0x20:0x22] = struct.pack('<h', pick(-1, 0, 5, -300, 32000)); R[0x22:0x24] = struct.pack('<h', pick(-1, 0, 7, 4000))
    R[0x24] = pick(0, 1, 4, 5, 200, 255)
    w8 = pick(2, 3, -1); who = pick(1, 3, 0x20, 0x99, -1)
    mu.mem_write(WORLD, bytes(0x40)); mu.mem_write(WORLD + 8, struct.pack('<i', w8)); mu.mem_write(0x2115b8, struct.pack('<I', WORLD))
    mu.mem_write(REC, bytes(R)); mu.mem_write(CTX, struct.pack('<IIii', 0, OBJ, -1, who))
    sp = STK + 0x8000
    for v in (REC, CTX, SENT): sp -= 4; mu.mem_write(sp, struct.pack('<I', v))
    mu.reg_write(UC_X86_REG_ESP, sp); mu.emu_start(0xa3ff5, SENT, count=100000)
    out.write(' '.join(['w8=%d' % w8, 'who=%d' % who, 'rec=' + (','.join('%x:%02x' % (i, R[i]) for i in range(len(R)) if R[i]) or '-'),
                        '=>', 'ret=%x' % mu.reg_read(UC_X86_REG_EAX), 'trace=' + '|'.join(S['t']) + '|']) + '\n')
out.close()
