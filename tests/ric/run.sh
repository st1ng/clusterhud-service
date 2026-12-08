#!/bin/sh
# Builds and runs the someip-ric back end tests (host only), then checks the
# back end's sources against the target rules. Run from anywhere:
#   sh tests/ric/run.sh            (RIC_TEST_VERBOSE=1 for the back end's log)
set -e
cd "$(dirname "$0")/../.."
OUT=${TMPDIR:-/tmp}/chs-ric-tests.$$
mkdir -p "$OUT"
trap 'rm -rf "$OUT"' EXIT
CC=${CC:-cc}
FLAGS="-std=c99 -Wall -Wextra -Werror -DCHS_HOST -Iinclude -Isrc/proto -Isrc/backend -Isrc/svc -Isrc/port -Isrc/backend/someip_ric"
# the tools build on their own, the way the Makefile builds tools (they take the back end's wire code, not the service)
for t in tools/ric_send.c tools/ric_clear.c; do
  $CC -std=gnu99 -Wall -Wextra -Werror -DCHS_HOST -Iinclude -Isrc/proto -Isrc/backend -Isrc/svc -o "$OUT/$(basename "$t" .c)" "$t"
done
$CC $FLAGS -g -fsanitize=address,undefined -fno-sanitize-recover=undefined -o "$OUT/test_ric" \
  tests/ric/test_ric.c tests/ric/fake_cluster.c src/backend/someip_ric/*.c src/profile/*.c
RIC_CLEAR_BIN="$OUT/ric_clear" "$OUT/test_ric"

# the back end ships to the unit (docs/BUILD_RULES.md 2, 3, 10): no floating point, no division or modulo by a
# variable (division by a constant is a multiplication), only the port header among the includes
bad=0
for f in src/backend/someip_ric/*.c src/backend/someip_ric/*.h; do
  # code only: comments and string / character literals taken out first
  code=$(python3 -c '
import re, sys
s = open(sys.argv[1]).read()
s = re.sub(r"/\*.*?\*/", lambda m: "\n" * m.group(0).count("\n"), s, flags=re.S)
s = re.sub(r"//[^\n]*", "", s)
s = re.sub(r"\"(\\.|[^\"\\])*\"|\x27(\\.|[^\x27\\])*\x27", "0", s)
sys.stdout.write(s)' "$f")
  if printf '%s\n' "$code" | grep -nE '\b(float|double)\b'; then echo "ric: floating point in $f"; bad=1; fi
  # a / or % followed by a name that is not an upper-case constant or a number
  if printf '%s\n' "$code" | grep -nE '[/%] *[a-z_(]' ; then echo "ric: division by a variable in $f"; bad=1; fi
  if grep -nE '#include *<' "$f" | grep -vE '<(stdint|stddef|stdarg)\.h>'; then echo "ric: system header in $f"; bad=1; fi
done
# a freestanding ARM build when clang can (the target's compiler): no __aeabi division helpers may be needed
if command -v clang >/dev/null 2>&1; then
  for f in src/backend/someip_ric/*.c; do
    if clang -target armv7-none-eabi -march=armv7-a -mfloat-abi=soft -ffreestanding -fPIC -Os -mno-unaligned-access \
         -std=c99 -Wall -Wextra -Werror -Iinclude -Isrc/proto -Isrc/backend -Isrc/svc -c "$f" -o "$OUT/arm.o" 2>"$OUT/arm.err"; then
      if nm -u "$OUT/arm.o" | grep -E 'aeabi_(u?i?div|ul?div|uldivmod|ldivmod|d|f)'; then echo "ric: $f needs a division / float helper"; bad=1; fi
    else
      cat "$OUT/arm.err"; echo "ric: $f does not build freestanding"; bad=1
    fi
  done
fi
[ $bad = 0 ] || exit 1
echo "ric tests: all passed"
