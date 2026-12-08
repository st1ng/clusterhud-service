/* ric_map.c - struct chs_guidance -> struct ric_model (neutral; no cluster
 * codes here, those are the codec's). No floating point, no division by a
 * variable (constants only, which the compiler turns into multiplications). */
#include "../../port/chs_port.h"
#include "ric_model.h"

static uint8_t side_class(int left, uint8_t l, uint8_t r) { return left ? l : r; }

/* direction of a maneuver: the app's direction, else the sign of the angle; -1 left, 1 right, 0 none */
static int dir_of(const struct chs_guidance *g)
{
  if (g->direction == CHS_DIR_LEFT) return -1;
  if (g->direction == CHS_DIR_RIGHT) return 1;
  if (g->angle < 0) return -1;
  if (g->angle > 0) return 1;
  return 0;
}

uint8_t ric_class_of(const struct chs_guidance *g)
{
  int d = dir_of(g);
  if (g->state == CHS_NAV_INACTIVE) return RIC_MC_NONE;
  switch (g->maneuver) {
  case CHS_MAN_DEPART: return RIC_MC_DEPART;
  case CHS_MAN_CONTINUE: return RIC_MC_STRAIGHT;
  case CHS_MAN_NAME_CHANGE: return RIC_MC_NAME_CHANGE;
  case CHS_MAN_TURN:
    if (!d) return RIC_MC_STRAIGHT;
    if (g->sharpness == CHS_SHARP_SLIGHT) return side_class(d < 0, RIC_MC_SLIGHT_LEFT, RIC_MC_SLIGHT_RIGHT);
    if (g->sharpness == CHS_SHARP_SHARP) return side_class(d < 0, RIC_MC_SHARP_LEFT, RIC_MC_SHARP_RIGHT);
    return side_class(d < 0, RIC_MC_TURN_LEFT, RIC_MC_TURN_RIGHT);
  case CHS_MAN_UTURN:
    /* no direction given: the U-turn goes across the oncoming lanes, left in right-hand traffic */
    if (!d) d = g->side ? 1 : -1;
    return side_class(d < 0, RIC_MC_UTURN_LEFT, RIC_MC_UTURN_RIGHT);
  case CHS_MAN_KEEP:
    if (!d) return RIC_MC_STRAIGHT;
    return side_class(d < 0, RIC_MC_KEEP_LEFT, RIC_MC_KEEP_RIGHT);
  case CHS_MAN_MERGE:
    if (!d) return RIC_MC_MERGE;
    return side_class(d < 0, RIC_MC_MERGE_LEFT, RIC_MC_MERGE_RIGHT);
  case CHS_MAN_RAMP_ON:
    if (!d) d = g->side ? -1 : 1;
    return side_class(d < 0, RIC_MC_RAMP_ON_LEFT, RIC_MC_RAMP_ON_RIGHT);
  case CHS_MAN_RAMP_OFF:
    if (!d) d = g->side ? -1 : 1; /* exits are on the near side: right in right-hand traffic */
    return side_class(d < 0, RIC_MC_RAMP_OFF_LEFT, RIC_MC_RAMP_OFF_RIGHT);
  case CHS_MAN_FORK:
    if (!d) return RIC_MC_STRAIGHT;
    return side_class(d < 0, RIC_MC_FORK_LEFT, RIC_MC_FORK_RIGHT);
  case CHS_MAN_ROUNDABOUT: return g->side ? RIC_MC_ROUNDABOUT_CW : RIC_MC_ROUNDABOUT_CCW;
  case CHS_MAN_ROUNDABOUT_EXIT: return RIC_MC_ROUNDABOUT_EXIT;
  case CHS_MAN_FERRY: return RIC_MC_FERRY;
  case CHS_MAN_ARRIVE:
    if (g->direction == CHS_DIR_LEFT) return RIC_MC_ARRIVE_LEFT;
    if (g->direction == CHS_DIR_RIGHT) return RIC_MC_ARRIVE_RIGHT;
    return RIC_MC_ARRIVE;
  default: return RIC_MC_NONE;
  }
}

static const char *const g_names[RIC_MC_COUNT] = {
  "none", "depart", "straight", "turn-left", "turn-right", "slight-left", "slight-right", "sharp-left", "sharp-right",
  "uturn-left", "uturn-right", "keep-left", "keep-right", "merge", "merge-left", "merge-right", "ramp-on-left",
  "ramp-on-right", "ramp-off-left", "ramp-off-right", "fork-left", "fork-right", "roundabout-ccw", "roundabout-cw",
  "roundabout-exit", "ferry", "arrive", "arrive-left", "arrive-right", "name-change",
};

const char *ric_class_name(uint8_t mclass) { return mclass < RIC_MC_COUNT ? g_names[mclass] : "?"; }

uint32_t ric_parse_tenths(const char *s, int *ok)
{
  uint32_t v = 0;
  int digits = 0, frac = -1;
  *ok = 0;
  if (!s) return 0;
  while (*s == ' ') s++;
  for (; *s; s++) {
    if (*s >= '0' && *s <= '9') {
      if (frac >= 1) continue;           /* tenths only: further decimals are dropped */
      if (v > 40000000u) return 0;       /* absurd: no number */
      v = v * 10u + (uint32_t)(*s - '0');
      digits++;
      if (frac == 0) frac = 1;
    } else if ((*s == '.' || *s == ',') && frac < 0 && digits) {
      frac = 0;
    } else {
      break;
    }
  }
  if (!digits) return 0;
  if (frac <= 0) v *= 10u; /* no decimal digit: whole units */
  *ok = 1;
  return v;
}

/* metres -> tenths of unit, all divisions by constants */
static uint32_t tenths_of(uint32_t m, uint8_t unit)
{
  switch (unit) {
  case CHS_UNIT_KM: if (m > 400000000u) m = 400000000u; return (m + 50u) / 100u;
  case CHS_UNIT_MI: if (m > 400000000u) m = 400000000u; return (m * 10u + 804u) / 1609u;   /* m <= 4e8: m*10 fits */
  case CHS_UNIT_FT: if (m > 1000000u) m = 1000000u; return (m * 3281u + 50u) / 100u;      /* 3.281 ft a metre */
  case CHS_UNIT_YD: if (m > 1000000u) m = 1000000u; return (m * 10936u + 500u) / 1000u;   /* 1.0936 yd a metre */
  default: if (m > 400000000u) m = 400000000u; return m * 10u;
  }
}

void ric_map(const struct chs_guidance *g, struct ric_model *m)
{
  unsigned i;
  int ok = 0;
  memset(m, 0, sizeof *m);
  m->active = (uint8_t)(g->state == CHS_NAV_ACTIVE || g->state == CHS_NAV_REROUTING || g->state == CHS_NAV_ARRIVED);
  if (!m->active) return;
  m->mclass = ric_class_of(g);
  if (g->state == CHS_NAV_ARRIVED && m->mclass == RIC_MC_NONE) m->mclass = RIC_MC_ARRIVE;
  m->exit_number = g->exit_number;
  m->side = g->side ? 1 : 0;
  m->angle = g->angle;
  m->index = g->index;
  m->distance_m = g->distance_m;
  if (g->distance_m == CHS_DIST_NONE) {
    /* no distance at all (a bare text in `road`): nothing to word, never "0 m" */
    m->no_dist = 1;
    goto lanes;
  }
  /* the number as the phone words it wins; otherwise from metres, km from 1000 m when no unit is given */
  m->dist_unit = g->dist_unit;
  if (g->dist_text[0]) m->dist_tenths = ric_parse_tenths(g->dist_text, &ok);
  if (!ok) {
    if (m->dist_unit == CHS_UNIT_NONE) m->dist_unit = g->distance_m < 1000u ? CHS_UNIT_M : CHS_UNIT_KM;
    m->dist_tenths = tenths_of(g->distance_m, m->dist_unit);
  } else if (m->dist_unit == CHS_UNIT_NONE) {
    m->dist_unit = CHS_UNIT_M;
  }
lanes:
  m->n_lanes = g->n_lanes > 8 ? 8 : g->n_lanes;
  for (i = 0; i < m->n_lanes; i++) {
    m->lanes[i].shapes = g->lanes[i].shapes;
    m->lanes[i].take = g->lanes[i].take;
  }
  for (i = 0; i + 1 < sizeof m->road && g->road[i]; i++) m->road[i] = g->road[i];
  m->road[i] = 0;
}

uint32_t ric_model_diff(const struct ric_model *a, const struct ric_model *b)
{
  uint32_t d = 0;
  if (a->active != b->active) return a->active ? RIC_PARTS_ALL : RIC_PART_CANCEL;
  if (!a->active) return 0;
  /* with or without a distance the description links the distance model or not: the maneuver goes out again */
  if (a->mclass != b->mclass || a->exit_number != b->exit_number || a->angle != b->angle || a->side != b->side ||
      a->index != b->index || a->element != b->element || a->no_dist != b->no_dist)
    d |= RIC_PART_MANEUVER;
  if (a->dist_tenths != b->dist_tenths || a->dist_unit != b->dist_unit || a->no_dist != b->no_dist) d |= RIC_PART_DISTANCE;
  if (strcmp(a->road, b->road) != 0) d |= RIC_PART_ROAD;
  if (a->n_lanes != b->n_lanes || memcmp(a->lanes, b->lanes, sizeof a->lanes) != 0) d |= RIC_PART_LANES;
  return d;
}
