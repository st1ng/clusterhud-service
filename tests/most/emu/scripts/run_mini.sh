#!/bin/sh
# usage: run_mini.sh <tag> [arm ms]   (run under timeout 300)
S=/private/tmp/claude-501/s/615484711586/scratchpad/mostcheck
export HMIEMU_WORK=$S/work PYTHONDONTWRITEBYTECODE=1
export HMIEMU_PYTHON=$HOME/.hmiemu/tools/venv/bin/python
export HMIEMU_FRRUN=$HOME/.hmiemu/tools/frrun/frrun
export HMIEMU_QEMU=$HOME/.hmiemu-dev/jade/qemu-11.1.3/build/qemu-system-arm
export FR=c ARM=qemu LIVE=1
cd "${HMIEMU_SRC:-$HOME/Work/HMIEmu}" && exec sh hmiemu/families/mini_f5x_hud/run_live.sh - "$1" 1700000000 "${2:-120000}"
