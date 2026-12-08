#!/bin/sh
# Builds and runs the client library test (fake service inside). From the repo root.
set -e
cd "$(dirname "$0")/../.."
out="${TMPDIR:-/tmp}/chs-client-test.$$"
mkdir -p "$out"
trap 'rm -rf "$out"' EXIT
cc -std=c99 -Wall -Wextra -Werror -DCHS_HOST -Iinclude -Isrc/proto \
  tests/client/test_client.c src/client/clusterhud_client.c src/client/spawn.c src/maneuver/maneuver.c -o "$out/test_client"
"$out/test_client"
