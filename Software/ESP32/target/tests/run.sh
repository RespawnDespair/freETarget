#!/bin/sh
# Everything that can be tested without the board. The parts run side by side; a failing part shows its output.
cd "$(dirname "$0")" || exit 1
rm -rf out/obj out/test_* out/*.log out/*.status && mkdir -p out/obj      # the page tests may be running, and have theirs in out as well
CXX="clang++ -std=c++17 -O1 -g -fsanitize=address,undefined -Wall -Wextra -Werror -DARDUINOJSON_SLOT_ID_SIZE=2 -Istub -I../src -isystem ../src/third_party"

core() { $CXX -c "$1" -o "out/obj/$(basename "$1" .cpp).o"; }
pids=""
for f in ../src/core/*.cpp; do core "$f" & pids="$pids $!"; done
for t in test_*.cpp; do $CXX -c "$t" -o "out/${t%.cpp}.o" & pids="$pids $!"; done
for p in $pids; do wait "$p" || { echo "TESTS FAILED (compile)"; exit 1; }; done

part() { name=$1; shift; "$@" > "out/$name.log" 2>&1; echo $? > "out/$name.status"; }
cpp() { $CXX "out/$1.o" out/obj/*.o -o "out/$1" && "./out/$1"; }
for t in test_*.cpp; do part "${t%.cpp}" cpp "${t%.cpp}" & done
part expected python3 make_expected.py --check &
part python python3 -m unittest -q test_play_recordings &
# waves.jsonl against four_mics/waves.py, which needs numpy
if python3 -c 'import numpy' 2>/dev/null; then part waves python3 make_waves.py --check &
elif command -v uv >/dev/null; then part waves uv run -q --with numpy python make_waves.py --check &
else echo "skip waves: no numpy"; fi
[ -d web ] && part web node --test web/*.test.mjs &
[ -f ../tools/build_web.py ] && part packed python3 ../tools/build_web.py --check &
wait

bad=0
for s in out/*.status; do
  name=$(basename "$s" .status)
  if [ "$(cat "$s")" = 0 ]; then
    echo "ok   $name ($(grep -c '^ok ' "out/$name.log") checks)"
  else
    bad=1; echo "FAIL $name"; cat "out/$name.log"
  fi
done
[ $bad = 0 ] && echo "ALL TESTS PASS" || echo "TESTS FAILED"
exit $bad
