import json,sys
import pemu
from pemu import parse,PARSERS
res={}
for t,(addr,n) in PARSERS.items():
    if t==0x1101: continue
    base=parse(t,bytes(n))
    if base is None: print('%x: FATAL on zero input'%t); continue
    ops=[];sp=[]
    for i in range(n):
        r=[]
        for v in (0x5A,0x80,0xFF):
            b=bytearray(n); b[i]=v; o=parse(t,b)
            r.append(tuple(j for j in range(len(o)) if o[j]!=base[j]) if o else None)
        a,b_,c=r
        if a==b_==c==():continue
        if a and len(a)==1 and a==b_==c: ops.append(['copy',i,a[0],1]); continue
        m=a[0] if a else -1
        if a==(m,) and b_==c==(m,m+1,m+2,m+3): ops.append(['sext8',i,m]); continue
        if a==(m,) and b_==c==(m,m+1,m+2) and ops and ops[-1]==['copy',i-1,m-1,1]: ops[-1]=['sext16',i-1,m-1]; continue
        if a==b_==(m,) and c==(m,m+1,m+2,m+3): ops.append(['ff8',i,m]); continue
        sp.append((hex(i),r))
    merged=[]
    for o in ops:
        if o[0]=='copy' and merged and merged[-1][0]=='copy' and merged[-1][1]+merged[-1][3]==o[1] and merged[-1][2]+merged[-1][3]==o[2]: merged[-1][3]+=1
        else: merged.append(o)
    res[t]={'size':len(base),'base':[(i,base[i]) for i in range(len(base)) if base[i]],'ops':merged}
    print('%x size %d ops %d base %s specials %s'%(t,len(base),len(merged),res[t]['base'],[(a,[[hex(x) for x in (q or [])] for q in r]) for a,r in sp]))
json.dump({hex(k):v for k,v in res.items()},open('/tmp/t/ops.json','w'))
