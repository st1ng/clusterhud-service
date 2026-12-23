# Polygon colours on each cluster and HUD

> In clusterhud: copied from nbtevo-carplay-advanced (docs/HUD_COLOURS.md, tools/hud_colours.py). "The plugin" below is that
> app. The family profiles (src/profile/) for supported units carry these tables as `chs_area_info.palette_day` / `palette_night` (0x00RRGGBB;
> transparent entries carry `CHS_COLOUR_TRANSPARENT`, colours never measured `CHS_COLOUR_UNKNOWN`; real black is 0) and `tone_day` / `tone_night`; `tools/check_profiles.py` checks them against `tools/hud_colours.py`.
> The F48 `KOMBI-CT_M_01` tables are static research data pending runtime verification.
> A 6WB reports table 0, marked guessed: which table a car uses is the cluster's coding. See docs/FAMILIES.md, rows "Colour table".

The plugin draws its turn-by-turn pictures with the MOST HUD terminal (82/00, and 82/02 for a 6WB's HUD). It never sends a colour,
only an **index**: ImageSetFillColor 0x21B (and ImageSetLineColor 0x218) take `[handle u16][index u8]`, and every polygon added
after it (AddPolygon 0x21D) is drawn in that index's colour. The colour belongs to the cluster: each unit has its own table, which
can change with day and night and with coding. This page lists every table we have read, so a colour choice can be checked for
every car before it ships.

![Colour per index, day and night, for each unit](hud-colours.svg)

The chart and the tables below come from `tools/hud_colours.py` (`python3 tools/hud_colours.py` writes the SVG, `--text` prints
the tables).

## What the plugin sends

| Index | Use (`src/hud.h`) |
|---|---|
| 4 | the route: every picture's main colour (`kFill`, as the BMW navigation does) |
| 3 | the context tone: the roads you do not take at a junction or roundabout (`g_fillDim`; `hud_mono` makes it 4) |
| 5 / 3 / 9 | the effect colour for **Fill toward the turn** and **Blink near the turn** (menu HUD effects > Effect colour: Orange / Grey / Black, file `hud_colour`; default 5). On a 6WB, Orange is sent as 11 (1.5.2, `fxColour`), and to the 6WB's HUD (82/02) as 6 at night and while the HMI has not said day or night (`hudFill`) |

Up to 1.5.1 the third option was White (4). That is the route's own index on every unit, so the effect drew the route colour over
the route and never showed. A `hud_colour` of 4 left from then counts as Black (9).

## Summary per unit

What the route (4), the context tone (3) and each effect colour look like. "Same as route" means the effect cannot be seen.

| Unit | Mode | Route 4 | Tone 3 | Orange 5 | Orange as sent since 1.5.2 | Grey 3 | Black 9 | White 4 (up to 1.5.1) |
|---|---|---|---|---|---|---|---|---|
| BMW 6WB cluster, table 0 | day | white | dark brown | orange, clear | 11: orange, clear | dark brown, clear | erases | same as route |
| | night | orange | dark brown | **same as route** | 11: dark orange, visible | dark brown, looks erased | erases | same as route |
| BMW 6WB cluster, table 1 | day | white | dark grey | light grey, weak | 11: orange, clear | dark grey, clear | erases | same as route |
| | night | orange | dark brown | dark orange, visible | 11: dark orange, the same | dark brown, looks erased | erases | same as route |
| BMW 6WB cluster, table 2 | day | white | dark grey | dark orange, clear | 11: orange, clear | dark grey, clear | erases | same as route |
| | night | orange | dark brown | dark orange, visible | 11: dark orange, the same | dark brown, looks erased | erases | same as route |
| BMW 6WB HUD, table 0 | day | white | dark brown (faint) | orange, clear | 11: orange, clear | dark brown, faint | erases | same as route |
| | night | orange FC5C00 | dark brown (faint) | FC4400, **almost the same** | 6: dark orange C43800, visible | dark brown, faint | erases | same as route |
| BMW 6WB HUD, tables 1, 2 | night | orange FC5C00 | dark brown | | 6: white, clear | | | |
| BMW F48 6WA HUD (KOMBI-CT_M_01), table 0 | day* | white | dark brown | orange | 5 | dark brown | erases | same as route |
| | night* | orange | dark brown | **same as route** | 5 | dark brown | erases | same as route |
| BMW F48 6WA HUD (KOMBI-CT_M_01), table 1 | day* | white | dark grey | light grey | 5 | dark grey | erases | same as route |
| | night* | orange | dark brown | **same as route** | 5 | dark brown | erases | same as route |
| BMW F48 6WA HUD (KOMBI-CT_M_01), table 2 | day* | white | dark grey | dark orange | 5 | dark grey | erases | same as route |
| | night* | orange | dark brown | dark orange | 5 | dark brown | erases | same as route |
| MINI F5x 6WA HUD (classic) | day | white | grey | green, clear | 5 | grey, clear | erases | same as route |
| | night | white | grey | orange, clear | 5 | grey, clear | erases | same as route |
| MINI digital cluster and HUD | both | white | dark grey | green, clear | 5 | dark grey, clear | erases | same as route |

* F48 day/night labels and RGB channel order are inferred from the firmware; visual contrast has yet to be checked on the car.

"Erases": black on the black display, so the filled part disappears and the arrow seems to shrink toward the turn; on a HUD
black is not lit at all. It shows on every unit, but the picture loses its shape while the fill runs (a roundabout loses its
entry). On a 6WB at night dark brown 481400 does much the same: next to the orange arrow it reads as black, so the filled part
seems to vanish (seen in HMIEmu, 2026-12-03). That is why the 6WB rule above uses dark orange and not Grey or Black.

What follows from this:

- **Orange (5) fails on the BMW 6WB at night.** On table 0 the cluster draws 4 and 5 in the same orange (FC4400). On tables 1 and 2
  it draws 5 slightly darker (C43800), which is how issue #54's F34 looked ("almost the same" at night). The 6WB's HUD is the
  same story with FC5C00 against FC4400. Since 1.5.2 the plugin sends 11 on a 6WB: orange FC4400 by day and dark orange C43800 at
  night on all three cluster tables, which also fixes table 1 by day (5 is light grey there).
- **At night a 6WB has only four colours**: orange FC4400, dark orange C43800, dark brown 481400 and black (table 2 also white,
  index 6). The arrow is orange; brown and black make the filled part look gone, so dark orange is the only fill that keeps the
  arrow whole. On tables 1 and 2 that is the same shade 5 already gave at night: those cars gain the clean picture (no outlines),
  not a stronger contrast.
- **On the 6WB's HUD 11 is the route's own orange at night** (FC5C00). The copies to 82/02 (car type 6WB cluster + HUD) and the
  HUD-only car type send 6 there at night: dark orange on table 0, white on tables 1 and 2.
- **Grey (3) shows on every unit, day and night**, but it is the context tone too, so on a roundabout the filled part and the
  roads not taken get the same colour. On a head-up display dark colours are faint: the HUD projects light, and black is no light.
- On the MINI units **5 is green by day**, not orange: the menu's "Orange" is only orange at night there (car report 2026-11-18,
  confirmed in the firmware).
- By day on a 6WB, 11 is orange on all three tables; 3 is clear on all three.

## BMW 6WB (KOMBI-FPK_BO03)

Graphics unit: MIPS (Toshiba Capricorn, VxWorks), software 006_041_000 (unit 03C3). Read in the code and checked in HMIEmu
(family `bmw-6wb`) by drawing a test chart of twelve squares and logging the colour the firmware hands the polygon renderer.

**Cluster display (82/00).** `HmiNavi_SetDayNightMode` looks the index up in a `u32[72]` table at 0x803B7C50:
`day = t[index*3 + table]`, `night = t[36 + index*3 + table]`; an index of 12 or more is taken as 10. The result is an entry of the
ARGB palette at 0x8033EA90 (16 colours: 0 black, 9 and C FC4400, A C43800, D 481400, E transparent, F FCFCFC, ...). The pair is
stored with the item (`HmiGraph_SetFillColor`) and copied to every polygon (+0x1A0 day, +0x1A4 night);
`HmiGraphDraw_NaviItemPool_GetItemFillColor` takes the night one while the word at 0x809D1508 is 1.

**Which table.** Navigation coding, block 3000 byte 0x20 (`NaviColorTable`, read by `HMI_Navi_C_CDBus_Blk3000`): 1 -> table 1,
2 -> table 2, 3 -> table 0; 0 is logged as "NaviColorTable value is unknown" and gives table 0. Blank coding (the emulated unit)
gives table 0. In the coding data the value is 2 bits of the cluster coding (9C8), block 3000 byte 42, mask 0x06 (an installer app can read it
there; clusterhud's pref `navi_color_table` carries it). Nothing else writes that byte: the table does not depend on the hardware variant, the chosen display design or
the time of day, only on the cluster's coding, which a coding tool can change. Which value real cars carry is not known (the coding data in PSdZ is encrypted). Issue #54's F34 showed the effect
colour as a slightly different orange at night, so that car is most likely on table 1 or 2.

**Head-up display (82/02).** The HUD has its own table at 0x803B8B38 (`HmiNaviHud_*`), the same layout and the same coding
byte, over a 32-colour palette (entries 0x10 to 0x1F: FC9000, FF00FF, 000000, 787878, C0D8E8, 586878, 9CA4AC, 505860, 0CFC18,
FC5C00, 781C00, D43C00, FC0000, transparent, FCFCFC, FCB400).

**Day and night.** `HmiNavi_SetDayNightMode` / `HmiNaviHud_SetDayNightMode` -> `HmiGraph_SwitchNaviDayNight`; the cluster's design
night mode comes from the function processor (RTE message to `HMI_Design_C_NightMode`). Forced in HMIEmu with
`--poke-at 801345B0:809D1508=01000000 --poke-at 801205F8:805C0A75=01`; the table with `--poke-at 800784E4:80FB1490=0<n>`.

**Checked.** Cluster: indices 0..7 and 9..12 on all three tables, day and night (index 8 only read in the code). HUD: indices
0, 1, 2, 4, 5, 12 and 31 on table 0, day and night. Index 31 and 12 draw nothing, as 10.

**Polygon kinds.** A kind-2 polygon (the closed outline the plugin sent up to 1.5.1) is drawn as a filled polygon in fixed grey
9C9C9C, whatever the index; only kind 3 takes the colour above (see AGENTS.md, issue #54).

## BMW F48 Continental 6WA (KOMBI-CT_M_01, HUD 82/00)

Read statically in SWFL `0000110C_002_109_197` from an F48 with the 184 x 89 L7 HUD. BMW F056 KIS identifies this exact software as
`KOMBI-CT_M_01-KOMBI` (Kombiinstrument Mid (Conti)), Application GSS HUD. Native MOST guidance captures on that car
confirm the 82/00 terminal and use of indices 2 through 6 and 10 in navigation polygons. No colour chart has been run in HMIEmu or on the car.

**Table.** Function `0x42339072` reads a 12 x 6 byte table at `0x42376538`, selecting `t[index * 6 + mode]` as the active
colour ID and keeping both members of the selected pair. Indices 12 and above fall back to 10. The fill and stroke setters
(`0x423324EC` and `0x42332514`) both load a 32-bit word from `0x42371794 + 4 * colourID` and store the active colour and
both alternatives on the render object. The relevant packed words are below. The inferred representation is `0xRRGGBBAA`
(little-endian memory bytes A, B, G, R). Opaque white, orange and transparent entries support this interpretation.

| Internal colour ID | Packed word |
|---:|---|
| 0 | 000000FF |
| 5 | ACB8C4FF |
| 6 | 282C30FF |
| 9 | FC3800FF |
| 10 | B02800FF |
| 12 | FC3800FF |
| 13 | 381000FF |
| 14 | 07070800 (transparent) |
| 15 | FCFCFCFF |

**Which table.** Selector `0x42339FCA` reads bits 7:6 of `0x43562A62` and a separate state word at `0x43562A20`.
Bits 00 select modes 0/1, bits 10 select 4/5, and bits 01 or 11 select 2/3. A nonzero state selects the odd mode.
The F48 has KOMBI coding `navicolor_table = farwelt_id5` (raw 02). This is consistent with table 2 if the raw field is
packed directly into those upper bits. The coding-field writer remains to be established.

**Day and night.** The even modes give white index 4 and the odd modes give orange index 4 in all three tables,
consistent with day and night respectively. The state-word producer and downstream channel unpacking remain to be verified.
The full six palettes are included in the chart above and in `tools/hud_colours.py` as `BMW_F48_6WA`.

**Effect colour.** Index 5 is dark orange B02800 in both modes of table 2 and provides a different renderer colour from the route.
Index 11 equals the route at night in every table. The 6WB cluster's index-11 night effect strategy would therefore offer no contrast
on this F48. These findings are documentation data pending runtime profile integration and visual verification.

## MINI F5x KOMBI-MINI_M (option 6WA, F54 to F60)

ARM graphics unit 23c8, read in 010_002_000 and 010_005_001 (same table, same colours). Read in the code; the night column agrees
with a car measurement on an F54 for indices 1 to 11 (`tools/hud_probe.sh colours`, 2026-11-13). Not drawn in HMIEmu for this page.

**Table.** The colour function (0x3F2300 in 010_002_000) takes `t[index*4 + mode]` from a `u32[48]` table at 0x5319C0 and turns
it into an ARGB colour from a palette at 0x53449C. An index of 12 or more is taken as 10 (transparent). Mode: 0 classic day,
1 classic night, 2 "ID5" day, 3 "ID5" night (names from the palette's enum: `HUD_*` and `ID5_*`).

**Which design.** The function processor's coding byte 0x55 bits 1..0 (copied into display-model section 0x1F7, byte 7): 1 ->
classic, anything else -> ID5. The emulated unit (built-in default coding) is classic, and the F54's night measurement matches
only the classic column, so classic is what these cars use.

**Day and night.** Byte 0x66C727, set by the HMI events evDesign_Night / evDesign_Day. Each object keeps its day and night colours,
so the cluster swaps them itself when the mode changes; the navigation does not send them again.

**Where it draws.** Only on the HUD (the navigation planes of the HUD picture); the cluster display gets no terminal drawing.
Only the handles of the guiding icon, the decreasing arrow and the lane guidance (5..10, 14, 15) take a colour.

**Open.** The car showed index 0 as white and 12..31 as orange, where the firmware we read draws nothing. The car may run another
version, or a transparent square left the previous picture visible. The plugin does not use these indices.

## MINI digital cluster (unit 6690)

Software 008_000_000. Read in the code and checked in HMIEmu (family `mini-digital`, instrument display by day, indices 0..12 and
255, line colours 2 and 11).

**One map for everything.** The colour lookup (0xBED7E) can pick one of eight tables (instrument display or HUD, day or night, two
coding variants), but all eight hold the same bytes (`ff ff 00 01 02 00 02 02 02 03 05 04`) and the four palettes behind them hold
the same colours: green 64F000, grey 434343, white FCFCFC, black, orange FC5C00, transparent. An index below 2 or above 11 gives the
default colour, white FCFCFC. So day, night, display and coding change nothing on this version.

**Both displays.** 0x218 and 0x21B are written into the instrument display's and the HUD's handle tables alike, whichever display
signal 0x267 selects. AddPolygon copies the colours when it is called, so the colour must be set before the polygon.

## Units not covered

- **BMW F2x/F3x 6WA (KOMBI-CT_M_01, _02, Continental).** No MediaLB driver, MOST stack or FBlock was found in its software, so we
  could not find which unit serves the MOST terminal in those cars with a HUD (F20, F25, F3x reports). The F48 `KOMBI-CT_M_01` palette is documented above; the corresponding F2x/F3x firmware versions and `KOMBI-CT_M_02` remain to be established.
- **HUD-03 (F07, F10, F12, F13, F25).** The HUD control unit draws no picture: the cluster renders it.
- **G-series KOMBI (Ethernet, SOME/IP).** Gets the maneuver as data and draws it in its own colours; there is no colour index.

## Where the work is

Firmware research is performed outside this repository, using static analysis and HMIEmu where supported. The colour tables above
are the only firmware data included here.
