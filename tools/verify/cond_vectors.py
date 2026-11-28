# Differential test vectors for condition evaluation: runs the ORIGINAL routine (0xa5939) on random synthetic
# scenarios in an emulator and records inputs + outputs. Output contains no game data.
import struct,random,sys
from unicorn import *
from unicorn.x86_const import *
code=open('/tmp/code.bin','rb').read()[8:]
mu=Uc(UC_ARCH_X86,UC_MODE_32)
mu.mem_map(0,0x1000)                      # low memory: zero (null-pointer reads)
mu.mem_map(0x10000,0xe0000); mu.mem_write(0x10000,code)
mu.mem_map(0xf0000,0x190000)
OBJ=0x400000; MISC=0x500000; STK=0x600000; SENT=0x700000
for a,s in ((OBJ,0x10000),(MISC,0x10000),(STK,0x10000),(SENT,0x1000)): mu.mem_map(a,s)
WORLD=MISC; CTX=MISC+0x200; COND=MISC+0x300; LIST=MISC+0x1000; PH=MISC+0x2000
S={}
def arg(n): return struct.unpack('<I',mu.mem_read(mu.reg_read(UC_X86_REG_ESP)+4+4*n,4))[0]
def ret(v):
    sp=mu.reg_read(UC_X86_REG_ESP); ra=struct.unpack('<I',mu.mem_read(sp,4))[0]
    mu.reg_write(UC_X86_REG_ESP,sp+4); mu.reg_write(UC_X86_REG_EAX,v&0xffffffff); mu.reg_write(UC_X86_REG_EIP,ra)
def hook(u,addr,size,ud):
    if addr in (0xa908e,0xa9023):
        i=struct.unpack('<i',struct.pack('<I',arg(0)))[0]; ret(S['addr'].get(i,0))
    elif addr==0xa78a5: ret(S['listhead'])
    elif addr==0x2b80e: ret(1 if arg(1) in S['away'] else 0)
    elif addr==0x281dd: S['rargs'].append(arg(0)); ret(S['rvals'][len(S['rargs'])-1] if len(S['rargs'])<=len(S['rvals']) else 0)
    elif addr==0xb0b03: mu.mem_write(arg(0),(b'%04x'%arg(2))+b'\0'); ret(0)
    elif addr==0xaa8fa: ret(0)
    elif addr==0xa92ee: S['walk']=(arg(2),arg(4),arg(5)); ret(0)
    elif addr==0x21f54: ret(MISC+0x3000)
    elif addr==0x225b8: ret(0)
    elif addr==0x22350: S['tri']=1; ret(0)
    elif addr==0x124dc: ret(0)
    else: ret(0)   # MonoPrint, list free
for a in (0xa908e,0xa9023,0xa78a5,0x2b80e,0x281dd,0xaa8fa,0xa92ee,0x21f54,0x225b8,0x22350,0x124dc,0x27eac,0x2b5fd,0xb0b03): mu.hook_add(UC_HOOK_CODE,hook,begin=a,end=a)
rnd=random.Random(1701)
IDS=[1,2,5,0x20,0x7001,0x100,0x21]
def pick(*opts): return rnd.choice(opts)
def i32(v): return struct.pack('<i',v)
out=open(sys.argv[1],'w'); N=int(sys.argv[2])
out.write('# condition evaluation vectors from the original routine; see tools/verify/cond_vectors.py\n')
for case in range(N):
    ids=rnd.sample(IDS,rnd.randint(2,5)); objs=[]; S.clear(); S.update(addr={},away=set(),rargs=[],rvals=[rnd.randint(0,2) for _ in range(4)])
    mu.mem_write(MISC,bytes(0x4000)); mu.mem_write(OBJ,bytes(0x2000))
    for k,i in enumerate(ids):
        m=bytearray(0x108); m[0:4]=i32(i); m[4]=pick(0,0x20,0x20,0x20,0x20,0x60,0x60,0x40); m[8]=pick(0,1,2)
        for off in (0x10,0x14,0x1c,0x20,0x24): m[off:off+4]=i32(pick(0,1,2))
        m[0x30]=pick(0,1,2); m[0xd0:0xd2]=struct.pack('<H',rnd.choice([0,0x1111,0x2345,0xffff,0x9a00,rnd.randint(0,0xffff)]))
        stun=0
        if i<0x10 and rnd.random()<0.3:
            m[0x44:0x48]=struct.pack('<I',PH+k*16); stun=pick(0,1); mu.mem_write(PH+k*16+7,bytes([5])); mu.mem_write(PH+k*16+9,bytes([9 if stun else 2]))
        a=OBJ+k*0x200; S['addr'][i]=a
        aw=rnd.random()<0.5
        if aw: S['away'].add(a)
        objs.append([i,m,stun,int(aw),a])
    selfk=rnd.randrange(len(ids)); screen=pick(0,1,2); cur=rnd.randrange(len(ids))
    lst=[o for o in objs if rnd.random()<0.5]
    S['listhead']=LIST if lst else 0
    for n,o in enumerate(lst): mu.mem_write(LIST+n*12,struct.pack('<III',o[4],0,LIST+(n+1)*12 if n+1<len(lst) else 0))
    anyid=lambda: pick(*ids,*ids,0x99)
    c=bytearray(0xd0)
    c[0x18:0x1c]=i32(pick(-1,-1,-1,-1,-1,-1,-1,-2,anyid())); c[0x1c:0x20]=i32(pick(-1,-1,-1,0x10,anyid()))
    for s in range(4):
        b=0x20+s*0x24
        c[b:b+4]=i32(pick(-1,-1,anyid(),anyid(),0x10))
        for off in (4,8,0x10,0x14,0x18): c[b+off:b+off+4]=i32(pick(-1,-1,-1,0,1,2))
        c[b+0x1c]=pick(0xff,0xff,0xff,0xfe,0,1,2); c[b+0x1d]=pick(0xff,0xff,0xff,0,1); c[b+0x20:b+0x24]=i32(pick(-1,-1,-1,-1,-1,0,1,2))
    for off in (0xb0,0xb4,0xb8,0xbc,0xc0): c[off:off+4]=i32(pick(-1,-1,-1,0,1,2))
    if rnd.random()<0.7: c[0xb0:0xb4]=i32(-1)
    c[0xc8:0xca]=struct.pack('<h',pick(-1,-1,-1,-1,-1,-1,-1,-1,0,1,2,3)); c[0xca:0xcc]=struct.pack('<h',pick(-1,-1,-1,-1,-1,0x1111,0x2345,0x0f0f,-2,rnd.randint(0,0x7fff)))
    c[0xcc:0xce]=struct.pack('<h',pick(-1,0,1,2)); c[0xce]=pick(0xff,0xff,0xff,0xff,0xff,0,1,2); c[0xcf]=0
    other=pick(-1,-1,anyid(),0x7001 if 0x7001 in ids else -1); who=pick(*ids,*ids,*ids,0x99,-1)
    for o in objs: mu.mem_write(o[4],bytes(o[1]))
    mu.mem_write(COND,bytes(c)); mu.mem_write(CTX,struct.pack('<IIii',0,objs[selfk][4],other,who))
    mu.mem_write(WORLD+0x10,struct.pack('<I',objs[cur][4])); mu.mem_write(WORLD+0x20,i32(screen)); mu.mem_write(0x2115b8,struct.pack('<I',WORLD)); mu.mem_write(0x20fd8c,bytes(4))
    sp=STK+0x8000
    for v in (COND,CTX,SENT): sp-=4; mu.mem_write(sp,struct.pack('<I',v))
    mu.reg_write(UC_X86_REG_ESP,sp); mu.emu_start(0xa5939,SENT,count=5_000_000)
    r=mu.reg_read(UC_X86_REG_EAX); c2=bytes(mu.mem_read(COND,0xd0)); f104=mu.mem_read(objs[selfk][4]+0x104,1)[0]
    w=S.get('walk'); 
    out.write(' '.join(['screen=%d'%screen,'cur=%d'%cur,'self=%d'%selfk,'other=%d'%other,'who=%d'%who,'cond='+bytes(c).hex(),
        'objs='+','.join(':'.join(map(str,[o[0],o[1][4],o[1][8]]+[struct.unpack_from('<i',o[1],f)[0] for f in (0x10,0x14,0x1c,0x20,0x24)]+[o[1][0x30],struct.unpack_from('<H',o[1],0xd0)[0],int(any(o[1][0x44:0x48])),o[2],o[3]])) for o in objs),'list='+','.join(str(objs.index(o)) for o in lst)+';',
        'rvals='+','.join(map(str,S['rvals'])),'=>','ret=%x'%r,'tail='+c2[0xcc:0xd0].hex(),'same=%d'%(c2[:0xcc]==bytes(c[:0xcc])),'f104=%x'%f104,
        'walk='+('%d,%d,%d'%tuple(struct.unpack('<iii',struct.pack('<III',*w))) if w else 'none'),'tri=%d'%S.get('tri',0),'rargs='+','.join(map(str,S['rargs']))+';'])+'\n')
out.close()
