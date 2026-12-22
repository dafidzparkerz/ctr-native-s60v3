#!/bin/bash
# build_symbian.sh [e6]: dist/CTR_S60v3.sisx, or with e6 dist/CTR_E6_640x480.sisx (Symbian^3, full screen, touch launcher) = the program alone. The game data goes to the memory card as a folder: tools/card.sh
# Machine paths can be put in ./local.env: SYMBIAN_ENV (script that sets EPOCROOT and PATH), SIGNKEY (.cer/.key without extension)
set -e; cd "$(dirname "$0")"; R=$(pwd); [ -f local.env ] && . ./local.env; . "${SYMBIAN_ENV:-$HOME/symbian/env.sh}"; E=${EPOCROOT%/}/epoc32; O=build/sym; mkdir -p $O dist symbian/sis
OUT=CTR_S60v3; MAP=ctr; IDS=; if [ "$1" = e6 ]; then OUT=CTR_E6_640x480; MAP=ctr_e6; IDS=$'\n[0x1028315F], 0, 0, 0, {"S60ProductID"}\n[0x20022E6D], 0, 0, 0, {"Symbian^3ProductID"}'; M=symbian/group/ctr.mmp; cp $M build/mmp.keep; trap "cp $R/build/mmp.keep $R/symbian/group/ctr.mmp" EXIT; sed -i 's/ scdv.lib//' $M; echo 'MACRO           E6' >> $M; fi
one() { o=$O/$(basename $1 .c).o; if [ ! -f $o ] || [ $1 -nt $o ] || [ tools/armcc.sh -nt $o ] || [ -n "$(sed 's/\\$//;s/^[^:]*://' ${o%.o}.d 2>/dev/null | tr ' ' '\n' | grep . | xargs -r -I{} find {} -newer $o 2>/dev/null | head -1)" ]; then tools/armcc.sh $1 $o || { rm -f $o; exit 1; }; fi; }
p=; for f in src/u_*.c src/libc.c src/div.c src/mem.c src/show.c; do one $f & p="$p $!"; done; for i in $p; do wait $i || exit 1; done
mkdir -p $E/release/armv5/urel; rm -f $E/release/armv5/urel/ctrcore.lib; arm-none-symbianelf-ar rcs $E/release/armv5/urel/ctrcore.lib $O/*.o
rm -f $E/release/gcce/urel/ctr.exe; (cd symbian/group; bldmake bldfiles; abld clean gcce urel; abld build gcce urel) > build/symbian.log 2>&1 || true
grep -iE "error|undefined ref|multiple def" build/symbian.log | head -40 || true; [ -f $E/release/gcce/urel/ctr.exe ] || { tail -30 build/symbian.log; exit 1; }
cp $E/release/gcce/urel/ctr.exe.map dist/$MAP.map
cat > symbian/sis/ctrkart.pkg <<P
&EN
#{"Crash Team Racing"},(0xE0A7B00C),1,0,0
%{"Port"}
:"Port"
[0x101F7961], 0, 0, 0, {"S60ProductID"}$IDS
"$E/release/gcce/urel/ctr.exe" - "!:\\sys\\bin\\ctr.exe"
"$E/data/z/resource/apps/ctr.rsc" - "!:\\resource\\apps\\ctr.rsc"
"$E/data/z/resource/apps/ctr_aif.mbm" - "!:\\resource\\apps\\ctr_aif.mbm"
"$E/data/z/private/10003a3f/apps/ctr_reg.rsc" - "!:\\private\\10003a3f\\import\\apps\\ctr_reg.rsc"
"$R/symbian/data/ui0.bin" - "!:\\data\\ctr\\ui0.bin"
"$R/symbian/data/ui1.bin" - "!:\\data\\ctr\\ui1.bin"
P
cd symbian/sis; K=${SIGNKEY:?put SIGNKEY=<path of the .cer/.key without extension> in local.env}; makesis ctrkart.pkg ctrkart.sis; signsis ctrkart.sis $R/dist/$OUT.sisx $K.cer $K.key; rm -f ctrkart.sis; ls -l $R/dist/*.sisx
