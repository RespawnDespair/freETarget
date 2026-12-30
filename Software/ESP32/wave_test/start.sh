#!/bin/zsh
# Wacht op het bord, zet wave_test erop en start het schotscherm van shot_test, dat de golven mee opslaat.
# --face: ook een tweede KY-037 op het frame, A0 op GPIO 2.
# --inmp: ook een of twee INMP441 op GPIO 15, 16 en 17, zie de kop van wave_test.ino. Andere opties gaan naar shot_viewer.py.
cd "${0:A:h}"
flags=""
while [[ "$1" == "--face" || "$1" == "--inmp" ]]; do
  flags="$flags -D${${1#--}:u}"
  shift
done
print "Wachten op het bord (COM-poort)..."
while true; do
  ports=(/dev/cu.usbmodem*(N) /dev/cu.usbserial*(N) /dev/cu.wchusbserial*(N))
  (( $#ports )) && break
  sleep 1
done
sleep 1
arduino-cli compile --fqbn esp32:esp32:esp32s3 --build-property "compiler.cpp.extra_flags=$flags" . | tail -2 &&
arduino-cli upload --fqbn esp32:esp32:esp32s3 -p $ports[1] . | tail -2 || { print "FLASHEN MISLUKT"; exit 1; }
cd ../shot_test
exec uv run -q --with pyserial python shot_viewer.py "$@"
