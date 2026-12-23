# Navigation layouts

Frame and buffer assignments for native navigation layouts. See [FAMILIES.md](FAMILIES.md) for transport, firmware capabilities and hardware-specific limitations, and [HUD_COLOURS.md](HUD_COLOURS.md) for the colour tables.

## BMW F48 Continental 6WA, L7 HUD (KOMBI-CT_M_01)

Based on `KOMBI-CT_M_01-KOMBI` SWFL `0000110C_002_109_197` (identified in the BMW F056 KIS database), native NBT Evo navigation and MOST captures from 21 December 2026. The terminal is `82/00` at address `0x0101`. All handles below are decimal. Runtime handles should be learned from the terminal where available.

### Top frames and buffers

| Layout | TopFrame handle | Street | Distance | Unit | Main picture | Route overlay | Lanes | Bar |
|---|---:|---:|---:|---:|---|---|---|---:|
| TopFrame1 (normal guidance) | 1 | 2 | 3 | 4 | 5/6 | 7/8 | 9/10 | 22 |
| TopFrame2 (far guidance) | 11 | | 12 | 13 | 14/15 | | | |
| TopFrame3 (bitmap junction view) | 16 | | 17 | 18 | 19/20 | | | 21 |

TopFrame1 also has optional CCP handle 23. Picture, route overlay and lane pairs are double-buffered independently. The native sender stages the hidden buffer, swaps visibility using `0x20E` and clears the old buffer using `0x220`.

### Native navigation presentations

| Presentation | Active frame | Picture buffers | Distance/unit | Bar | Lane guidance |
|---|---:|---|---|---|---|
| Far view (hollow direction arrow, right-hand maneuver inset) | 11 | 14/15 | 12/13 | Hidden | None |
| Intermediate approach (hollow arrow, inset closer to arrow tip) | 1 | 5/6 | 3/4 | Hidden | 9/10 when available |
| Close-up polygonal junction | 1 | 5/6 + 7/8 | 3/4 | 22 | 9/10 when available |
| Roundabout | 1 | 5/6 + 7/8 | 3/4 | 22 | 9/10 when available |
| Bitmap exit view | 16 | 19/20 | 17/18 | 21 | None |

The far inset depicts the maneuver whose distance is displayed. The intermediate approach can appear with or without lanes. Bar visibility is independently controlled; the bar column lists typical observed states. The bar replaces the vehicle speed-unit label while the numerical vehicle speed and maneuver distance/unit remain visible. The native distance thresholds are unresolved.

### Guidance drawing box (local MOST coordinates)

The L7 artwork uses a 72x72 design canvas. All 28 native roundabout overlay snapshots match the eight primitives of their selected L7 XVP group exactly after translation to centre (60,36). This establishes the nominal F48 guidance artwork box **(24,0)-(96,72)** in local MOST coordinates. The 126x77 picture cell for handle 5 is now car-verified by ImageGetSize in all three saved 23 December parked collections. The other picture and overlay dimensions remain firmware candidates. Clipping and complex junction geometry can extend beyond the nominal artwork box.

| Element | Local coordinates | Evidence |
|---|---|---|
| L7 maneuver artwork box | (24,0)-(96,72), 72x72 | 28 exact native roundabout overlay matches and L7 recipe canvas |
| Far hollow arrow | Outer bounds approximately x43..75, y24..68; centreline near x59 | Native captured polygons |
| Far maneuver inset | Left-turn example x68..86, y1..19; roundabout centre (84,11) | Native capture on 14/15 |
| Intermediate approach inset | Same left-turn example x44..62, y1..19; roundabout centre (60,11) | Exact -24 X translation on 5/6 |
| Lane strip | Captured two-lane strip x46..136, y74..89 in terminal coordinates, centred near x91 | Five lane snapshots on 9/10 |

The generic 6WA guidance box (70,20)-(170,120) applies to a larger buffer. For an F48 L7 test use the nominal local box above. Exact live cell dimensions and clipping limits remain to be verified.

### Text encoding

The F48 KOMBI TextSet handler (`0x4233939A`, MOST 0x210) reads the encoding byte after the two-byte handle. Encoding 0x00 reads big-endian 16-bit code units ending in 0x0000. Encoding 0x01 calls `0x4234321C`, which converts each byte directly to the same Unicode code point (Latin-1 mapping), ending at a zero byte. This path does not remap the eight ISO-8859-15 substitutions. Other encoding values follow the 16-bit branch, so UTF-8 is unsupported by this decoder. Prefer UTF-16BE (0x00) for multilingual street names. The capture's three-byte TextSet acknowledgements omit the original encoding and text; TF3 text rendering remains unverified.

### Placement and object dimensions

The coded L7 HUD resolution is 184x89; the firmware advertises terminal dimensions of 184x94. The following scene coordinates belong to the decoded KOMBI layout. They are in the firmware scene coordinate space, which differs from the local drawing coordinates sent over MOST. The December 21 captures contain no size replies, but 23 December parked startup confirmed handle 5 size 126x77. Scene positions and other cell sizes still need runtime verification.

| Object | Handle | Scene position (x,y) | Size (w x h) | Evidence |
|---|---|---|---|---|
| TopFrame1 | 1 | (158,0); lower region (158,22) | 250x116; lower region 250x94 | Decoded containers, frame binding unverified |
| ComingStreet | 2 | (158,0) | 250x22 | Reconstructed street band; text bounds unknown |
| Distance / Unit | 3/4 | Left of maneuver with bar shown | Unknown | Routing confirmed; visual observation |
| GuidingIcon | 5/6 | (250,22) | 126x77 | Handle 5 car-verified; handle 6 and position candidate, scene records 85/86 |
| DecreasingArrow | 7/8 | (250,22) | 126x77 | Candidate; scene records 82/83 |
| LaneGuidance | 9/10 | (224,99) | 184x17 | Candidate; scene records 88/89 in container 87 |
| TopFrame2 | 11 | Unknown | Unknown | Parent handle confirmed |
| Distance2 / Unit2 | 12/13 | Unknown | Unknown | Routing confirmed; scene 101 record 112 at (152,30), 107x30 remains unbound |
| GuidingIcon2 | 14/15 | Unknown | Unknown | Shared 126x77 size is a trial assumption |
| TopFrame3 | 16 | Unknown | Unknown | Bitmap frame confirmed |
| Distance3 / Unit3 | 17/18 | Visually same position as TopFrame1 distance | Unknown | Handles acknowledged; rendering path and bounds unresolved |
| JunctionView | 19/20 | (250,22) | 126x77 | Candidate; scene records 91/92 in container 90 |
| Bargraph3 | 21 | (158,62) | 14x54 | Candidate; bars overlap in scene records 80/94 |
| Bargraph | 22 | (158,62) | 14x54 | Candidate; normal bar photo consistent |
| CCP | 23 | Unknown | Unknown | Scene record 81 (297,77), 39x39 remains unassigned |

The F48 captures confirm the handle roles and presentation transitions. Exact placement needs runtime object binding or a size/placement probe. Other 6WA models and L6 HUDs may use different layouts.

23 December parked verification: handle 5 returned 126x77, registry 82/00 was at 0101, 82/02 address was 0000. The prototype's generic fitted 53x53 box (36,16)-(89,69) is separate from the native L7 artwork box above. The parked logs also show successful outgoing UTF-16BE TextSet and acknowledgements for ordinary text fields. The other 22 handles still need the full size/placement survey.
