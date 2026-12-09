#!/bin/sh
# Builds and runs the someip-pip back end tests (host only, with someip-ric whose B006 session it shares), builds
# tools/pip_send, then checks the back end's sources against the target rules. Run from anywhere:
#   sh tests/pip/run.sh            (PIP_TEST_VERBOSE=1 for the back ends' log)
set -e
cd "$(dirname "$0")/../.."
OUT=${TMPDIR:-/tmp}/chs-pip-tests.$$
mkdir -p "$OUT"
trap 'rm -rf "$OUT"' EXIT
CC=${CC:-cc}
FLAGS="-std=c99 -Wall -Wextra -Werror -DCHS_HOST -DCHS_WITH_RIC -DCHS_WITH_PIP -Iinclude -Isrc/proto -Isrc/backend -Isrc/svc -Isrc/port -Isrc/backend/someip_ric"
# the tool builds on its own, the way the Makefile builds tools (it takes the back ends' sources in)
$CC -std=gnu99 -Wall -Wextra -Werror -DCHS_HOST -DCHS_WITH_RIC -DCHS_WITH_PIP -Iinclude -Isrc/proto -Isrc/backend -Isrc/svc \
  -o "$OUT/pip_send" tools/pip_send.c
$CC $FLAGS -g -fsanitize=address,undefined -fno-sanitize-recover=undefined -o "$OUT/test_pip" \
  tests/pip/test_pip.c tests/ric/fake_cluster.c src/backend/someip_pip/*.c src/backend/someip_ric/*.c src/profile/*.c \
  src/render/scale.c
"$OUT/test_pip"

# the head-unit output (pip_out.c "screen") against a fake libscreen: the target's screen path, turned on in the host
# build by CHS_PIP_SCREEN_TEST, loads the fake shared object named by CHS_TEST_SCREEN_LIB
$CC -std=c99 -Wall -Wextra -Werror -fPIC -shared -o "$OUT/libscreen-fake.so" tests/pip/fake_screen.c
$CC $FLAGS -DCHS_PIP_SCREEN_TEST -g -fsanitize=address,undefined -fno-sanitize-recover=undefined \
  -o "$OUT/test_pip_screen" tests/pip/test_pip_screen.c src/backend/someip_pip/pip_out.c src/backend/someip_ric/ric_sock.c \
  $([ "$(uname)" = Linux ] && echo -ldl)
"$OUT/test_pip_screen" "$OUT/libscreen-fake.so"

# the back end ships to the unit (docs/BUILD_RULES.md 2, 3, 10): no floating point, no division or modulo by a
# variable, only the port header (and the render / back-end contract headers) among the includes
bad=0
for f in src/backend/someip_pip/*.c src/backend/someip_pip/*.h; do
  code=$(python3 -c '
import re, sys
s = open(sys.argv[1]).read()
s = re.sub(r"/\*.*?\*/", lambda m: "\n" * m.group(0).count("\n"), s, flags=re.S)
s = re.sub(r"//[^\n]*", "", s)
s = re.sub(r"\"(\\.|[^\"\\])*\"|\x27(\\.|[^\x27\\])*\x27", "0", s)
sys.stdout.write(s)' "$f")
  if printf '%s\n' "$code" | grep -nE '\b(float|double)\b'; then echo "pip: floating point in $f"; bad=1; fi
  if printf '%s\n' "$code" | grep -nE '[/%] *[a-z_(]' ; then echo "pip: division by a variable in $f"; bad=1; fi
  if grep -nE '#include *<' "$f" | grep -vE '<(stdint|stddef|stdarg)\.h>'; then echo "pip: system header in $f"; bad=1; fi
  # buffers are allocated at open only
  if [ "$(basename "$f")" != pip.c ] && printf '%s\n' "$code" | grep -nE '\b(malloc|calloc|realloc)\b'; then
    echo "pip: allocation outside open() in $f"; bad=1; fi
done
if command -v clang >/dev/null 2>&1; then
  for f in src/backend/someip_pip/*.c; do
    if clang -target armv7-none-eabi -march=armv7-a -mfloat-abi=soft -ffreestanding -fPIC -Os -mno-unaligned-access \
         -std=c99 -Wall -Wextra -Werror -DCHS_WITH_RIC -DCHS_WITH_PIP -Iinclude -Isrc/proto -Isrc/backend -Isrc/svc \
         -c "$f" -o "$OUT/arm.o" 2>"$OUT/arm.err"; then
      if nm -u "$OUT/arm.o" | grep -E 'aeabi_(u?i?div|ul?div|uldivmod|ldivmod|d|f)'; then echo "pip: $f needs a division / float helper"; bad=1; fi
    else
      cat "$OUT/arm.err"; echo "pip: $f does not build freestanding"; bad=1
    fi
  done
fi
[ $bad = 0 ] || exit 1
echo "pip tests: all passed"
