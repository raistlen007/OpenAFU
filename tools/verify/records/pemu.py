# Emulate original record parsers (STTNG.OVL) on record bodies. Oracle + field-mapping probe.
import struct,os
from unicorn import *
from unicorn.x86_const import *
code=open('/tmp/code.bin','rb').read()[8:]
PARSERS={0x1100:(0xa0328,296),0x1101:(0x9ef55,165),0x1106:(0x9f02e,218),0x1107:(0x9f315,261),0x1108:(0x9f582,135),0x1109:(0x9f6da,132),
 0x1110:(0x9f8a1,144),0x1111:(0x9fa69,379),0x1113:(0x9fc1c,123),0x1114:(0x9fd23,124),0x1115:(0x9fe2c,159),0x1116:(0x9ff0d,120),0x1117:(0x9ffea,124),0x1118:(0xa00e3,267)}
mu=Uc(UC_ARCH_X86,UC_MODE_32)
mu.mem_map(0x10000,0xe0000); mu.mem_write(0x10000,code)
mu.mem_map(0xf0000,0x190000)           # data object, zero filled (globals read as 0)
ARENA=0x400000; BODY=0x500000; STK=0x600000; SENT=0x700000
for a,s in ((ARENA,0x10000),(BODY,0x10000),(STK,0x10000),(SENT,0x1000)): mu.mem_map(a,s)
state={}
def ret(val):
    sp=mu.reg_read(UC_X86_REG_ESP); ra=struct.unpack('<I',mu.mem_read(sp,4))[0]
    mu.reg_write(UC_X86_REG_ESP,sp+4); mu.reg_write(UC_X86_REG_EAX,val); mu.reg_write(UC_X86_REG_EIP,ra)
def hook(u,addr,size,ud):
    if addr==0x276ec:
        sp=mu.reg_read(UC_X86_REG_ESP); n=struct.unpack('<I',mu.mem_read(sp+4,4))[0]
        state['size']=n; mu.mem_write(ARENA,bytes(n+64)); ret(ARENA)
    elif addr==0x27eac: ret(0)
    elif addr==0x1422c: state['fatal']=True; u.emu_stop()
for a in (0x276ec,0x27eac,0x1422c): mu.hook_add(UC_HOOK_CODE,hook,begin=a,end=a)
def parse(t,body):
    addr,_=PARSERS[t]; state.clear()
    mu.mem_write(BODY,bytes(body)+bytes(64))
    sp=STK+0x8000
    for v in (BODY,SENT): sp-=4; mu.mem_write(sp,struct.pack('<I',v))
    mu.reg_write(UC_X86_REG_ESP,sp)
    mu.emu_start(addr,SENT,count=2_000_000)
    if state.get('fatal'): return None
    return bytes(mu.mem_read(ARENA,state['size']))
if __name__=='__main__':
    for t,(addr,n) in PARSERS.items():
        if t in (0x1100,0x1101): continue
        base=parse(t,bytes(n)); print('== %x parser %x body %d -> struct %d ; nonzero-at-zero-input: %s'%(t,addr,n,len(base),[ (hex(i),base[i]) for i in range(len(base)) if base[i]][:12]))
        out=[]
        for i in range(n):
            b=bytearray(n); b[i]=0x5A; r=parse(t,b)
            ch=[j for j in range(len(r)) if r[j]!=base[j]]
            b[i]=0x80; r2=parse(t,b); ch2=[j for j in range(len(r2)) if r2[j]!=base[j]]
            out.append((i,tuple(ch),tuple(ch2)))
        # compress: runs where mem = file + const and single byte
        i=0
        while i<n:
            f,ch,ch2=out[i]
            if len(ch)==1 and ch==ch2:
                d=ch[0]-f; j=i
                while j+1<n and out[j+1][1]==(out[j+1][0]+d,) and out[j+1][2]==out[j+1][1]: j+=1
                print('  f%x..%x -> m%x..%x'%(f,out[j][0],f+d,out[j][0]+d)); i=j+1
            else:
                if ch or ch2: print('  f%x -> %s | hi-bit: %s'%(f,[hex(x) for x in ch],[hex(x) for x in ch2]))
                i+=1
