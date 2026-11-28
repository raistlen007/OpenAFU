import json
o=json.load(open('ops.json'))
h=o['0x1100']; h['ops']=[x for x in h['ops'] if not (x[0]=='copy' and x[1]==6)]
h['ops']+= [['one_ffff',6,0x3e],['one_ffff',8,0x40],['str',0x28,0x48],['str',0x58,0x5c],['trim_name',0,0]]
c=o['0x1106']; c['ops'].append(['zero_ffff',0x71,0xca])
o['0x1107']['ops']+=[['str',0x29,0x38],['str',0x3d,0x4c]]
o['0x1118']['ops']+=[['str',0x13,0x18],['str',0x77,0x7c],['str',0x87,0x8c]]
o['0x1109']={'size':40,'base':[[0xb,2]],'ops':[['copy',2,0,4],['copy',6,8,3],['copy',0xa,0xc,1],['copy',0xf,0x14,12],['copy',0x1b,0x20,4],['map8',0x1f,0x24,{'2':2,'3':1,'4':4,'5':5,'6':0}]]}
json.dump(o,open('ops.json','w'))
