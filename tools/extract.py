#!/usr/bin/env python3
# extract.py <disc.bin> <out dir> : files of the CTR disc in the layout the port reads.
# Form 1 files -> 2048 byte sectors; XA / STR files -> raw 2352 byte sectors are cut to 2336 (sub-header + data).
import sys,os,struct
f=open(sys.argv[1],'rb'); out=sys.argv[2]
def sec(n,raw=0):
    f.seek(n*2352); d=f.read(2352); return d if raw else d[24:24+2048]
def walk(lba,size,path):
    data=b''.join(sec(lba+i) for i in range((size+2047)//2048)); o=0
    while o<len(data):
        n=data[o]
        if n==0: o=(o//2048+1)*2048; continue
        r=data[o:o+n]; o+=n; l,=struct.unpack_from('<I',r,2); s,=struct.unpack_from('<I',r,10); fl=r[25]; name=r[33:33+r[32]]
        if name in(b'\0',b'\1'): continue
        name=name.decode().split(';')[0]
        if fl&2: yield from walk(l,s,path+[name])
        else: yield '/'.join(path+[name]),l,s
p=sec(16); assert p[1:6]==b'CD001'
l,=struct.unpack_from('<I',p,156+2); s,=struct.unpack_from('<I',p,156+10)
for n,l,s in walk(l,s,[]):
    form2=any(sec(l+i,1)[18]&0x20 for i in range(min(40,(s+2047)//2048)))
    print(f'{n:36s} lba {l:7d} size {s:10d} {"form2" if form2 else ""}')
    if out=='-': continue
    if n.startswith('SPYRO') or n in('LAST.BIN','SCUS_944.26','SYSTEM.CNF'): continue
    os.makedirs(os.path.dirname(os.path.join(out,n)) or '.',exist_ok=True)
    with open(os.path.join(out,n),'wb') as g:
        if form2:
            for i in range((s+2047)//2048): f.seek((l+i)*2352); g.write(f.read(2352))
        else:
            left=s
            for i in range((s+2047)//2048): g.write(sec(l+i)[:min(2048,left)]); left-=2048
