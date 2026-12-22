#!/usr/bin/env python3
# scr.py "<commands>" > script : u d l r x o s t start tap a key; "x*3"; "w200" wait; "h:x+l:300" hold keys 300 vblanks; "p:name" picture; start time with "@600"
import sys
K=dict(u=0x10,r=0x20,d=0x40,l=0x80,l2=0x100,r2=0x200,l1=0x400,r1=0x800,t=0x1000,o=0x2000,x=0x4000,s=0x8000,start=8,sel=1); T=0
for c in sys.argv[1].split():
    n=1
    if c[0]=='@': T=int(c[1:]); continue
    if c.startswith('p:'): print(T,'shot',c[2:]); T+=2; continue
    if c.startswith('h:'):
        _,k,d=c.split(':'); b=sum(K[i] for i in k.split('+')); print(T,f'{b:x} x'); T+=int(d); print(T,'0 x'); T+=2; continue
    if c[0]=='w' and c[1:].isdigit(): T+=int(c[1:]); continue
    if '*' in c: c,n=c.split('*'); n=int(n)
    for i in range(n): print(T,f'{K[c]:x} x'); print(T+5,'0 x'); T+=30
print(T,'end')
