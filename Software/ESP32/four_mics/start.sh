#!/bin/zsh
# Puts four_mics on the board and shows every shot at http://localhost:8766. Stop with ctrl-C.
# It replaces the firmware, not the cards and settings: same partitions as target. Put target back afterwards with
# ../target/build.sh --upload (and --home --playback if you use those).
cd "${0:A:h}"
setopt pipefail   # tail must not hide a failed upload
ports=(/dev/cu.usbmodem*(N) /dev/cu.usbserial*(N) /dev/cu.wchusbserial*(N))
(( $#ports )) || { print "no board found"; exit 1; }
FQBN=esp32:esp32:esp32s3:FlashSize=16M,PSRAM=opi,PartitionScheme=app3M_fat9M_16MB,UploadSpeed=230400
arduino-cli compile --fqbn $FQBN --build-path build . | tail -2 &&
arduino-cli upload --fqbn $FQBN --input-dir build -p $ports[1] . | tail -2 || { print "UPLOAD FAILED"; exit 1; }
exec uv run -q --with pyserial --with numpy python waves.py $ports[1] "$@"
