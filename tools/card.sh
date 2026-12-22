#!/bin/bash
# card.sh: dist/card/Data/ctr = the folder for the phone's memory card (hard links to build/data, so it takes no extra space on this disk).
# Own disc only: never publish it. The scrapbook film TEST.STR (90 MB) stays out, the port does not play it.
set -e; cd "$(dirname "$0")/.."; S=build/data/assets; D=dist/card/Data/ctr/assets; [ -f $S/BIGFILE.BIG ] || { echo "extract the disc first: tools/extract.py <disc.bin> build/data/assets"; exit 1; }
mkdir -p $D; (cd $S; find . -type f ! -name TEST.STR) | while read f; do mkdir -p "$D/$(dirname "$f")"; ln -f "$S/$f" "$D/$f"; done; du -sh dist/card; find dist/card -type f | wc -l
