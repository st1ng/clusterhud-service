#!/bin/sh
# Builds and runs the profile and maneuver tests, then checks the profiles
# against docs/FAMILIES.md. Exit 0 when everything passes.
set -e
root="$(cd "$(dirname "$0")/../.." && pwd)"
cd "$root"
work="$(mktemp -d "${TMPDIR:-/tmp}/chs_profile.XXXXXX")"
trap 'rm -rf "$work"' EXIT

cc -std=c99 -Wall -Wextra -Werror -DCHS_HOST -Iinclude -Isrc/proto -Isrc/backend \
  -Isrc/profile -Isrc/port src/profile/*.c src/maneuver/*.c tests/profile/test_profiles.c -o "$work/test_profiles"
"$work/test_profiles"
python3 -I tools/check_profiles.py
