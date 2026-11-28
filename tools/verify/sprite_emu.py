# Dev tool: runs the ORIGINAL picture decoder (STTNG.OVL 0x333ad) under the Unicorn CPU emulator
# and writes sprites_pixels.tsv (the authoritative golden hashes). Needs: pip install unicorn;
# /tmp/mem.bin = bytes of the original code/tables dumped from your own copy of the game
# (DumpMem.java in Ghidra: 33000:700 103f88:100 104188:10). Never commit that dump.
# /tmp/o3/mine.tsv = output of a small dumper listing our decoder results. See docs/formats/sprites.md.
import struct, sys
from unicorn import *
from unicorn.x86_const import *
d=open('/tmp/mem.bin','rb').read(); i=0; R={}
while i<len(d):
    st,l=struct.unpack_from('<II',d,i);R[st]=d[i+8:i+8+l];i+=8+l
mu=Uc(UC_ARCH_X86,UC_MODE_32)
mu.mem_map(0x33000,0x1000);mu.mem_write(0x33000,R[0x33000][:0x1000]) if len(R[0x33000])>=0x1000 else mu.mem_write(0x33000,R[0x33000])
mu.mem_map(0x103000,0x3000);mu.mem_write(0x103f88,R[0x103f88]);mu.mem_write(0x104188,R[0x104188])
SRC=0x400000;DST=0xA00000;STK=0xC00000;SENT=0xD00000
mu.mem_map(SRC,0x300000);mu.mem_map(DST,0x200000);mu.mem_map(STK,0x10000);mu.mem_map(SENT,0x1000)
mu.mem_write(SENT,b'\xf4')
def run(file,boff,fill):
    w,h=struct.unpack_from('<II',file,boff+8)
    mu.mem_write(DST,bytes([fill])*(4+w*h+16))
    sp=STK+0x8000
    for a in reversed([SENT,w,h,SRC+boff+16,DST]):
        sp-=4;mu.mem_write(sp,struct.pack('<I',a))
    mu.reg_write(UC_X86_REG_ESP,sp)
    try: mu.emu_start(0x333ad,SENT,count=5_000_000)
    except UcError as e: return None
    return bytes(mu.mem_read(DST+4,w*h))
import collections
want=collections.defaultdict(list)
for l in open('/tmp/o3/mine.tsv'):
    f,off,w,h,enc,hexs=l.rstrip('\n').split('\t'); want[f].append((int(off),int(w),int(h),int(enc),hexs))
G='/home/'+'x'
import os
game=sys.argv[1]
tot=bad=fail=0;ex=[];man=open('/tmp/o3/sprites_pixels.tsv','w')
for f in sorted(want):
    data=open(os.path.join(game,f),'rb').read(); mu.mem_write(SRC,data)
    # block offset: mine.tsv offset is block offset
    for off,w,h,enc,hexs in want[f]:
        a=run(data,off,0x00);b=run(data,off,0xFF)
        tot+=1
        if a is None or b is None: fail+=1; continue
        blank=enc&0xFF
        out=bytes(x if x==y else blank for x,y in zip(a,b))
        import hashlib;man.write(f'{f}\t{off}\t{w}x{h}\t{hashlib.sha256(out).hexdigest()}\n')
        if out.hex()!=hexs:
            bad+=1
            if len(ex)<8: ex.append((f,off,w,h,enc,sum(1 for p,q in zip(out.hex()[::2],hexs[::2]) if p!=q)))
print(tot,'pictures; emulation failures',fail,'; differ from my decoder',bad);print(*ex,sep='\n')

man.close()
