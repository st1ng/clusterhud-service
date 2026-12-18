# Wire protocol, version 1

Client ↔ service. The C definitions are `src/proto/chs_wire.h` (messages) and `include/clusterhud.h` (payload structs); this file says what they mean. An app may speak this directly instead of linking the library.

## Transport

- UDP on 127.0.0.1. Service port **42890** (`CHS_PORT`; environment `CHS_PORT` overrides it on a computer). A client uses any port; the service answers to the sender's address.
- One datagram = `struct chs_hdr` + one payload struct, at most 1400 bytes. Little endian, structs as laid out in the headers (no implicit padding).
- Datagrams with a wrong magic, version 0, or a wrong size for their type are dropped silently. A version above the service's is answered `ACK {CHS_E_ABI}`.
- At most 8 sessions; a ninth HELLO gets `ACK {CHS_E_NOT_ALLOWED}`.
- Bulk data (pictures, video units) travels in shared files, see below.

## Header

| Field | Meaning |
|---|---|
| `magic` | `0x31534843` |
| `version` | 1 |
| `type` | `CHS_M_*` |
| `session` | 0 in HELLO, afterwards the value from WELCOME |
| `seq` | sender's counter. An answer repeats the request's `seq` |

## Session

| Client sends | Service answers | Notes |
|---|---|---|
| `HELLO {app, abi, pid}` | `WELCOME {epoch, lease_ms, abi}` or `ACK {CHS_E_ABI}` | One session per (address, app). A repeated HELLO from the same address returns the same session |
| `BEAT` | `ACK {CHS_OK, epoch}` | Sent by the library every 1000 ms when nothing else was sent |
| `BYE` | – | Releases everything of the session at once |

- **Lease:** 3000 ms without any datagram from a session drops it and releases its areas. If its `pid` no longer exists the service drops it at once (checked once a second).
- **Epoch:** the service's start time in seconds. Every ACK, WELCOME and EVENT carries it. A client that sees a new epoch, or `ACK {CHS_E_NOSVC}` for an unknown session, sends HELLO again, then resends its claims and latest content, and reports `CHS_EV_RESTARTED`.
- **Stale senders:** content, RELEASE and BYE are applied only to the session in the header. A datagram for a dropped session gets `ACK {CHS_E_NOSVC}` and changes nothing – a late message from a former owner can never clear the current owner's picture.

## Requests

Every request below is answered with `ACK {code}` unless another answer is named. The library treats a missing answer after 500 ms as lost and resends state, not the datagram.

| Type | Payload | Answer | Notes |
|---|---|---|---|
| `CLAIM` | `chs_m_where` (display, area, kinds, flags) | ACK | A second claim for the same area replaces the first |
| `RELEASE` | `chs_m_where` (display, area) | ACK | |
| `URGENT` | `chs_m_where` (display, area, level, ms) | ACK | `ms` is cut to 15000 |
| `GUIDANCE` | `chs_guidance` | ACK | Latest wins. Needs no claim: with none it is ranking data only |
| `DRAW` | `chs_m_draw` | ACK (`CHS_E_TOO_BIG` / `UNSUPPORTED` carry `limit`) | The `chs_drawing` is in the shared file `…-<display><area>d`; `remove` = 1 takes the drawing down. Latest wins: one drawing may wait while one goes out |
| `BITMAP` | `chs_m_bitmap` | ACK (`CHS_E_TOO_BIG` carries `limit`) | Bytes in the shared file |
| `VIDEO` | `chs_m_video` | ACK | Bytes in the shared file |
| `CAPS_REQ` | none | `CAPS {chs_caps}` | Works with session 0 |
| `AREA_REQ` | `chs_m_where` | `AREA {chs_m_area}` | Works with session 0 |
| `PROBE_REQ` | `chs_m_where` | `PROBE {chs_m_probe}`, once with `final` 0 (profile figures) and, if the unit can be asked, again with `final` 1 | Works with session 0 |
| `PREF_GET` | `chs_m_pref` (key) | `PREF {chs_m_pref}` | Empty value = not set |
| `PREF_SET` | `chs_m_pref` | ACK | Empty value removes the switch. Key: `[a-z0-9_-]{1,31}` |
| `SEEN` | `chs_m_seen` | none | Works with session 0. MOST messages another process saw: see "Factory signs" below |

Content sent for an area the session does not own now is kept and returns `CHS_OK`; ownership is told by events. Content for an area never claimed returns `CHS_E_NO_CLAIM`.

## Factory signs (`SEEN`)

On a MOST unit the service is a DSI client of its own, and a DSI client receives only the messages addressed to it. BMW's own output is recognised from traffic between *other* clients and the cluster (another client's picture calls, HUDSelection status, the navigation's set-up answers; `ARCHITECTURE.md`, most-hudterm), so over DSI the service never sees it: in the MINI F54 (2026-12-09) BMW's arrow drew over ours and the HUD then stayed blank. The HMI process does see all of that traffic, and an HMI plugin forwards it with `SEEN` (nbtevo-carplay-advanced `src/hudseen.h` does this with the installer's cluster `chs`).

- **Datagram:** header (`type` 16, `session` 0, `seq` the sender's counter) + `struct chs_m_seen`, 424 bytes: `count` (records used, at most 8; more are cut to 8), `dropped` (records the sender left out since its previous datagram), then 8 `struct chs_seen_rec` of 52 bytes; records past `count` are zero.
- **Record:** `src`, `dst` (MOST device addresses as the sender saw them), `fb`, `inst`, `op`, `fkt`, `n` (bytes in `d`, at most 32), `age_ms` (how long it waited at the sender), `full` (bytes of the whole data), `hash` (FNV-1a 32, basis 2166136261, prime 16777619, over the **whole** data, not only `d`), `d` (the first `n` data bytes).
- **Not answered**, not even with an error ACK for a bad record: the sender is the HMI's DSI thread, which never reads. A wrong size is dropped as for any datagram. An unknown session in the header gets `ACK {CHS_E_NOSVC}` as for any request; send 0.
- **What to forward** (HUDTerminal 0x82 unless said; "drawing" = functions 0x200-0x22B and 0xC03-0xC09):
  - the cluster's ResultAck (op 0xD) to another client for a drawing function. This is what the HMI sees of BMW's navigation: in every car log its client saw only messages from the bus, the cluster's answers (`0101>201f ... op d`, the navigation's client on the F06, issue #28), never a call another client of the same unit sent. One answer stands for one call, so the service counts them as it counts calls;
  - another client's drawing calls themselves (op ≤ 8), except the sender's own, should a unit deliver them;
  - HUDSelection status (0xC01, op 0xC) from anyone but the sender;
  - CarPlay's night mode (24/70 0xCD7).

  Only normal messages (not the send status of one of the sender's own). Answers to the service itself come along (`dst` = its device): it ignores them as signs (it has them over its own link). So do copies of answers to the service's own calls sent to other devices (MINI F54: 0x204 / 0x219 / 0x21B to 201f, data equal to the call's) and, where a unit shows them, the service's own calls: the service recognises both by function, length and hash and drops them, which is why the hash covers the whole data.
- **Rate:** whatever the sender likes; nbtevo-carplay-advanced sends a datagram when 8 records wait or the oldest has waited 100 ms, at most one per 50 ms, and counts the rest in `dropped`. The factory logic needs 4 picture calls within 3 s to start and any further call to hold, so dropping some is harmless.
- **What the service does:** each record goes to every back end with a `seen()` hook (`backend.h`); most-hudterm runs it through the same path as its own link's messages, without counting answers to its own calls (those come over its own link), and counts a forwarded answer to another client's drawing call as that client's call (factory signs 1 and 2: the navigation's burst, cover). Once its own link has delivered another client's drawing call (a link that sees everything, such as HMIEmu's UDP port), forwarded records are ignored, or every call would count twice. Without a session the service still exits 60 s after its last app; records sent then go nowhere, which is fine.

## Events

`EVENT {chs_event, epoch}`, sent to the sessions concerned, not acknowledged. A lost event is recovered by the state the next ACK-less poll reads from `CAPS` (owner per area); the library asks `CAPS_REQ` after `CAPS_CHANGED` and once every 5 s.

| Event | Sent to | `detail` |
|---|---|---|
| `OWNED` | the new owner of display/area | kinds shown |
| `PREEMPTED` | the session that lost the area | 0; `app` = the new owner, `"bmw"` for covering by factory |
| `RESUMED` | a session shown again | kinds shown |
| `FACTORY` | every session with a claim on the display | 1 begin, 0 end |
| `CAPS_CHANGED` | every session | low 8 bits of the new generation |
| `REFUSED` | the sender | `-(CHS_E_*)` for content refused after its ACK (e.g. the unit answered with an error) |
| `BITMAP_FREE` | (0.5.14) the owner of a display/area that shows a bitmap | 0; the area's picture stream has ended: the next `chs_bitmap` is not answered busy. Sent for each picture a back end finishes, as soon as its answer came in (not at the 50 ms tick). Not "the unit is idle": other calls of the terminal may be queued. A service before 0.5.14 sends none; keep a timer as the fallback. |

## Shared files

Path: `<dir>/clusterhud-<session as 8 lower-case hex digits>-<display digit><area digit>`, `<dir>` = `/dev/shmem` (environment `CHS_SHM_DIR` on a computer). Created by the client, mode 0644, removed by the service when the session ends.

```
struct chs_shm_hdr { magic, frame, bytes, taken }   16 bytes
data[bytes]
```

`magic` is `CHS_MAGIC`, the same value as in the datagram header.

Writing one picture or unit:

1. The client checks `taken == frame` (the service consumed the previous one); otherwise the call returns `CHS_E_BUSY`.
2. It writes the data, then rewrites the 16-byte header at offset 0 with the new `bytes` and `frame = frame + 1` (the only seek ever used is to offset 0).
3. It sends `BITMAP` or `VIDEO` with that `frame` and `bytes`.
4. The service copies the data, checks `frame` is unchanged after the copy, stores `taken = frame`, and answers ACK.

Bitmap data: rows of ARGB8888, `stride` bytes apart. Video data: one access unit (`CHS_CODEC_H264_ANNEXB` with start codes, or `_AVCC` with 4-byte lengths; a unit flagged `CHS_VID_CONFIG` carries only parameter sets) or one raw BGRA frame. Largest file: 8 MB.

## State file

`<dir>/clusterhud-state`: `struct chs_caps` with owners filled in, rewritten in place whenever it changes (QNX `/dev/shmem` has no `rename()`): the struct's `size` field is written as 0 first and set last, and a reader that sees 0 reads again. Followed by a text part after the struct for people and scripts:

```
epoch=1764700000
family=mini-f5x-hud
hud.guidance=carplay level=1
hud.side=idrivedeck level=1
cluster.guidance= level=255
```

## Versions

- `version` in the header changes only for an incompatible change of an existing message. The service answers a newer client with `ACK {CHS_E_ABI}`.
- New message types and new fields in reserved bytes do not change the version; unknown types are answered `ACK {CHS_E_UNSUPPORTED}`.
- `chs_caps.size` lets an older library read a longer struct from a newer service.
