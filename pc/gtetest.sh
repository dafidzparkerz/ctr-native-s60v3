#!/bin/bash
# compares the fast GTE functions with the originals: x86 build and the phone's ARM build
cd "$(dirname "$(readlink -f "$0")")/.."; B=~/Android/Sdk/ndk/28.2.13676358/toolchains/llvm/prebuilt/linux-x86_64/bin; R=../ctr-src/ctr-native; mkdir -p build/gt
echo 'int gte_test(void); int g_x; int main(){return gte_test()!=0;}' > build/gt/m.c
$B/i686-linux-android21-clang -static -std=gnu17 -O1 -fno-strict-aliasing -fwrapv -DCTR_NATIVE -DGTETEST -Isrc/compat -Isrc -I$R -I$R/include -w src/u_gte.c build/gt/m.c -o build/gt/x86 && unshare -Urpf build/gt/x86 || exit 1
cat > build/gt/s.c <<'E2'
#define STUBONLY
#include "../../pc/stub.c"
int gte_test(void); void t_main(void) { p_exit(gte_test()); }
E2
tools/armcc.sh src/u_gte.c build/gt/u_gte.o -DGTETEST && tools/armcc.sh build/gt/s.c build/gt/s.o && . ~/symbian/env.sh && arm-none-symbianelf-ld -Ttext 0x10010000 -e t_main -o build/gt/t.elf build/gt/*.o build/arm/libc.o build/arm/div.o && timeout 50 build/arun build/gt/t.elf /tmp /dev/null /tmp
