#!/bin/bash
# builds the phone's code for the emulator: build/arm/port.elf and build/arun; only changed units, in parallel
cd "$(dirname "$(readlink -f "$0")")/.."; O=build/arm; mkdir -p $O
one() { b=$O/$(basename $1 .c); if [ ! -f $b.o ] || [ -n "$ALL" ] || [ $1 -nt $b.o ] || [ tools/armcc.sh -nt $b.o ] || [ -n "$(sed 's/\\$//;s/^[^:]*://' $b.d 2>/dev/null | tr ' ' '\n' | grep . | xargs -r -I{} find {} -newer $b.o 2>/dev/null | head -1)" ]; then tools/armcc.sh $1 $b.o || { rm -f $b.o; exit 1; }; fi; }
for f in src/u_*.c src/libc.c src/div.c pc/stub.c; do one $f & p="$p $!"; done; for i in $p; do wait $i || exit 1; done
D=~/tools/recomp-venv/lib/python3.10/site-packages/unicorn; [ build/arun -nt pc/run.c ] || gcc -O2 -w -I$D/include pc/run.c -o build/arun $D/lib/libunicorn.so.2 -Wl,-rpath,$D/lib || exit 1
. ~/symbian/env.sh; arm-none-symbianelf-ld -Ttext 0x10010000 -e t_main --no-undefined -o $O/port.elf $O/*.o $(arm-none-symbianelf-gcc -print-libgcc-file-name)
