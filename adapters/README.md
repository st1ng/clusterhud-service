# Adapters

An adapter is the small piece of an app that turns the app's own data into clusterhud content (`struct chs_guidance`, a `struct chs_drawing` made with the helper library or the app's own renderer, pictures, video). It lives in the app's repository, not here: the app knows its data, clusterhud knows the car. How to write one: `docs/INTEGRATION.md`.

| App | Adapter | Status |
|---|---|---|
| iDriveDeck ShiftDeck (RPM, shift indication, speed) | in a fork of iDriveDeck, branch `clusterhud-shiftdeck`: `source/native/src/workers/shift_hud.c` (claims, drawing, pacing) and `source/native/src/common/clusterhud_bind.c` (`dlopen` of `libclusterhud.so`), documented in `source/docs/CLUSTERHUD.md`. A `SIDE` drawing of its own text lines on both displays, urgent at the shift target; runs only when the service is installed. | Experimental. Host-tested against a stand-in library and against the real service with the `null` back end (`out/host/libclusterhud.so`); never run on a head unit or a car; the QNX build of the worker needs iDriveDeck's licensed toolchain and was not compiled. |
| nbtevo-carplay-advanced (CarPlay turn-by-turn, iAP2 route guidance) | in that project: branch `clusterhud-client`, `src/rgchs.c` (the mapping `rgchs_map` and a worker thread), built as `librghook-chs.so`, installed with `carplay-advanced.sh install --hud --cluster chs`. The client library is compiled in from a clusterhud checkout (`CLUSTERHUD_SRC`), nothing is copied. | Experimental. Mapping and the whole path through the service's `null` back end are tested on a computer; never run on a head unit or a car. HUD-only install only (the full plugin would draw on MOST as well). |

## Planned

| App | Kind | Notes |
|---|---|---|
| Android Auto projection (NBT-AAD) | guidance, picture-in-picture video | `chs_from_android_auto` and `chs_from_androidx` exist in the library; the app's maintainers decide the adapter. |
| Other iDriveDeck gauges (BoostDeck, WarmDeck) | drawing | as ShiftDeck above: one session in the worker that reads the values. |
| CarPlay video (AirPlay stream) | video into `MAP` | after the guidance adapter is confirmed on a car. |

Adapters of other projects can be listed here by a pull request: name, where the code is, what it sends, how far it is tested.
