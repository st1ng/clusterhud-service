#!/bin/sh
# Runs every tests/*/run.sh that exists and prints a summary.
# A test that exits 77 counts as skipped (something it needs is not built yet).
# Exit 1 if any test failed.
ROOT=$(cd "$(dirname "$0")/.." && pwd)
cd "$ROOT" || exit 1
pass=""; fail=""; skip=""
for r in tests/*/run.sh; do
  [ -f "$r" ] || continue
  name=$(basename "$(dirname "$r")")
  echo "=== $name"
  sh "$r"
  rc=$?
  case $rc in
    0) pass="$pass $name" ;;
    77) skip="$skip $name" ;;
    *) fail="$fail $name" ;;
  esac
done
echo
echo "---- summary"
echo "passed :${pass:- none}"
echo "skipped:${skip:- none}"
echo "failed :${fail:- none}"
[ -z "$fail" ]
