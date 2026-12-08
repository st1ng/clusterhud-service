#!/bin/sh
# Builds and runs the most-hudterm back-end tests on the host. Exit 0 = pass.
#
# Two builds of tests/most/test_most.c:
#   stub  tests/most/render_stub.c for fitting and C05 (fixed output, so the golden call lists are exact), the real text.c
#   real  every src/render/*.c that builds (the fitting chs_fit_* once src/render has it; the stand-in's weak copies stay linked
#         for what is still missing); checks of exact points or C05 sizes (STUB) are skipped there
# tools/most_trace is built here as well, with the drawing helper of src/draw (chsd_guidance) when it builds, and run for the
# right turn 250 m "Ringstrasse" on the MINI HUD:
#   cc  -std=gnu99 $CF -c tools/most_trace.c -o most_trace.o
#   cc / c++ -c src/draw/*.c src/draw/*.cpp      (the helper, linked into the app side of the trace)
#   c++ -o most_trace most_trace.o draw objects [src/render fitting objects] render_stub.o (-DMOST_STUB_FIT_ONLY)
set -e
cd "$(dirname "$0")/../.."
OUT=${TMPDIR:-/tmp}/chs_most_test.$$
mkdir -p "$OUT/home" "$OUT/obj" "$OUT/draw" "$OUT/render"
trap 'rm -rf "$OUT"' EXIT
CF="-Wall -Wextra -Werror -DCHS_HOST -Iinclude -Isrc/proto -Isrc/backend -Isrc/svc"
CXF="-Wall -Wextra -Werror -fno-exceptions -fno-rtti -DCHS_HOST -Iinclude -Isrc/proto -Isrc/backend -Isrc/svc"
BE="src/backend/most_hudterm/*.c src/backend/null/null.c src/profile/*.c"

echo "== stub fitting"
cc -std=gnu99 $CF -o "$OUT/test_stub" $BE src/render/text.c tests/most/render_stub.c tests/most/test_most.c
rm -rf "$OUT/home"; mkdir -p "$OUT/home"
CLUSTERHUD_HOME="$OUT/home" perl -e 'alarm 120; exec @ARGV' "$OUT/test_stub"

echo "== real src/render"
for f in src/render/*.c; do
  cc -std=gnu99 $CF -c "$f" -o "$OUT/render/$(basename "$f" .c).o" 2>/dev/null || echo "   (src/render/$(basename "$f") does not build yet: left out)"
done
rm -f "$OUT/render/h264_stub.o"
if nm "$OUT"/render/*.o 2>/dev/null | grep -q " T _\{0,1\}chs_fit_drawing$"; then echo "   chs_fit_* from src/render"; else echo "   chs_fit_* not in src/render yet: the stand-in's"; fi
cc -std=gnu99 $CF -DMOST_REAL_RENDER -c tests/most/test_most.c -o "$OUT/obj/test_most.o"
cc -std=gnu99 $CF -c tests/most/render_stub.c -o "$OUT/obj/render_stub.o"
for f in $BE; do cc -std=gnu99 $CF -c "$f" -o "$OUT/obj/be_$(basename "$f" .c).o"; done
c++ -o "$OUT/test_real" "$OUT"/obj/*.o "$OUT"/render/*.o
rm -rf "$OUT/home"; mkdir -p "$OUT/home"
CLUSTERHUD_HOME="$OUT/home" perl -e 'alarm 120; exec @ARGV' "$OUT/test_real"

echo "== tools/most_trace with the drawing helper"
for f in src/draw/*.c; do
  [ -f "$f" ] || continue
  cc -std=gnu99 $CF -Isrc/draw -c "$f" -o "$OUT/draw/$(basename "$f" .c).o" 2>/dev/null || echo "   (src/draw/$(basename "$f") does not build yet)"
done
for f in src/draw/*.cpp; do
  [ -f "$f" ] || continue
  c++ -std=gnu++11 $CXF -Isrc/draw -c "$f" -o "$OUT/draw/$(basename "$f" .cpp)_cpp.o" 2>/dev/null || echo "   (src/draw/$(basename "$f") does not build yet)"
done
if ! nm "$OUT"/draw/*.o 2>/dev/null | grep -q " T _\{0,1\}chsd_guidance$"; then
  echo "most_trace: src/draw has no chsd_guidance yet: not built"
  exit 0
fi
cc -std=gnu99 $CF -c tools/most_trace.c -o "$OUT/most_trace.o"
cc -std=gnu99 $CF -DMOST_STUB_FIT_ONLY -c tests/most/render_stub.c -o "$OUT/fit_stub.o"
# text.c and c05.c are built into most_trace itself; src/render's fitting is taken when there is one
fit=""
for o in "$OUT"/render/*.o; do
  [ -f "$o" ] || continue
  case "$o" in *text.o|*c05.o|*scale.o|*widgets.o) ;; *) fit="$fit $o" ;; esac
done
c++ -o "$OUT/most_trace" "$OUT/most_trace.o" "$OUT"/draw/*.o $fit "$OUT/fit_stub.o"
perl -e 'alarm 30; exec @ARGV' "$OUT/most_trace" -x 0 mini-f5x-hud right 250 > "$OUT/trace.txt"
grep -q "^00 t0 21d:0005" "$OUT/trace.txt" || { echo "most_trace: no picture"; cat "$OUT/trace.txt"; exit 1; }
grep -q "^00 t0 210:00020000520069006e0067" "$OUT/trace.txt" || { echo "most_trace: no street"; cat "$OUT/trace.txt"; exit 1; }
echo "most_trace ok ($(grep -c ' 21d:' "$OUT/trace.txt") polygons for a right turn)"
