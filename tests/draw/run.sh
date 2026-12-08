#!/bin/sh
# tests/draw/run.sh - the drawing helper (src/draw), the part of the library that runs in the app. Exit 0 when everything passes.
#   unit tests    test_draw.c through clusterhud_draw.h: every iAP2 type and neutral maneuver in several areas (120x72 with the arrow box
#                 35,15 50x50, 10 and 4 points per polygon, no arrow box, outline only), text lines by role, bar, progress, blink, lanes,
#                 distance wording, widgets; and the pictures through the service's fit (src/render/fit.c) with nothing left to cut
#   parity        parity.cpp: chsd_guidance against the ORIGINAL hudshapes.h of nbtevo-carplay-advanced 1.5.2 (0 mismatches wanted)
#   preview       tools/render_preview.c builds and writes sample SVG pictures
#   hygiene       src/draw includes only public headers, no floating point / libc / STL, no division by a variable (ARM objects checked when
#                 clang can); hudglyphs.h is the byte-for-byte copy
set -e
cd "$(dirname "$0")/../.."
OUT=${TMPDIR:-/tmp}/chs_draw_test.$$
mkdir -p "$OUT"
trap 'rm -rf "$OUT"' EXIT
CC=${CC:-cc}
CXX=${CXX:-c++}
# the helper sees only the public headers; the tests also see the service's render.h and the wire header it pulls in
HINC="-Iinclude -Isrc/draw"
TINC="-Iinclude -Isrc/proto -Isrc/backend -Isrc/render -Isrc/draw"
CF="-std=gnu99 -Wall -Wextra -Werror -DCHS_HOST"
XF="-std=gnu++11 -Wall -Wextra -Werror -fno-exceptions -fno-rtti -DCHS_HOST"
ORIG=${NBTEVO_SRC:-$HOME/Work/nbtevo-carplay-advanced/src}

$CXX $XF $HINC -O1 -g -c src/draw/guidance.cpp -o "$OUT/guidance.o"
for f in distance widgets; do
  $CC $CF $HINC -O1 -g -c src/draw/$f.c -o "$OUT/$f.o"
done
$CC $CF $TINC -O1 -g -c src/render/fit.c -o "$OUT/fit.o"
$CC $CF $TINC -O1 -g -c tests/draw/test_draw.c -o "$OUT/test_draw.o"
$CXX -o "$OUT/test_draw" "$OUT/test_draw.o" "$OUT/guidance.o" "$OUT/distance.o" "$OUT/widgets.o" "$OUT/fit.o"
"$OUT/test_draw"

# parity with the original (read-only, by path)
if [ -f "$ORIG/hudshapes.h" ]; then
  $CXX -std=gnu++11 -O1 -Wno-unused-function -Wno-unused-variable -DCHS_HOST $HINC -DORIG_HDR="\"$ORIG/hudshapes.h\"" \
    -o "$OUT/parity" tests/draw/parity.cpp "$OUT/guidance.o" "$OUT/distance.o"
  "$OUT/parity"
else
  echo "parity: $ORIG/hudshapes.h not found, parity SKIPPED (set NBTEVO_SRC)"
fi

# the preview tool: builds with the helper and the service's fit, draws a picture and a widget layout
# (SVG files stay in $OUT unless RENDER_SVG_DIR says where)
$CC $CF $TINC -DCHS_PREVIEW_FULL -O1 -c tools/render_preview.c -o "$OUT/render_preview.o"
$CXX -o "$OUT/render_preview" "$OUT/render_preview.o" "$OUT/guidance.o" "$OUT/distance.o" "$OUT/widgets.o" "$OUT/fit.o"
SVG=${RENDER_SVG_DIR:-$OUT}
mkdir -p "$SVG"
"$OUT/render_preview" guidance --iap2 40 --roads -90,0 --lanes "left,straight+right/straight,straight" -o "$SVG/preview_rb.svg"
"$OUT/render_preview" guidance --man turn --dir left --sharp slight --area 120,72 --arrow 35,15,50,50 --poly-points 10 --progress 120 --fit -o "$SVG/preview_turn.svg"
"$OUT/render_preview" widgets --w number:Oil:104:°C --w bar:Fuel:60:% --w arc:Boost:12:bar:0:25:1 --w series:Speed:80:km/h:0:200 --w text::Park\ assist\ off \
  --area 100,100 -o "$SVG/preview_widgets.svg"
grep -q '<polygon' "$SVG/preview_rb.svg" && grep -q '<polygon' "$SVG/preview_turn.svg" && grep -q '<text' "$SVG/preview_widgets.svg"
echo "preview: render_preview wrote its SVG pictures"

# hygiene
if grep -nE '#include *"(backend|chs_wire|arbiter|render|rutil|chs_port)\.h"|#include *<(stdio|stdlib|string|math|sys)' src/draw/*; then
  echo "hygiene: src/draw includes something that is not public (or not on the unit)"
  exit 1
fi
if cat src/draw/*.c src/draw/*.cpp src/draw/dutil.h | sed -e 's://.*$::' | grep -vE '^\s*(/\*|\*)' \
     | grep -nE '\b(float|double|malloc|calloc|memcpy|memset|memmove|strlen|strcpy|printf|std::)\b|\bnew [A-Za-z]|\bdelete [a-z]'; then
  echo "hygiene: forbidden name in src/draw"
  exit 1
fi
if [ -d .git ] && git cat-file -e HEAD:src/render/hudglyphs.h 2>/dev/null; then
  git show HEAD:src/render/hudglyphs.h | cmp - src/draw/hudglyphs.h || { echo "hygiene: hudglyphs.h differs from the committed copy"; exit 1; }
  echo "hygiene: hudglyphs.h is byte for byte the committed one"
fi
ARM_CC=${ARM_CC:-clang}
if command -v "$ARM_CC" >/dev/null 2>&1 && \
   $ARM_CC -target armv7-none-eabi -march=armv7-a -mfloat-abi=soft -ffreestanding -fPIC -Os -mno-unaligned-access -fno-exceptions -fno-rtti \
     -x c -c /dev/null -o "$OUT/arm_probe.o" 2>/dev/null; then
  ARMF="-target armv7-none-eabi -march=armv7-a -mfloat-abi=soft -ffreestanding -fPIC -Os -mno-unaligned-access"
  for f in distance widgets; do
    $ARM_CC $ARMF -std=gnu99 $HINC -c src/draw/$f.c -o "$OUT/arm_$f.o"
  done
  $ARM_CC $ARMF -std=gnu++11 -fno-exceptions -fno-rtti $HINC -c src/draw/guidance.cpp -o "$OUT/arm_guidance.o"
  if command -v llvm-nm >/dev/null 2>&1; then NM=llvm-nm; else NM=nm; fi
  $NM "$OUT"/arm_*.o 2>/dev/null | grep ' U ' > "$OUT/arm.txt" || true
  if grep -E 'aeabi_[iu]?(div|ldiv|uldiv|idiv|divmod)|aeabi_[iu]?ldivmod|aeabi_f|aeabi_d|__(u|s)?div|__(u|s)?mod|__cxa|__gxx|operator|[^_]memcpy|[^_]memset' "$OUT/arm.txt"; then
    echo "hygiene: the ARM objects call something the head unit's libc lacks"
    exit 1
  fi
  echo "hygiene: ARM objects of src/draw need no division helper or C++ runtime; they call only: $(sed -e "s/.* U //" "$OUT/arm.txt" | sort -u | tr "\n" " ")"
else
  echo "hygiene: no clang with an ARM target, ARM object check SKIPPED"
fi
echo "draw: all passed"
