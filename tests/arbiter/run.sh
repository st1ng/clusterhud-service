#!/bin/sh
# Builds and runs the arbiter tests (host only). Run from anywhere:
#   sh tests/arbiter/run.sh
set -e
cd "$(dirname "$0")/../.."
OUT=${TMPDIR:-/tmp}/chs-arb-tests.$$
mkdir -p "$OUT"
trap 'rm -rf "$OUT"' EXIT
CC=${CC:-cc}
FLAGS="-std=c99 -Wall -Wextra -Werror -DCHS_HOST -Iinclude -Isrc/proto -Isrc/backend -Isrc/svc"
$CC $FLAGS -g -fsanitize=address,undefined -fno-sanitize-recover=undefined \
   -o "$OUT/test_arbiter" tests/arbiter/test_arbiter.c src/svc/arbiter.c
"$OUT/test_arbiter"
# the arbiter ships to the unit: no division, no floating point (docs/BUILD_RULES.md 2, 3)
if grep -nE '[^/*]/[^/*=]|%|float|double' src/svc/arbiter.c | grep -vE '^[0-9]+: *(/\*|\*)' | grep -vE '#include|//' ; then
  echo "arbiter: division, modulo or floating point in src/svc/arbiter.c"; exit 1
fi
echo "arbiter tests: all passed"
