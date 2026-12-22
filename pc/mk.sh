#!/bin/bash
# builds the test program as a static 32 bit Linux program with the NDK's compiler; only changed units, in parallel
cd "$(dirname "$(readlink -f "$0")")/.."; R=../ctr-src/ctr-native; B=~/Android/Sdk/ndk/28.2.13676358/toolchains/llvm/prebuilt/linux-x86_64/bin; O=build/obj_${OUT:-ctrpc}; mkdir -p $O
CC="$B/i686-linux-android21-clang -std=gnu17 ${OPT:--O1 -g} -fno-strict-aliasing -fwrapv -DCTR_NATIVE $DEFS -Isrc/compat -Isrc -I$R -I$R/include -w -ferror-limit=40"
one() { o=$O/$(basename $1 .c).o; if [ ! -f $o ] || [ -n "$ALL" ] || [ $1 -nt $o ] || [ -n "$(sed 's/\\$//;s/^[^:]*://' ${o%.o}.d 2>/dev/null | tr ' ' '\n' | grep . | xargs -r -I{} find {} -newer $o 2>/dev/null | head -1)" ]; then $CC -MMD -c $1 -o $o || { rm -f $o; exit 1; }; fi; }
for f in src/u_*.c pc/main.c; do one $f & p="$p $!"; done; for i in $p; do wait $i || exit 1; done
$B/i686-linux-android21-clang -static ${LD} $O/*.o -o build/${OUT:-ctrpc}
