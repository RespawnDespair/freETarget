#!/bin/sh
# Builds the firmware. Options:
#   --upload     also put it on the board (PORT, default: the first USB serial port)
#   --home       join the network in wifi_test.h instead of making a hotspot, and allow missing microphones
#   --playback   test build: play recordings over serial instead of listening to the microphones
cd "$(dirname "$0")" || exit 1
FQBN=esp32:esp32:esp32s3:FlashSize=16M,PSRAM=opi,PartitionScheme=app3M_fat9M_16MB
flags="" upload="" out=build/out         # a folder per kind of build, so switching does not compile everything again
for a in "$@"; do
  case $a in
    --upload)   upload=1 ;;
    --home)     flags="$flags -DHOME_WIFI"; out=$out-home ;;
    --playback) flags="$flags -DPLAYBACK"; out=$out-playback ;;
    *) echo "unknown option $a"; exit 1 ;;
  esac
done
arduino-cli compile --fqbn "$FQBN" --warnings more --build-path "$out" \
  --build-property "compiler.cpp.extra_flags=$flags" . || exit 1
[ -z "$upload" ] && exit 0
PORT=${PORT:-$(ls /dev/cu.usbmodem* /dev/cu.usbserial* /dev/cu.wchusbserial* 2>/dev/null | head -1)}
[ -z "$PORT" ] && { echo "no board found"; exit 1; }
arduino-cli upload --fqbn "$FQBN" --input-dir "$out" --port "$PORT" . > build/upload.log 2>&1 || { tail -5 build/upload.log; exit 1; }
echo "uploaded to $PORT"
