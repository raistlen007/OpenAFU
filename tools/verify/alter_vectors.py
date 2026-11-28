# Differential vectors for the "alter" result executor: runs the ORIGINAL routine (0xa28e6) on random synthetic
# scenarios in an emulator; records inputs, the trace of calls it makes, and resulting object bytes. No game data.
import struct,random,sys
from unicorn import *
from unicorn.x86_const import *
code=open('/tmp/code.bin','rb').read()[8:]
mu=Uc(UC_ARCH_X86,UC_MODE_32)
mu.mem_map(0,0x1000); mu.mem_map(0x10000,0xe0000); mu.mem_write(0x10000,code); mu.mem_map(0xf0000,0x190000)
OBJ=0x400000; MISC=0x500000; STK=0x600000; SENT=0x700000
for a,s in ((OBJ,0x10000),(MISC,0x10000),(STK,0x10000),(SENT,0x1000)): mu.mem_map(a,s)
WORLD=MISC; CTX=MISC+0x200; ALT=MISC+0x300; NODES=MISC+0x1000; CONDS=MISC+0x2000; ALLOC=MISC+0x3000
S={}
def u(n): return struct.unpack('<I',mu.mem_read(mu.reg_read(UC_X86_REG_ESP)+4+4*n,4))[0]
def s(n): return struct.unpack('<i',mu.mem_read(mu.reg_read(UC_X86_REG_ESP)+4+4*n,4))[0]
def ret(v):
    sp=mu.reg_read(UC_X86_REG_ESP); ra=struct.unpack('<I',mu.mem_read(sp,4))[0]
    mu.reg_write(UC_X86_REG_ESP,sp+4); mu.reg_write(UC_X86_REG_EAX,v&0xffffffff); mu.reg_write(UC_X86_REG_EIP,ra)
def oid(addr): return S['ids'].get(addr,-999)
def T(x): S['trace'].append(x)
def cstr(a):
    b=bytes(mu.mem_read(a,80)); return b[:b.index(0)].hex()
def hook(uc,addr,size,ud):
    r=0
    if addr==0xa908e: T('find(%d)'%s(0)); r=S['addr'].get(s(0),0)
    elif addr==0x3fa61: T('f3fa61(%d,%d,%d)'%(u(0)&0xff,s(1),s(2))); mu.mem_write(u(3),struct.pack('<i',0x55)); mu.mem_write(u(4),struct.pack('<h',7))
    elif addr==0x24749: T('f24749(%d,%d)'%(s(0),s(1)))
    elif addr==0x2421e: T('move(%d,%d,%d)'%(s(0),s(1),s(2)))
    elif addr==0x124b8: T('f124b8(%d,%d)'%(s(0),s(1)))
    elif addr==0x4f7ec: T('settime(%d)'%s(0))
    elif addr==0x279a8: r=ALLOC
    elif addr==0x2b4c5:
        if u(0)==0x111: T('travel(%s)'%','.join(str(x) for x in struct.unpack('<9i',mu.mem_read(u(1),36)))); r=0x111
        else: T('tadd(%d)'%oid(u(1))); r=0x222
    elif addr==0x2b80e: T('tcontains(%d)'%oid(u(1))); r=S['tc'].pop(0) if S['tc'] else 0
    elif addr==0x2b76f: T('tremove(%d)'%oid(u(1))); r=0x222
    elif addr==0xa5193: T('get(%d)'%oid(u(0)))
    elif addr==0xa5235: T('drop(%d)'%oid(u(0)))
    elif addr==0xa5546: T('activate(%d)'%oid(u(0)))
    elif addr==0xa557d: T('deactivate(%d)'%oid(u(0)))
    elif addr==0xa92ee: T('exec(%d,%d,%d,%d,%d,%d)'%(oid(u(0)),s(1),s(2),s(3),s(4),s(5)))
    elif addr==0xa56c2: T('f56c2(%d)'%oid(u(0)))
    elif addr==0xa56a3: T('f56a3()')
    elif addr==0xa570c: T('f570c(%d)'%oid(u(0)))
    elif addr==0xa57ad: T('f57ad(%d)'%oid(u(0)))
    elif addr==0x5fcf2: T('f5fcf2()')
    elif addr==0x24090: T('f24090(%d)'%s(0))
    elif addr==0x20d30: T('f20d30(%d)'%s(0))
    elif addr==0x24492: T('f24492(%d,%d)'%(s(0),s(1)))
    elif addr==0x1be4d: T('pump()')
    elif addr==0x142c8: r=4
    elif addr==0x275d0: r=0
    elif addr==0xafd5f: T('talk(%d,%d,%d,%s,%d,%d,%d)'%(s(0),oid(u(1)),s(2),cstr(u(3)),s(4),s(5),s(6)))
    elif addr==0xaaf8e: T('faaf8e(%d,%d)'%(s(0),oid(u(1))))
    elif addr==0xabe6a: T('fabe6a(%d)'%oid(u(0)))
    ret(r)
for a in (0xa908e,0x3fa61,0x24749,0x2421e,0x124b8,0x4f7ec,0x279a8,0x2b4c5,0x2b80e,0x2b76f,0xa5193,0xa5235,0xa5546,0xa557d,0xa92ee,0xa56c2,0xa56a3,0xa570c,0xa57ad,0x5fcf2,0x24090,0x20d30,0x24492,0x1be4d,0x2769f,0x142c8,0x275d0,0xafd5f,0xaaf8e,0xabe6a,0x27eac):
    mu.hook_add(UC_HOOK_CODE,hook,begin=a,end=a)
rnd=random.Random(4747)
def pick(*o): return rnd.choice(o)
def sparse(b): return ','.join('%x:%02x'%(i,b[i]) for i in range(len(b)) if b[i]) or '-'
def name(): return pick(b'',b'',b'Rock',b'1@hello',b'1Hi there',b'Door - open -',b'Thing  - x -'+b' '*83+b'-',b'A',b'1')
out=open(sys.argv[1],'w'); N=int(sys.argv[2])
out.write('# alter executor vectors from the original routine; see tools/verify/alter_vectors.py\n')
for case in range(N):
    ids=rnd.sample([1,3,0x20,0x21,0x5f0100,0x30a01],3); S.clear(); S.update(addr={},ids={},trace=[]); S['tc']=[pick(0,1) for _ in range(2)]; S['tc0']=list(S['tc'])
    mu.mem_write(MISC,bytes(0x4000)); mu.mem_write(OBJ,bytes(0x1000)); objs=[]
    for k,i in enumerate(ids):
        m=bytearray(0x108); m[0:4]=struct.pack('<i',i); m[4]=pick(0,0x20,0x20,0x60); m[8]=pick(0,1)
        for off in (0x10,0x14,0x18,0x1c,0x20,0x24,0x34,0x38): m[off:off+4]=struct.pack('<i',pick(0,1,2,300))
        m[0x30]=pick(0,1,2); m[0x3c:0x42]=bytes(rnd.randrange(256) for _ in range(6)); m[0xd2:0xd4]=struct.pack('<h',pick(0,3,-1))
        if rnd.random()<0.7: m[0xe8:0xec]=struct.pack('<I',0x9000+k); m[0xec:0xf0]=struct.pack('<i',pick(1,1,1,0,2))
        nm=pick(b'',b'Old name'); m[0x5c:0x5c+len(nm)]=nm
        a=OBJ+k*0x200; S['addr'][i]=a; S['ids'][a]=i; objs.append([i,m,a])
    A=bytearray(0xc4)
    def P(off,fmt,v): A[off:off+struct.calcsize(fmt)]=struct.pack(fmt,v)
    A[0xc]=pick(0,0,0,1)
    P(0x14,'<i',pick(-1,0x10,0x99,*ids,*ids,*ids,*ids))
    P(0x18,'<H',pick(0,0,0,rnd.randrange(0x200),1<<rnd.randrange(9)))
    P(0x1a,'<h',pick(-1,-1,0,5,7)); P(0x1c,'<h',pick(-1,-1,-1,3,-2,29500,30004,31005,31000,28999,30999))
    A[0x1e]=pick(0xff,0xff,0,1,2); A[0x1f]=pick(0,0,0,1)
    for off in (0x20,0x24,0x28,0x2c,0x30,0x34): P(off,'<i',pick(-1,-1,0,4,9))
    if rnd.random()<0.5: P(0x2c,'<i',-1)
    n1=pick(b'',b'',b'abc',b'desc text'); A[0x38:0x38+len(n1)]=n1
    n2=name(); A[0x4c:0x4c+len(n2)]=n2
    li=pick(0,1,2,3); A[0xb0]=li; A[0xb1]=pick(0,1,0xff); A[0xb2]=pick(0,5,0xfe); P(0xb4,'<h',pick(-1,-1,0,2))
    P(0xb8,'<i',pick(-1,-1,6,7)); P(0xbc,'<i',pick(0,8)); P(0xc0,'<H',pick(0,0x1234)); A[0xc2]=pick(0xff,0xff,1,2); A[0xc3]=pick(0xff,0xff,3)
    selfk=rnd.randrange(3); who=pick(*ids,0x99,-1); cur=rnd.randrange(3)
    # entries on list `li` of every object: 0..2 entries with conditions
    ents=[]
    for k,o in enumerate(objs):
        n=rnd.randint(0,2); e=[]
        for j in range(n):
            ca=CONDS+(k*2+j)*0x100; ea=NODES+0x400+(k*2+j)*0x20; na=NODES+(k*2+j)*0x10; order=pick(0,0,1,-1)
            mu.mem_write(ea,struct.pack('<IIIi',ca,0,0,order)); mu.mem_write(na,struct.pack('<III',ea,0,NODES+(k*2+j+1)*0x10 if j+1<n else 0)); e.append([order,ca])
        if n: o[1][0xd8+4*li:0xdc+4*li]=struct.pack('<I',NODES+(k*2)*0x10)
        ents.append(e)
    for o in objs: mu.mem_write(o[2],bytes(o[1]))
    flag0=pick(0,0,1); screen=pick(0,1,2); w8=pick(2,3)
    mu.mem_write(WORLD,bytes([flag0])); mu.mem_write(WORLD+8,struct.pack('<i',w8)); mu.mem_write(WORLD+0x10,struct.pack('<I',objs[cur][2])); mu.mem_write(WORLD+0x20,struct.pack('<i',screen)); mu.mem_write(WORLD+0xa8,struct.pack('<I',0x222))
    mu.mem_write(0x2115b8,struct.pack('<I',WORLD)); mu.mem_write(0x2115cc,struct.pack('<I',0x111)); mu.mem_write(0x159554,struct.pack('<I',1000)); mu.mem_write(0x210350,bytes(8))
    mu.mem_write(ALT,bytes(A)); mu.mem_write(CTX,struct.pack('<IIii',0,objs[selfk][2],-1,who))
    sp=STK+0x8000
    for v in (ALT,CTX,SENT): sp-=4; mu.mem_write(sp,struct.pack('<I',v))
    mu.reg_write(UC_X86_REG_ESP,sp); mu.emu_start(0xa28e6,SENT,count=5_000_000)
    r=mu.reg_read(UC_X86_REG_EAX)
    after=[]
    for k,o in enumerate(objs):
        b=bytearray(mu.mem_read(o[2],0x108)); b0=bytearray(o[1])
        b[0xd8:0xe8]=bytes(16); b0[0xd8:0xe8]=bytes(16)
        after.append(','.join('%x:%02x'%(i,b[i]) for i in range(0x108) if b[i]!=b0[i]) or '-')
        o.append(b0)
    conds=';'.join(','.join('%d:%d:%d'%(e[0],struct.unpack('<h',mu.mem_read(e[1]+0xcc,2))[0],mu.mem_read(e[1]+0xce,1)[0]) for e in es) or '-' for es in ents)
    g=struct.unpack('<ii',mu.mem_read(0x210350,8))
    out.write(' '.join(['flag0=%d'%flag0,'screen=%d'%screen,'w8=%d'%w8,'cur=%d'%cur,'self=%d'%selfk,'who=%d'%who,'tc=%d,%d'%tuple(S['tc0']),'alter='+sparse(A),
       'objs='+';'.join(sparse(o[3]) for o in objs),'li=%d'%li,'=>','ret=%x'%r,'after='+';'.join(after),'conds='+conds,'g=%d,%d'%g,'trace='+'|'.join(S['trace'])+'|'])+'\n')
out.close()
