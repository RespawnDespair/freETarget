#!/bin/sh
# sheet.sh <name> <t> ...   contact sheet of these moments, in out/teaser/<name>.jpg
cd "$(dirname "$0")"; n=$1; shift; rm -rf ../out/teaser/still; node render.mjs still "$@" && ffmpeg -v error -y -pattern_type glob -i '../out/teaser/still/*.jpg' -vf "scale=480:-2,tile=4x2:padding=8" -frames:v 1 ../out/teaser/$n.jpg
