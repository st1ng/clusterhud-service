#!/bin/sh
# case.sh (kept here as case_drawing.sh; run_mini_w.sh is its run_mini.sh, both copied into $E) <tag> <delay s> <hold s> <most_trace args...>   env: SEG (INIC_SEGMENT)
E=/private/tmp/claude-501/s/615484711586/scratchpad/drawemu
W=$E/w; TAG=$1; DELAY=$2; HOLD=$3; shift 3
export HMIEMU_WORK=$W PYTHONDONTWRITEBYTECODE=1
[ -n "$SEG" ] && export INIC_SEGMENT=$SEG
PY=$HOME/.hmiemu/tools/venv/bin/python
rm -f $W/mini-f5x-hud/run/ports.json
python3 $E/wd.py 295 $E/logs/$TAG.run.out sh $E/run_mini.sh $W $TAG 90000 &
for i in $(seq 1 40); do sleep 1; [ -f $W/mini-f5x-hud/run/ports.json ] && break; done
PORT=$($PY -c "import json;print(json.load(open('$W/mini-f5x-hud/run/ports.json'))['most']['port'])")
echo "$TAG most port $PORT at $(date +%T)"
cd "${HMIEMU_SRC:-$HOME/Work/HMIEmu}"
python3 $E/wd.py 280 $E/logs/$TAG.ign.out $PY -m hmiemu probe mini-f5x-hud ignition on &
sleep 2
python3 $E/wd.py 280 $E/logs/$TAG.spd.out $PY -m hmiemu probe mini-f5x-hud speed 80 &
sleep $DELAY
export CLUSTERHUD_HOME=$E/home_$TAG; rm -rf $CLUSTERHUD_HOME; mkdir -p $CLUSTERHUD_HOME/prefs $CLUSTERHUD_HOME/state
echo "$TAG most_trace start $(date +%T)"
CHS_MOST_UDP=127.0.0.1:$PORT CHS_MOST_MASTER=1 python3 $E/wd.py $((HOLD+60)) $E/logs/$TAG.trace.out $E/bin/most_trace_real -t $HOLD "$@"
echo "$TAG most_trace end $(date +%T)"
wait
echo "$TAG all done $(date +%T)"
cp $W/mini-f5x-hud/live/$TAG/r_036BA000.png $E/$TAG.png 2>/dev/null
grep -c . $W/mini-f5x-hud/live/$TAG/inic.txt 2>/dev/null
