set -e
cd "${CLUSTERHUD_SRC:-$HOME/Work/clusterhud}"
S=/private/tmp/claude-501/s/615484711586/scratchpad/mostcheck; mkdir -p $S/bin
CF="-Wall -Wextra -Werror -DCHS_HOST -Iinclude -Isrc/proto -Isrc/backend -Isrc/svc"
CXF="-Wall -Wextra -Werror -fno-exceptions -fno-rtti -DCHS_HOST -Iinclude -Isrc/proto -Isrc/backend -Isrc/svc"
cc -std=gnu99 $CF -c tools/most_trace.c -o $S/bin/mt.o
c++ -std=gnu++11 $CXF -c src/render/shapes.cpp -o $S/bin/shapes.o
c++ -o $S/bin/most_trace_real $S/bin/mt.o $S/bin/shapes.o
