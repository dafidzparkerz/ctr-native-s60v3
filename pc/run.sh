#!/bin/bash
# run.sh <script> [out dir] : small process numbers for the 32 bit libc (new PID namespace), 55 s limit
cd "$(dirname "$(readlink -f "$0")")/.."; mkdir -p ${2:-build/out}
exec timeout -k 2 ${LIM:-55} unshare -Urpf --kill-child build/${OUT:-ctrpc} ${DATA:-build/data} $1 ${2:-build/out}
