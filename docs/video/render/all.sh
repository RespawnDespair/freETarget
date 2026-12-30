#!/bin/sh
# all.sh   renders all 16 scenes with the user's voice, in two lanes
cd "$(dirname "$0")"; lane() { for s in "$@"; do VOICE=jelle node render.mjs $s video 4 || echo "FAILED $s"; done; }
(lane 16 1 3 5 7 9 11 15) & (lane 13 10 2 4 6 8 12 14) & wait
