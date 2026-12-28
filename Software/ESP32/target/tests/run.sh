#!/bin/sh
# Everything that can be tested without the board.
cd "$(dirname "$0")" || exit 1
mkdir -p out
bad=0
for t in test_*.cpp; do
  name=${t%.cpp}
  echo "== $name"
  if clang++ -std=c++17 -O1 -g -fsanitize=address,undefined -Wall -Wextra -Werror -I../src -isystem ../src/third_party \
      "$t" ../src/core/*.cpp -o "out/$name"; then
    "./out/$name" || bad=1
  else
    bad=1
  fi
done
echo "== expected"
python3 make_expected.py --check || bad=1
echo "== python"
python3 -m unittest -q test_play_recordings 2>&1 || bad=1
if [ -d web ]; then
  echo "== web"
  node --test web/*.test.mjs || bad=1
fi
if [ -f ../tools/build_web.py ]; then
  python3 ../tools/build_web.py --check || bad=1
fi
[ $bad = 0 ] && echo "ALL TESTS PASS" || echo "TESTS FAILED"
exit $bad
