#!/bin/sh
# run_mini.sh <workdir> <tag> <arm ms>
export HMIEMU_WORK=$1 PYTHONDONTWRITEBYTECODE=1
export HMIEMU_PYTHON=$HOME/.hmiemu/tools/venv/bin/python
export HMIEMU_FRRUN=$HOME/.hmiemu/tools/frrun/frrun
export HMIEMU_QEMU=$HOME/.hmiemu-dev/jade/qemu-11.1.3/build/qemu-system-arm
export FR=c ARM=qemu LIVE=1 INIC_LOG=1
cd "${HMIEMU_SRC:-$HOME/Work/HMIEmu}" && exec sh hmiemu/families/mini_f5x_hud/run_live.sh - "$2" 1700000000 "$3"
