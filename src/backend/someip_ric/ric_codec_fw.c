/* ric_codec_fw.c - the B006 guidance codec derived from the cluster's own
 * firmware (docs/RIC_MODELS.md has every layout, code and source).
 *
 * Messages (all requests of service B006; every guidance method takes
 *   u32 handle | u32 model id | u8 model type | union
 * and a union is u32 member length | u32 choice | member):
 *
 *   ROAD      0003 setResource  choice 4 TextStruct          (the road name, text resource 0x03000000)
 *             000E setRoadData  choice 2 ComingRoadList      (model 0x27000000, type 0x28, one element naming the text)
 *   MANEUVER  000A setManeuverData choice 4 ManeuverDistance (model 0x1D000000) - must exist before the description
 *             000A setManeuverData choice 5 ManeuverState    (model 0x22000000, the four guiding-step thresholds; others
 *                                                         while the picture-in-picture element is named, g_steps_pip)
 *             000A setManeuverData choice 1 ManeuverDescription (model 0x0F000000: guiding arrow id, road list,
 *                                                         state, distance)
 *             0009 setManeuverCtrlData choice 1 CCPInfo      (model 0x11000000: the distance left as a double)
 *             0009 setManeuverCtrlData choice 2 ManeuverListState (model 0x21000000: guidance state 2, current
 *                                                         maneuver = the description)
 *   DISTANCE  000A ManeuverDistance, 0009 CCPInfo
 *   no distance (CHS_DIST_NONE, ric_model.no_dist): no ManeuverDistance is sent and the description names no distance model
 *             (ID_NONE, as for "no guiding element"), so the panel has no number and no unit; the CCP carries a distance
 *             beyond the first guiding-step threshold (the far step: never "at the maneuver"). The cluster's drawing of a
 *             description without a distance model is not checked in HMIEmu yet.
 *   LANES     nothing (the lane-arrow codes are not derived yet: lane_code is all RIC_UNMAPPED)
 *   CANCEL    0009 ManeuverListState with guidance state 0
 *
 * No floating point: the doubles the cluster reads are built bit by bit from whole metres (dbl_put). No division by
 * a variable, no allocation; everything is written into the caller's buffer.
 */
#include "../../port/chs_port.h"
#include "ric_model.h"
#include "ric_wire.h"

/* model ids: type << 24 | index 0, the first id of each kind in the cluster's ric_create answer */
#define ID_TEXT_ROAD 0x03000000u
#define ID_ROADLIST  0x27000000u
#define ID_DISTANCE  0x1D000000u
#define ID_MSTATE    0x22000000u
#define ID_DESC      0x0F000000u
#define ID_CCP       0x11000000u
#define ID_MLSTATE   0x21000000u
#define ID_NONE      0xFFFFFFFFu

#define T_TEXT       0x03u
#define T_DESC       0x0Fu
#define T_CCP        0x11u
#define T_DISTANCE   0x1Du
#define T_MLSTATE    0x21u
#define T_MSTATE     0x22u
#define T_ROADLIST   0x28u

#define GUIDANCE_OFF    0u /* ManeuverListState guidance state: nothing drawn */
#define GUIDANCE_ACTIVE 2u /* the state that makes the cluster work out the guiding step */

#define TEXT_MAX_CHARS 40u /* TextConfig in the ric_create answer */
#define DTM_MAX_CHARS  5u  /* the distance widget copies 5 characters */

/* guiding-step thresholds (metres of distance left): above the first the far step, below the last the near one */
static const uint32_t g_steps[4] = { 10000u, 5000u, 1000u, 200u };
/* the same while the description names the picture-in-picture element (the map video). The cluster's HMI switches its video
 * input on only in guiding level 3 (guiding steps 31 and 32: a distance below the third threshold; its statechart enters
 * PIP_On from GuidingLevel_3 alone, docs/PIP_MODELS.md section 7), so with 1000 m the map showed only in the last kilometre
 * before a turn and never on a longer leg. Here the third threshold is 1000 km: every real distance is in level 3 and the video
 * shows for the whole route. The values stay far below 2^31 in any unit down to the centimetre, in case the cluster converts
 * them. NBT-AAD reaches level 3 its own way: a fixed 180 m distance under a third threshold of 1000 m. */
static const uint32_t g_steps_pip[4] = { 3000000u, 2000000u, 1000000u, 200u };
/* the CCP distance sent with no distance: beyond the first threshold, the far step */
#define NO_DIST_CCP_M 20000u

struct wr { uint8_t *p; unsigned cap, n; int bad; };

static void w_need(struct wr *w, unsigned k) { if (w->n + k > w->cap) w->bad = 1; }
static void w8(struct wr *w, uint32_t v) { w_need(w, 1); if (!w->bad) w->p[w->n++] = (uint8_t)v; }
static void w16(struct wr *w, uint32_t v) { w_need(w, 2); if (!w->bad) { ric_be16(w->p + w->n, v); w->n += 2; } }
static void w32(struct wr *w, uint32_t v) { w_need(w, 4); if (!w->bad) { ric_be32(w->p + w->n, v); w->n += 4; } }
static unsigned w_mark(struct wr *w) { unsigned at = w->n; w32(w, 0); return at; }
static void w_fix(struct wr *w, unsigned at, unsigned from) { if (!w->bad) ric_be32(w->p + at, (uint32_t)(w->n - from)); }
static void wstr(struct wr *w, const char *s, unsigned max_chars)
{
  unsigned n;
  if (w->bad) return;
  n = ric_string(w->p + w->n, w->cap - w->n, s, max_chars);
  if (!n) w->bad = 1; else w->n += n;
}

/* IEEE 754 binary64, big endian, of a whole number: integer arithmetic only */
static void wdbl(struct wr *w, uint32_t v)
{
  uint32_t hi = 0, lo = 0;
  if (v) {
    unsigned msb = 31;
    uint32_t m = v;
    while (!(m & 0x80000000u)) { m <<= 1; msb--; }
    m <<= 1;                                  /* the leading 1 is implicit */
    hi = ((uint32_t)(1023u + msb) << 20) | (m >> 12);
    lo = m << 20;
  }
  w32(w, hi);
  w32(w, lo);
}

/* the handler arguments and the union header; returns where the member starts (for its length) */
static unsigned w_head(struct wr *w, uint32_t handle, uint32_t id, uint8_t type, uint32_t choice, unsigned *len_at)
{
  w32(w, handle);
  w32(w, id);
  w8(w, type);
  *len_at = w_mark(w);
  w32(w, choice);
  return w->n;
}
static void w_model(struct wr *w, uint32_t id, uint8_t type) { w32(w, id); w8(w, type); }

/* "250", "1.4": tenths -> the distance widget's text */
static void dist_text(const struct ric_model *m, char *out)
{
  char tmp[12];
  unsigned n = 0, i = 0;
  uint32_t whole = m->dist_tenths / 10u, tenth = m->dist_tenths - whole * 10u;
  do { tmp[n++] = (char)('0' + whole % 10u); whole /= 10u; } while (whole && n < 10);
  while (n && i < DTM_MAX_CHARS) out[i++] = tmp[--n];
  if (tenth && i + 2 <= DTM_MAX_CHARS) { out[i++] = '.'; out[i++] = (char)('0' + tenth); }
  out[i] = 0;
}

static int done(struct wr *w) { return w->bad ? -1 : (int)w->n; }

static int msg_text(const struct ric_model *m, uint32_t h, struct wr *w)
{
  unsigned la, from;
  from = w_head(w, h, ID_TEXT_ROAD, T_TEXT, 4u, &la);   /* RICResourceUnion 4: TextStruct */
  w32(w, ID_TEXT_ROAD);                                  /* ResourceStruct: id, type */
  w8(w, T_TEXT);
  w16(w, 0);                                             /* u16 (language; 0 in every experiment) */
  wstr(w, m->road, TEXT_MAX_CHARS);
  w_fix(w, la, from);
  return done(w);
}

static int msg_road(const struct ric_model *m, uint32_t h, struct wr *w)
{
  unsigned la, from, arr, a0, ids, i0;
  from = w_head(w, h, ID_ROADLIST, T_ROADLIST, 2u, &la); /* RoadPkgBaseUnion 2: ComingRoadList */
  w_model(w, ID_ROADLIST, T_ROADLIST);
  w8(w, 0);
  w8(w, 0);
  arr = w_mark(w);                                       /* array of RoadElement, byte length */
  a0 = w->n;
  if (m->road[0]) {
    ids = w_mark(w);                                     /* RoadElement: array of text ids (<= 2) */
    i0 = w->n;
    w32(w, ID_TEXT_ROAD);
    w_fix(w, ids, i0);
    w8(w, 0);                                            /* element kind 0: a road name */
    w8(w, 0);
  }
  w_fix(w, arr, a0);
  w_fix(w, la, from);
  return done(w);
}

static int msg_distance(const struct ric_codec *c, const struct ric_model *m, uint32_t h, struct wr *w)
{
  unsigned la, from, arr;
  char txt[DTM_MAX_CHARS + 1];
  uint16_t unit = m->dist_unit <= CHS_UNIT_YD ? c->unit_code[m->dist_unit] : RIC_UNMAPPED;
  if (unit == RIC_UNMAPPED) return -1;
  dist_text(m, txt);
  from = w_head(w, h, ID_DISTANCE, T_DISTANCE, 4u, &la); /* MaPkgBaseUnion 4: ManeuverDistance */
  w_model(w, ID_DISTANCE, T_DISTANCE);
  w8(w, 0);                                              /* A */
  wdbl(w, 0);                                            /* B: subtracted from the CCP's distance */
  arr = w_mark(w);                                       /* C: array of u8, empty */
  w_fix(w, arr, w->n);
  wstr(w, txt, DTM_MAX_CHARS);                           /* D: the number as shown */
  w8(w, unit);                                           /* E: unit */
  wdbl(w, m->distance_m);                                /* F */
  w_fix(w, la, from);
  return done(w);
}

static int msg_mstate(const struct ric_model *m, uint32_t h, struct wr *w)
{
  unsigned la, from, i;
  const uint32_t *steps = m->element && m->element != ID_NONE ? g_steps_pip : g_steps; /* the video's element named */
  from = w_head(w, h, ID_MSTATE, T_MSTATE, 5u, &la);     /* MaPkgBaseUnion 5: ManeuverState */
  w_model(w, ID_MSTATE, T_MSTATE);
  for (i = 0; i < 4; i++) wdbl(w, steps[i]);
  w8(w, 0);
  w32(w, 0);
  w_fix(w, la, from);
  return done(w);
}

static int msg_desc(const struct ric_model *m, uint16_t arrow, uint32_t h, struct wr *w)
{
  unsigned la, from, i;
  from = w_head(w, h, ID_DESC, T_DESC, 1u, &la);         /* MaPkgBaseUnion 1: ManeuverDescription */
  w_model(w, ID_DESC, T_DESC);
  w8(w, 1);                                              /* AbstractManeuverDescription: valid */
  w8(w, 0);
  w32(w, 0);
  w8(w, 0);                                              /* no next maneuver (second arrow) */
  w32(w, 0);
  w8(w, arrow);                                          /* guiding arrow id */
  w32(w, ID_ROADLIST);                                   /* coming road list */
  w32(w, ID_MSTATE);                                     /* guiding-step thresholds */
  w32(w, m->element ? m->element : ID_NONE);             /* guiding element: none, or the picture-in-picture's
                                                          * HighBranch element (docs/PIP_MODELS.md) */
  w32(w, m->no_dist ? ID_NONE : ID_DISTANCE);           /* distance, none when there is no distance */
  for (i = 0; i < 3; i++) { unsigned a = w_mark(w); w_fix(w, a, w->n); } /* three empty id arrays */
  w_fix(w, la, from);
  return done(w);
}

static int msg_ccp(const struct ric_model *m, uint32_t h, struct wr *w)
{
  unsigned la, from, arr;
  from = w_head(w, h, ID_CCP, T_CCP, 1u, &la);           /* MaCtrlPkgBaseUnion 1: CCPInfo */
  w_model(w, ID_CCP, T_CCP);
  wdbl(w, m->no_dist ? NO_DIST_CCP_M : m->distance_m);  /* distance left (minus the distance model's B) */
  w16(w, 0);
  wstr(w, "", TEXT_MAX_CHARS);
  w8(w, 0);
  w8(w, 0);                                              /* CCPLaneInfo: u8, u8, CCPLaneChangeHintInfo */
  w8(w, 0);
  wdbl(w, 0);
  wdbl(w, 0);
  arr = w_mark(w);
  w_fix(w, arr, w->n);
  w32(w, 0);
  w16(w, 0);
  w16(w, 0);
  w16(w, 0);
  w_fix(w, la, from);
  return done(w);
}

static int msg_mlstate(uint8_t state, uint32_t h, struct wr *w)
{
  unsigned la, from;
  from = w_head(w, h, ID_MLSTATE, T_MLSTATE, 2u, &la);   /* MaCtrlPkgBaseUnion 2: ManeuverListState */
  w_model(w, ID_MLSTATE, T_MLSTATE);
  w32(w, state ? ID_DESC : ID_NONE);                     /* current maneuver */
  w32(w, 1);
  w8(w, state);                                          /* guidance state */
  wdbl(w, 0);
  wdbl(w, 0);
  wdbl(w, 0);
  w32(w, 0);
  w_fix(w, la, from);
  return done(w);
}

/* the guiding arrow id: the class's code; a roundabout in right-hand traffic with a known exit direction takes one of
 * the eight exit arrows 16..23 (16 straight on, then clockwise in steps of 45 degrees: 18 right, 20 back, 22 left) */
#define ARROW_RB_EXIT0 16u
static uint16_t arrow_of(const struct ric_codec *c, const struct ric_model *m)
{
  uint16_t base = m->mclass < RIC_MC_COUNT ? c->man_code[m->mclass] : RIC_UNMAPPED;
  int32_t a = m->angle;
  if (base == RIC_UNMAPPED || m->mclass != RIC_MC_ROUNDABOUT_CCW || (!a && !m->exit_number)) return base;
  while (a < 0) a += 360;
  while (a >= 360) a -= 360;
  return (uint16_t)(ARROW_RB_EXIT0 + ((((uint32_t)a + 22u) / 45u) & 7u));
}

static int fw_build(const struct ric_codec *c, uint8_t part, unsigned k, const struct ric_model *m, uint32_t handle,
                    uint8_t *out, unsigned cap, uint16_t *method)
{
  struct wr w;
  uint16_t arrow;
  w.p = out; w.cap = cap; w.n = 0; w.bad = 0;
  switch (part) {
  case RIC_PART_ROAD:
    /* the text first (the road list names it), then the list; no road: an empty list */
    if (m->road[0] && k == 0) { *method = RIC_M_SET_RES; return msg_text(m, handle, &w); }
    if (k == (m->road[0] ? 1u : 0u)) { *method = RIC_M_ROAD; return msg_road(m, handle, &w); }
    return 0;
  case RIC_PART_MANEUVER:
    arrow = arrow_of(c, m);
    if (arrow == RIC_UNMAPPED) return -1;
    if (m->no_dist) k++; /* no ManeuverDistance: the description links none */
    switch (k) {
    case 0: *method = RIC_M_000A; return msg_distance(c, m, handle, &w);
    case 1: *method = RIC_M_000A; return msg_mstate(m, handle, &w);
    case 2: *method = RIC_M_000A; return msg_desc(m, arrow, handle, &w);
    case 3: *method = RIC_M_MAN_CTRL; return msg_ccp(m, handle, &w);
    case 4: *method = RIC_M_MAN_CTRL; return msg_mlstate(GUIDANCE_ACTIVE, handle, &w);
    default: return 0;
    }
  case RIC_PART_DISTANCE:
    if (m->no_dist) k++; /* the CCP alone */
    if (k == 0) { *method = RIC_M_000A; return msg_distance(c, m, handle, &w); }
    if (k == 1) { *method = RIC_M_MAN_CTRL; return msg_ccp(m, handle, &w); }
    return 0;
  case RIC_PART_LANES:
    return 0;
  case RIC_PART_CANCEL:
    if (k == 0) { *method = RIC_M_MAN_CTRL; return msg_mlstate(GUIDANCE_OFF, handle, &w); }
    return 0;
  default:
    return -1;
  }
}

#define U RIC_UNMAPPED
const struct ric_codec ric_codec_fw = {
  "fw",
  1, /* complete: maneuver, distance and road */
  { 0, 0, 0 },
  /* man_code: the guiding arrow id per RIC_MC_* (docs/RIC_MODELS.md section 6; pictures seen on the emulated G30 High) */
  {
    0,        /* none: no arrow */
    1,        /* depart: straight on */
    1,        /* straight */
    6, 7,     /* turn left, right */
    2, 3,     /* slight left, right */
    4, 5,     /* sharp left, right */
    8, 9,     /* U-turn left, right */
    35, 36,   /* keep left, right: bend off a road drawn on in grey */
    U, 32, 33, /* merge (no picture), merge left, right: the lane-change jog */
    25, 26,   /* ramp on left, right: "IN" with a slight arrow */
    28, 29,   /* ramp off left, right: "OUT" with a slight arrow */
    37, 38,   /* fork left, right: Y with one branch white */
    15,       /* roundabout, right-hand traffic: counter-clockwise circle (exit arrows 16..23 by angle, arrow_of) */
    14,       /* roundabout, left-hand traffic: clockwise circle */
    U,        /* roundabout exit (no picture of its own) */
    U,        /* ferry (no picture identified) */
    10, 10, 10, /* arrive, arrive left, arrive right: the flag (the side is not drawn) */
    1,        /* name change: straight on */
  },
  /* unit_code: none, m, km, ft, mi, yd */
  { U, 3, 0, 5, 1, 4 },
  /* lane_code: not derived */
  { U, U, U, U, U, U, U, U, U },
  fw_build,
};
#undef U
