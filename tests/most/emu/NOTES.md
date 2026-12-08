# most-hudterm against the emulated MINI F5x HUD (HMIEmu), 2026-12-03

Verification only: no source file of clusterhud, HMIEmu or MINIHU was changed. Everything ran from a private work directory
(`/private/tmp/claude-501/s/615484711586/scratchpad/mostcheck/`, scripts and logs there); `~/.hmiemu` was not touched.

## Unit versions (the 4.59.40 units in `~/.hmiemu/mini-f5x-hud` do NOT draw guidance)

Older units, found in the lab work folder `~/.hmiemu-dev/w6wb/mini-f5x-hud/{arm,fr,jade}` (set up on 2026-11-26 from
`/Volumes/External/PSdZ/data_swi/psdzdata`; `setup.json` there lists the sources):

| unit | version |
|------|---------|
| 23cb (FR, `fr/23cb_flat.bin`) | 010_003_000 |
| 23c8 (ARM program) | 010_002_000 |
| 23cc (ARM texts) | 010_002_000 |
| 23ca (ARM data) | 010_000_003 |

Private work folder = `work/mini-f5x-hud/` with symlinks `arm`, `fr`, `jade` to those three folders and a copy of `setup.json`.
Tools used from the normal install: `~/.hmiemu/tools/venv/bin/python`, `~/.hmiemu/tools/frrun/frrun`,
`~/.hmiemu-dev/jade/qemu-11.1.3/build/qemu-system-arm` (the jade/minijade board; `~/.hmiemu/tools/qemu` was not needed).

## Recipe that worked

macOS has no `timeout`: the watchdog is `wd.py <seconds> <logfile> <command...>` (own process group, SIGTERM then SIGKILL).

```sh
S=<scratchpad>/mostcheck
# 1. most_trace with the REAL renderers (plain `make` builds it with the stand-ins; tests/most/run.sh builds it in a temp dir and deletes it)
sh $S/build.sh      # = the three lines in the header of tests/most/run.sh -> $S/bin/most_trace_real (sh, not zsh: CF is one word there)
# 2. the run (needs HMIEMU_FRRUN etc.; HMIEMU_WORK is the private folder; FR=c ARM=qemu LIVE=1)
export HMIEMU_WORK=$S/work PYTHONDONTWRITEBYTECODE=1 HMIEMU_PYTHON=~/.hmiemu/tools/venv/bin/python \
       HMIEMU_FRRUN=~/.hmiemu/tools/frrun/frrun HMIEMU_QEMU=~/.hmiemu-dev/jade/qemu-11.1.3/build/qemu-system-arm FR=c ARM=qemu LIVE=1
cd HMIEmu  && python3 $S/wd.py 295 run.out sh hmiemu/families/mini_f5x_hud/run_live.sh - <tag> 1700000000 90000 &
# 3. as soon as $S/work/mini-f5x-hud/run/ports.json exists (it is deleted when the run ends):
python -m hmiemu probe mini-f5x-hud ignition on     # both probes keep sending until killed: give them a watchdog too
python -m hmiemu probe mini-f5x-hud speed 80
# 4. the back end (master = clusterhud plays network master and navigation)
CLUSTERHUD_HOME=<fresh dir> CHS_MOST_UDP=127.0.0.1:<most port> CHS_MOST_MASTER=1 $S/bin/most_trace_real -x 0 -t 80 mini-f5x-hud right 250 Ringstrasse
# 5. the run ends by itself (ARM virtual time); then r_036BA000.png in work/mini-f5x-hud/live/<tag>/ is the HUD picture
```

`$S/case.sh <tag> <arm ms> <delay> <hold> <most_trace args>` does 2-5 (env: `MASTER=0`, `GUIDE='--direction ... '`, `WAITFOR`, `INIC_LOG=1`).

Facts about the harness that cost time:
* The picture exists only at the END of a run (the ARM side writes display lists then). A run is 4.5-5 min wall for 90-100 s of virtual
  time and its speed varies with the machine's load (timer fired 61,300 to 89,494 times in runs of 95/90 s). 120,000 ms (the previous
  agent's value) took 4 min 47 s, 100,000 ms 4 min 47 s as well: use 90,000 so the 5-minute watchdog does not kill the run before gdc.py renders.
* `run_live.sh` prints `cd: .../tools/hudrun: No such file` with `FR=c`: harmless (HUDRUN is only the cwd for the frrun subshell).
* `probe ... ignition on` / `speed 80` do not return; they stop with their watchdog. Speed 81 km/h shows on the HUD in every run (the baseline of
  step A was without the speed probe: it shows 0).
* `INIC_LOG=1` makes `inic.txt` list every message delivered to the firmware ("to the firmware: 100 82/0 <fkt>.<op> <hex>") and every one it
  sent. This is how the calls below were checked. The emulator's board time runs about 0.5 board seconds per wall second.
* `most_trace` prints the log lines only when the process ends (stdout buffered into a file); in live mode it does not print the `00 t0 ...` call lines
  (they come from the scripted link): the calls are read from `inic.txt`.

## Pictures (HUD texture r_036BA000.png, 512 x 128, in this directory)

| file | what | picture |
|------|------|---------|
| `A_baseline_emulator_demo_hud.png` | emulator's own `probe mini-f5x-hud guidance` demo route (no speed probe) | street "Ringstrasse" (green), "90 m", white LEFT turn arrow (an L-shaped bent arrow pointing up-left, right of the digits), green distance bar, speed "0". **The baseline draws.** |
| `B1_..._first_run_hud.png`, `B_type0_right250_alone_hud.png` | clusterhud type 0 (`-x 0`), master mode, right 250 m "Ringstrasse", nothing else | "Ringstrasse", "250 m", speed 81 km/h. **NO arrow, no bar.** |
| `B3_type0_left120_after_demo_setup_hud.png` | the emulator's guidance probe plays the BMW navigation (set-up of all instances, demo route); then clusterhud (master off) sends left 120 m "Lindenallee" | "Lindenallee", "120 m", green bar (the demo's, clusterhud does not touch it), speed 81. **No arrow** (the demo's arrow is gone, clusterhud's not drawn). |
| `C_type4_default_right250_alone_hud.png` | clusterhud default (type 4), right 250 m | identical to B: texts, no arrow |
| `D_type0_roundabout2_180m_after_demo_setup_hud.png` | demo set-up, then clusterhud roundabout exit 2, 180 m "Hauptplatz", type 0 | texts + a small white arrow fragment (arrow head pointing up-right, about 20 x 20 px) right of the bar; the roundabout ring itself is missing |
| `D2_type0_roundabout_then_7pt_poly_hud.png` | same, then a throwaway sender cleared handle 5 and sent a 7-point polygon | a normal full-size white UP arrow: the emulated HUD draws a 7-point polygon in handle 5 |
| `E_type0_left120_then_clear_hud.png` | demo set-up, clusterhud left 120 m, then `-c` (clear) | speed "81 km/h" only: everything (texts, bar, arrow) cleared. **Clear works.** |

## Results

**A. Baseline** works with the older units (23c8/23cc 010_002_000, 23cb 010_003_000, 23ca 010_000_003): session opens by itself
("cluster asks the registry", "subscribes to 276", "D10", "terminal set-up and guidance sent"); the HUD shows street, distance, arrow, bar.

**B. Type 0** (`most_tx` forced by `-x 0`): calls as delivered to the firmware (`logs_typeB2_to_firmware.txt`, from `inic.txt` of run typeB2; type 4 run: `logs_typeC_to_firmware.txt`, `logs_typeC_trace.txt`):
```
30451000 2/0 a00.c 01                      (master: configuration OK)
30452000 82/0 c04.6 0005                   <- first calls go out at once, before the registry: error answer
30484000 2/0 a01.c 01005200                (registry)
30485000 82/0 c04.6 000501
30533000 52/0 276.c 01  30565000 52/0 d10.c 00..  30581000 52/0 cff.c 00
32181000 220.6 0005, 219.6 000500, 21b.6 000504, 21d.6 0005 0000 03 18 ... (24 points), 20e.6 00060005, 220.6 0006,
         204.6 0002/0003/0004 01, 210.6 0002 00 <UTF-16 "Ringstrasse">, 210.6 0003 00 "250", 210.6 0004 00 "m", 204.6 0001 01
```
trace log: `# most: 82/00 refused c04 (op 9, code 05)` then `# most: 82/00: refused for the picture buffer 5's size: the box stays`, then
`# most: 82/00 maneuver 1, 250 m`. Picture: texts yes (UTF-16 text coding is accepted and rendered correctly), arrow no.
Total from `most_trace` start to the last call: about 2.4 s board time (3 s of most_trace's own wait, then 15 calls 48 ms apart).

**C. Default (type 4)**: the first thing sent is ONE batch `82/0 300.0 c04600020005c0460003000501` (0x300 Set, op 0, two C04 records)
at board 29.170 s; the port/firmware never answers it. Trace log: `# most: 82/00: batch not answered in 3 s: type 0 from now on (kept)`
(printed inside most_trace's 3 s start-up wait, i.e. before the guidance), then `# most: 82/00: no answer for the picture buffer 5's size: the box stays`,
then the same 15 type 0 calls as B (starting 2.4 s board after the batch). No type 4 batch is sent for the picture after the fallback. State is kept in
`$CLUSTERHUD_HOME/state/most_tx_00` (a fresh home per run: a kept "0" would skip the probe next time). Picture identical to B (texts, no arrow).
So: type 4 goes out, is not answered (as the previous agent expected), falls back after 3 s, the picture follows about 2.5 s later. Overhead of
the default over the forced type 0: 3 s.

**D. Second maneuver**: roundabout exit 2 (`most_trace` maps it to junction=1, exit 2, 180 m "Hauptplatz"): 6 polygons (items 0-5, handle 5) of 4, 23, 11, 4, 14
and 5 points (kind 03), then `204`, texts as before. Picture D shows only a small piece; the large polygons are not drawn (see the emulator limit below).
Clear: works (E): after `-c` the back end sends `204 0001 00`, `220 0005`, `220 0006`, `20e 00050006`, three empty `210` and `204 0002 00`; HUD is back to the speed.
Bitmap: **no tool in tools/ sends a bitmap/junction picture** (`most_trace` only calls `show_guidance`; `most_clear`, `demo_nav`, `render_preview` do not use the
C05 path over the UDP link). Not tested; a bitmap would need a small driver program against `chs_backend_most.show_bitmap`, which I did not write.

## Why the arrow is missing: emulator limit, not (yet) a clusterhud defect

HMIEmu's family doc (`docs/families/mini-f5x-hud.md` sections 8.1 and 9) says: "A 7-point polygon is drawn; a 10-point one was not
(why not is not checked)" and lists "A 10-point polygon is not drawn" as an open item. clusterhud's arrow polygons have 24-27 points (right/left turn)
or 23/11/14 (roundabout). Test in run typeD2: a 7-point polygon sent by a throwaway script is drawn full size (picture D2); in run typeD3 only the 4/5-point
roundabout pieces show (picture D). The firmware accepted every 21D (no error in `inic.txt`). So whether the real F54 draws these shapes
(it does in the car, 1.5.x car-verified) cannot be judged here; the emulated HUD cannot show them. The set-up (22B, 200, ...) was not the cause: with the demo's full
set-up in place (B3) the big polygon is still not drawn.

## Findings in the clusterhud back end / harness observations

1. **No defect in call order, handles, text coding or framing was found**: handles 1-5 as the demo's; polygon header `handle, 0000, kind 03, count` equals the demo's
   (dialect f54); texts in UTF-16 (coding byte 00) are rendered correctly; 20E hide/show and the 220 clears are accepted. No crash.
2. **c04 (ImageGetSize) at start is refused / unanswered on this firmware**: type 0: `82/00 refused c04 (op 9, code 05)` (the size queries are sent at once, before the
   registry round trip, the firmware answers an error 05, also when the demo's set-up is in place (runs D2, E); cause not investigated; the queries are sent only once at open); type 4: unanswered batch.
   Consequence: always "the box stays" (35,15,85,65), harmless here.
3. **After the type 4 -> 0 fallback the two c04 queries are not sent again** (`tx_failed` empties the queue: `t->qn = 0`); in the type 4 run the log reads "no answer for the
   picture buffer 5's size" and `inic.txt` shows no plain c04 afterwards. Minor: the size is never learnt on a family that falls back.
4. **First calls go out before the network is up** (c04 at the same board millisecond as the master's A00 in B/C): with `CHS_MOST_MASTER=1` link_udp does not hold calls until
   the registry question has been answered. Only matters for the host link (the car's link is attached by the real MOST stack).
5. **The distance bar**: clusterhud sends no 227/204 for the bar when no bar handle is known (`map.bar` 0 on this terminal without a navigation set-up); after the demo set-up the
   demo's green bar stays visible next to the clusterhud picture (pictures B3, D, D2) until the clear (E hides frame 1, so it goes). Expected, not a bug.
6. Host-tool nits (not back end): `most_trace` in live mode prints no `00 t0 ...` call lines and buffers its log until exit; `tests/most/run.sh` deletes its real-renderer
   `most_trace`, so the file the header describes ("a variant with the real arrow renderer") must be built by hand (`scripts/build.sh` here; all helper scripts are in `scripts/`, they hard-code the scratchpad path `S`); `$CLUSTERHUD_HOME/prefs/*` files are not read by
   `most_trace` (only `family` and `-x` -> `most_tx`), so the "pref" route of the task is the `-x` switch.

## Not done / open

* The arrow with a real-size polygon cannot be seen on the emulated MINI HUD until HMIEmu draws polygons of more than ~9 points (its open item); then re-run `case.sh` (B) to compare.
* Bitmap (C05 / junction view 0x13) not tested (no tool).
* The 4.59.40 units were not tried (known not to draw guidance).
* Type 1 not tried (the port does not carry MOST High single calls).

## Addendum 2026-12-03: why the arrow did not draw (back-end agent, package D)

Runs in a private work dir (`<scratchpad>/most/emu/w1`, symlinks to the older units), one at a time, `run_live.sh ... 90000` under `wd.py 295`, probes
`ignition on` / `speed 80` under `wd.py 280`, `INIC_LOG=1`, then `most_trace_real -x 0 -t 80 mini-f5x-hud right 250 Ringstrasse` 30 s after the start
(prefs as files in `$CLUSTERHUD_HOME/prefs/`). Each run took 4 min 45 s wall. Nothing else of the emulator was running at the same time apart from these.

**Cause: the harness, not the back end.** HMIEmu's interface-chip stand-in (`hmiemu/ports/inic.py`) passes a message from the MOST port to the firmware as one
telegram unless `INIC_SEGMENT=<n>` is set; then it cuts it into MOST segments (TelID 1/2/3, byte 0 = TelCnt) as the car's MOST stack does for DSYSMOSTServer
(1.5.2 `send()` and our link_dsi hand over whole calls too). The emulated F54 carries out an unsegmented call of at most **50 data bytes** (the control-channel
page) and silently ignores a longer one. clusterhud's 24-point arrow is a 102-byte 21D: not drawn in runs B/C; drawn with `INIC_SEGMENT=45`.

| picture | run | 21D pieces (points) | HUD picture |
|---------|-----|---------------------|-------------|
| `F_type0_right250_segmented45_hud.png` | `INIC_SEGMENT=45`, nothing else changed | one, 24 points (102 bytes, 3 segments) | "Ringstrasse", "250 m", 81 km/h and a **white right-turn arrow** (stem up, bent to the right, arrow head pointing right), right of the texts. Full arrow. |
| `G7_..._points7_hud.png` | `prefs/hud_points` 7, unsegmented | 7, 7, 7, 5, 5, 3 | the same full right-turn arrow; pieces join without visible seams |
| `G8_..._points8_hud.png` | 8 | 8, 8, 5, 5, 6 | full arrow, same picture |
| `G9_..._points9_hud.png` | 9 | 9, 8, 5, 5, 5 | full arrow, same picture |
| `G10_..._points10_hud.png` | 10 (46 bytes) | 10, 9, 4, 5, 4 | full arrow, same picture (so HMIEmu's "10 points are not drawn" does not hold for these units/this path) |
| `G11b_..._points11_hud.png` | 11 (50 bytes) | 11, 9, 4, 5, 3 | full arrow, same picture |
| `G12_..._points12_hud.png` | 12 (54 bytes) | 12, 11, 5 | texts and only a **horizontal arrow pointing right** (shaft + head, pieces 2 and 3); the 12-point stem piece (54 bytes) is missing |
| `H2_..._convex_hud.png` | `prefs/hud_convex` | 12 pieces: 6, 7, 4, 3, 4, 3, 3, 3, 3, 3, 3, 3 (convex pieces, the bend's fan as triangles) | full arrow, same picture as F |
| `G11a_..._unit_stalled_hud.png`, `H1_..._convex_unit_stalled_hud.png` | first 11-point and first convex run | as above | **only "81 km/h"**: the emulated unit stalled ~1 s after the polygons (ARM timer fired ~25,800 times instead of ~86,000, firmware stopped answering at block ~9.4 M; every call had been delivered). Not reproducible: the repeats (G11b, H2) draw normally, and the suspect triangle (43,32)(52,35)(49,36) sent alone after a normal picture (run rtri) did not stall it. Treated as an emulator stall, not a polygon problem. |

Limit found: **11 points (50 data bytes) per unsegmented call; 12 do not draw**; with segmentation the 24-point (102-byte) polygon draws. The car takes
the 96-point polygons of 1.5.2 (car-verified), i.e. its MOST stack segments. So the profile's `poly_points_ctrl` 96 stays for mini-f5x-hud; no FAMILIES.md change.
`hud_points <n>` (3..98) remains as a test pref.

**The recipe now needs `INIC_SEGMENT=45`** on the run (exported before `run_live.sh`). Without it any call above 50 bytes (arrows, long texts, bitmaps) is lost.

Other checks in these runs:
* C04 now goes after the registry round trip (`52/0 cff.c 00` at block 6835000, `82/0 c04.6 0005` at 6836000; before, C04 went out with the A00). It is still
  answered with error 05 (both forms, `0005` and `000501`): this unit, without the navigation's CreateInstance of handle 5, has no size for it. The box stays (harmless).
* The type 4 default run with segmentation is below (run rt4seg).
* All runs: the processes ended with their run (watchdogs), `ps` shows no qemu-system-arm / frrun / probe left.
* `I_type4_default_right250_segmented45_hud.png` (run rt4seg, default type 4, `INIC_SEGMENT=45`): the probation batch (the two C04 as `0x300` records) goes after
  CFF and is not answered; after 3 s the log reads "batch not answered in 3 s: type 0 from now on (kept)", both C04 are asked again on type 0 (error 05 as
  above), then the 24-point arrow goes as one type 0 call. Picture: identical to F (texts, 81 km/h, full white right-turn arrow). The fallback is written to the
  kept state, so the next start begins on type 0 without the 3 s wait (unit test `t_measure_order`).

## Run J: the drawing contract (2026-12-03)

Same recipe as F (older units of `~/.hmiemu-dev/w6wb/mini-f5x-hud` through symlinks in a private work dir, `INIC_SEGMENT=45` exported, every process
under `scripts/wd.py`: run 295 s, probes 280 s, trace 140 s; scripts `scripts/case_drawing.sh`, `scripts/run_mini_w.sh`). The back end no longer draws:
`tools/most_trace -x 0 mini-f5x-hud right 250 Ringstrasse` reads `area_info` (120x72 buffer, arrow box (35,15) 50x50, 96 points on type 0, flags 5,
texts road/distance/unit, no bar, 1200 ms a drawing), builds the drawing with `chsd_guidance` (src/draw) and hands it to `show_drawing`. The back end fitted it
(src/render `chs_fit_drawing`) and sent: `220:0005`, `219:000500`, `21b:000504`, one 24-point `21d` into buffer 5, `20e:00060005`, `220:0006`, `204` for
the three texts, `210` "Ringstrasse" / "250" / "m", `204:000101`.

| picture | run | HUD picture |
|---------|-----|-------------|
| `J_drawing_right250_hud.png` | drawing contract, type 0, `INIC_SEGMENT=45` | "Ringstrasse", "250 m", 81 km/h and the full white right-turn arrow (stem up, bent right, head pointing right) right of the texts. Identical to F. |

`ps` after the run: no qemu-system-arm / frrun / probe / inic_server left.
