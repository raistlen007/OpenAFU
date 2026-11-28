import struct,os,glob
G=os.path.expanduser('~/mnt/OpenAFU/Extracted/Game')
REP={0x1107,0x1108,0x1109,0x1114,0x1116}
def u16(d,p): return struct.unpack_from('<H',d,p)[0]
def i16(d,p): return struct.unpack_from('<h',d,p)[0]
def rec(d,p,out):
    t=u16(d,p); p+=2
    if t in REP:
        while True:
            l=i16(d,p); out.append((t,d[p+2:p+2+l])); p+=2+l
            n=u16(d,p); p+=2
            if n==0x1125: return p
    l=i16(d,p); out.append((t,d[p+2:p+2+l])); p+=2+l
    if t==0x1118:
        while u16(d,p)!=0x1125: p=rec(d,p+2,out)
        p+=2
    return p
def records(d):
    out=[]; l=i16(d,2); out.append((0x1100,d[4:4+l])); p=4+l
    while p<len(d):
        t=u16(d,p); p+=2
        if t==0x1101:
            while True:
                l=i16(d,p); out.append((t,d[p+2:p+2+l])); p+=2+l
                if u16(d,p)==0x1140: l=i16(d,p+2); out.append((0x1140,d[p+4:p+4+l])); p+=4+l
                if u16(d,p)==0x1125: p+=2; break
                p+=2
        else:
            n=d[p]; p+=1
            for _ in range(n):
                l=i16(d,p+2); out.append((0x1124,d[p+4:p+4+l])); p+=4+l
                while u16(d,p)!=0x1123: p=rec(d,p,out)
                p+=2
    return out
def all_records():
    for f in sorted(glob.glob(G+'/o_*.bst')):
        for i,(t,b) in enumerate(records(open(f,'rb').read())): yield os.path.basename(f),i,t,b
