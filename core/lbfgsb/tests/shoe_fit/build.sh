#!/bin/sh
# Build fit_shoe: the rigid shoe fit on the in-guest L-BFGS-B, CPU path (guest/drape/lbfgsb.cpp over vec_cpu.cpp).
#   tests/shoe_fit/build.sh   ->  tests/shoe_fit/build/fit_shoe
# The objective's properties are proved in lean/Drape/ShoeFit.lean (`cd lean && lake build`).
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
ROOT=$(cd "$HERE/../.." && pwd)
CORE=$(cd "$ROOT/.." && pwd)
mkdir -p "$HERE/build"
c++ -O2 -std=c++20 -ffp-contract=off -Wno-unused-function -I"$ROOT/guest/drape" -I"$CORE/slang_rt" -I"$ROOT/kernels/drape/cpp" \
  "$HERE/fit_shoe.cpp" "$ROOT/guest/drape/lbfgsb.cpp" "$ROOT/guest/drape/vec_cpu.cpp" -o "$HERE/build/fit_shoe"
echo "$HERE/build/fit_shoe"
