#!/bin/bash
# armcc.sh <in.c> <out.o> [flags]: NDK clang for ARM11, no float unit needed; the object is made readable for the old Symbian linker
set -e; C=~/Android/Sdk/ndk/28.2.13676358/toolchains/llvm/prebuilt/linux-x86_64/bin; D=$(dirname "$(readlink -f "$0")")/..; R=$D/../ctr-src/ctr-native; I=$1; O=$2; shift 2
$C/clang --target=armv6-none-eabi -mcpu=arm1136jf-s -marm -mfloat-abi=soft -mno-unaligned-access -ffreestanding -fsigned-char -fno-strict-aliasing -fwrapv -fomit-frame-pointer -fno-vectorize -fno-slp-vectorize -fno-unwind-tables -fno-asynchronous-unwind-tables -fno-exceptions -fno-addrsig -fno-ident -std=gnu17 -DCTR_NATIVE -DCTR_PHONE $DEFS -w ${OPT:--O2} -isystem $D/src/libc -I$D/src/compat -I$D/src -I$R -I$R/include -MMD -MF ${O%.o}.d "$@" -c "$I" -o "$O.tmp"
$C/llvm-objcopy -R .ARM.exidx -R .rel.ARM.exidx -R .ARM.attributes -R .note.GNU-stack -R .comment "$O.tmp" "$O"; rm "$O.tmp"
python3 -I - "$O" <<'P'
import sys,struct
f=sys.argv[1]; d=bytearray(open(f,'rb').read()); struct.pack_into('<I',d,36,0x04000000)
so,=struct.unpack_from('<I',d,32); n,=struct.unpack_from('<H',d,48)
for i in range(n):
    s=list(struct.unpack_from('<10I',d,so+40*i))
    if s[1]==9:
        s[2]&=~0x40; struct.pack_into('<10I',d,so+40*i,*s)
        for o in range(s[4],s[4]+s[5],8):
            a,r=struct.unpack_from('<2I',d,o); t=r&255
            if t in(28,29): struct.pack_into('<I',d,o+4,r&~255|1)
            elif t!=2: raise SystemExit('relocation %d'%t)
open(f,'wb').write(d)
P
