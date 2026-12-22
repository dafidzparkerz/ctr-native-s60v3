#!/bin/bash
# prof.sh <level> [from] [pictures] : cost per picture on the ARM11 model
cd "$(dirname "$(readlink -f "$0")")/.."; f=${2:-1010}; mkdir -p build/p$1; LEV=$1 timeout 58 build/arun build/arm/port.elf build/data ${S:-build/race.txt} build/p$1 $f $((f + ${3:-6})) | grep -A${TOP:-30} 'pictures:'
