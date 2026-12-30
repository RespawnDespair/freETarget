#!/bin/sh
# sheet.sh <scene> <t> ...   test pictures of one scene (user's voice) on one sheet: out/sheet<NN>.jpg
cd "$(dirname "$0")"; n=$(printf %02d "$1"); s=$1; shift; rm -f ../out/s$n-jelle_*.jpg
VOICE=jelle node render.mjs $s still "$@" || exit 1
i=""; f=""; l=""; k=0; for t in "$@"; do i="$i -i ../out/s$n-jelle_$t.jpg"; f="$f[$k]scale=960:-1[p$k];"; l="$l[p$k]"; k=$((k+1)); done
c=3; q=""; j=0; while [ $j -lt $k ]; do q="$q$( [ $j -gt 0 ] && echo '|')$(( (j%c)*960 ))_$(( (j/c)*540 ))"; j=$((j+1)); done
if [ $k -gt 1 ]; then ffmpeg -v error -y $i -filter_complex "$f${l}xstack=inputs=$k:layout=$q" -frames:v 1 -q:v 4 ../out/sheet$n.jpg; else cp ../out/s$n-jelle_$1.jpg ../out/sheet$n.jpg; fi; rm -f ../out/s$n-jelle_*.jpg
