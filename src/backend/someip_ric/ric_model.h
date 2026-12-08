/* ric_model.h - what the guidance back end sends, in neutral form, and the
 * codec that turns it into the cluster's B006 model messages.
 *
 * Split in two on purpose:
 *  - ric_map.c turns struct chs_guidance into struct ric_model: a maneuver
 *    class (RIC_MC_*), roundabout exit and angle, the distance as a number and
 *    a unit (the cluster's ManeuverDistance model holds the text and the unit
 *    apart, docs/RIC_MODELS.md), the road, the lanes. Nothing in it is a
 *    cluster code.
 *  - a codec (struct ric_codec) holds the cluster's own codes for each class,
 *    unit and lane arrow, and the byte layouts of the model messages
 *    (methods 0009, 000A, 000B, 000C, 000E, 0010).
 *
 * ric_codec_fw.c holds the layouts and codes derived from the cluster's own
 * firmware and checked on the emulated G30 High cluster (docs/RIC_MODELS.md);
 * it is the default. Another codec can be installed with ric_codec_use() (the
 * tests do); a codec with complete = 0 makes the back end report guidance as
 * installed and allowed but not available.
 */
#ifndef RIC_MODEL_H
#define RIC_MODEL_H

#include <stdint.h>
#include "clusterhud.h"

/* Maneuver classes: the neutral maneuver + direction + sharpness, one entry per arrow a cluster could draw. */
enum {
  RIC_MC_NONE = 0,
  RIC_MC_DEPART,
  RIC_MC_STRAIGHT,
  RIC_MC_TURN_LEFT, RIC_MC_TURN_RIGHT,
  RIC_MC_SLIGHT_LEFT, RIC_MC_SLIGHT_RIGHT,
  RIC_MC_SHARP_LEFT, RIC_MC_SHARP_RIGHT,
  RIC_MC_UTURN_LEFT, RIC_MC_UTURN_RIGHT,
  RIC_MC_KEEP_LEFT, RIC_MC_KEEP_RIGHT,
  RIC_MC_MERGE, RIC_MC_MERGE_LEFT, RIC_MC_MERGE_RIGHT,
  RIC_MC_RAMP_ON_LEFT, RIC_MC_RAMP_ON_RIGHT,
  RIC_MC_RAMP_OFF_LEFT, RIC_MC_RAMP_OFF_RIGHT,
  RIC_MC_FORK_LEFT, RIC_MC_FORK_RIGHT,
  RIC_MC_ROUNDABOUT_CCW,      /* right-hand traffic: driven counter-clockwise */
  RIC_MC_ROUNDABOUT_CW,       /* left-hand traffic */
  RIC_MC_ROUNDABOUT_EXIT,
  RIC_MC_FERRY,
  RIC_MC_ARRIVE, RIC_MC_ARRIVE_LEFT, RIC_MC_ARRIVE_RIGHT,
  RIC_MC_NAME_CHANGE,
  RIC_MC_COUNT
};

#define RIC_UNMAPPED 0xFFFFu /* the documents give no code: nothing is drawn for it */
#define RIC_LANE_BITS 9u     /* CHS_LANE_STRAIGHT .. CHS_LANE_UTURN_RIGHT */

struct ric_lane { uint16_t shapes, take; };

struct ric_model {
  uint8_t  active;       /* 0: no guidance (cancel) */
  uint8_t  mclass;       /* RIC_MC_* */
  uint8_t  exit_number;  /* roundabout exit, 0 unknown */
  uint8_t  side;         /* 0 right-hand traffic, 1 left-hand */
  int16_t  angle;        /* exit angle, right positive */
  uint8_t  n_lanes;
  uint8_t  dist_unit;    /* CHS_UNIT_* of dist_tenths */
  uint8_t  no_dist;      /* 1: the guidance has no distance (CHS_DIST_NONE): no distance text or unit is sent, dist_* are 0 */
  uint8_t  reserved[3];
  uint32_t dist_tenths;  /* distance in tenths of dist_unit ("1.4 km" = 14, "350 m" = 3500) */
  uint32_t distance_m;   /* the same in metres, for thresholds (CHS_DIST_NONE with no_dist) */
  uint32_t index;        /* the app's maneuver counter */
  struct ric_lane lanes[8];
  char     road[96];
  /* guiding element the description names (0: none): the picture-in-picture back end's HighBranch element, set
   * through ric_session_element() (docs/PIP_MODELS.md); not part of struct chs_guidance */
  uint32_t element;
};

/* What changed between two models: which parts must go out again. */
#define RIC_PART_MANEUVER 0x01u
#define RIC_PART_DISTANCE 0x02u
#define RIC_PART_ROAD     0x04u
#define RIC_PART_LANES    0x08u
#define RIC_PART_CANCEL   0x10u
#define RIC_PARTS_ALL     (RIC_PART_MANEUVER | RIC_PART_DISTANCE | RIC_PART_ROAD | RIC_PART_LANES)

struct ric_codec {
  const char *name;
  /* 1 when build() makes MANEUVER, DISTANCE and ROAD: only then is guidance "available" */
  uint8_t  complete;
  uint8_t  reserved[3];
  uint16_t man_code[RIC_MC_COUNT];       /* cluster code per class, RIC_UNMAPPED where none is known */
  uint16_t unit_code[CHS_UNIT_YD + 1];   /* cluster code per CHS_UNIT_*, RIC_UNMAPPED where none is known */
  uint16_t lane_code[RIC_LANE_BITS];     /* cluster code per CHS_LANE_* bit (bit 0 first) */
  /* The k-th message (k = 0, 1, ...) for one part (a single RIC_PART_* bit): writes the payload into out, sets
   * *method, returns its length; 0 when the part has no (more) messages, -1 when this codec cannot make it.
   * CANCEL may return 0 at k = 0: the back end then uses ric_dispose (the documented end of a session). */
  int (*build)(const struct ric_codec *c, uint8_t part, unsigned k, const struct ric_model *m, uint32_t handle,
               uint8_t *out, unsigned cap, uint16_t *method);
};

/* ric_map.c */
uint8_t  ric_class_of(const struct chs_guidance *g);
const char *ric_class_name(uint8_t mclass);
void     ric_map(const struct chs_guidance *g, struct ric_model *m);
uint32_t ric_model_diff(const struct ric_model *a, const struct ric_model *b); /* RIC_PART_* that differ */
/* "1.4" / "1,4" / "350" -> tenths; returns 0 and sets *ok = 0 when there is no number */
uint32_t ric_parse_tenths(const char *s, int *ok);

/* ric_codec_fw.c: the codec derived from the cluster firmware (docs/RIC_MODELS.md); the back end's default */
extern const struct ric_codec ric_codec_fw;

#endif
