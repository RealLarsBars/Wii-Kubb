#!/bin/sh
# Host-side tests for game rules and physics (no Wii needed).
# Usage: tests/run_host_tests.sh [test-name ...]   (no names = all tests)
set -e
cd "$(dirname "$0")/.."
OUT=build-host
mkdir -p $OUT
CXX=${CXX:-g++}
FLAGS="-O2 -DBT_NO_PROFILE=1 -Ilib/bullet -Isource"
for f in btLinearMathAll btBulletCollisionAll btBulletDynamicsAll; do
  [ $OUT/$f.o -nt lib/bullet/$f.cpp ] || $CXX $FLAGS -w -c lib/bullet/$f.cpp -o $OUT/$f.o
done
$CXX $FLAGS -Wall -Wextra -c source/game.cpp -o $OUT/game.o
$CXX $FLAGS -Wall -Wextra -c source/terrain.cpp -o $OUT/terrain.o
$CXX $FLAGS -Wall -Wextra tests/test_game.cpp $OUT/game.o $OUT/terrain.o $OUT/bt*.o -o $OUT/test_game -lm
$OUT/test_game "$@"
