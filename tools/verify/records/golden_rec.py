import pickle,hashlib,collections
from recs import all_records
from pemu import parse,PARSERS
out={};fat=collections.Counter();n=0
for f,i,t,b in all_records():
    if t not in PARSERS or t==0x1101: continue
    try: m=parse(t,b)
    except Exception as e: m=None
    if m is None: fat[t]+=1
    out[(f,i)]=(t,bytes(b),m); n+=1
pickle.dump(out,open('/tmp/t/emu_recs.pkl','wb'))
print(n,'records emulated; fatal/failed:',{hex(k):v for k,v in fat.items()})
