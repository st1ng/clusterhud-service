#!/bin/sh
# case.sh <tag> <arm ms> <delay s before most_trace> <most_trace -t seconds> <most_trace args...>   (CHS_* / CLUSTERHUD_HOME env passes through)
S=/private/tmp/claude-501/s/615484711586/scratchpad/mostcheck
TAG=$1; ARMMS=$2; DELAY=$3; HOLD=$4; shift 4
export HMIEMU_WORK=$S/work PYTHONDONTWRITEBYTECODE=1
PY=$HOME/.hmiemu/tools/venv/bin/python
rm -f $S/work/mini-f5x-hud/run/ports.json
python3 $S/wd.py 295 $S/logs/$TAG.run.out sh $S/run_mini.sh $TAG $ARMMS &
for i in $(seq 1 30); do sleep 1; [ -f $S/work/mini-f5x-hud/run/ports.json ] && break; done
PORT=$($PY -c "import json;print(json.load(open('$S/work/mini-f5x-hud/run/ports.json'))['most']['port'])")
echo "most port $PORT at $(date +%T)"
cd "${HMIEMU_SRC:-$HOME/Work/HMIEmu}"
python3 $S/wd.py 280 $S/logs/$TAG.ign.out $PY -m hmiemu probe mini-f5x-hud ignition on &
sleep 2
python3 $S/wd.py 280 $S/logs/$TAG.spd.out $PY -m hmiemu probe mini-f5x-hud speed 80 &
[ -n "$GUIDE" ] && { sleep 3; python3 $S/wd.py 280 $S/logs/$TAG.guide.out $PY -m hmiemu probe mini-f5x-hud guidance $GUIDE & }
if [ -n "$WAITFOR" ]; then for i in $(seq 1 $DELAY); do sleep 1; grep -q "$WAITFOR" $S/work/mini-f5x-hud/live/$TAG/inic.txt 2>/dev/null && break; done; sleep ${AFTER:-2}; else sleep $DELAY; fi
export PORT
echo "most_trace start $(date +%T)"
export CLUSTERHUD_HOME=$S/home_$TAG; rm -rf $CLUSTERHUD_HOME; mkdir -p $CLUSTERHUD_HOME/prefs $CLUSTERHUD_HOME/state
[ -n "$PREFS" ] && for kv in $PREFS; do printf '%s\n' "${kv#*=}" > $CLUSTERHUD_HOME/prefs/${kv%%=*}; done
CHS_MOST_UDP=127.0.0.1:$PORT CHS_MOST_MASTER=${MASTER:-1} python3 $S/wd.py $((HOLD+60)) $S/logs/$TAG.trace.out $S/bin/most_trace_real -t $HOLD "$@"
echo "most_trace end $(date +%T)"
[ -n "$POST" ] && sh -c "$POST" > $S/logs/$TAG.post.out 2>&1
wait
echo "all done $(date +%T)"
