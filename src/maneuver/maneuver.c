/* maneuver.c - turn types of iAP2 and Android Auto to the service's CHS_MAN_*.
 *
 * No floating point, no division by a variable.
 *
 * iAP2 numbers (RouteGuidanceManeuverType, 0..53). Meanings are taken from
 * nbtevo-carplay-advanced src/hudshapes.h, shapeOf (line 483) and its comments,
 * and from src/rghook.c (the roundabout rule, rb_type, line 640). Every number
 * 0..53 has a meaning there, so none maps to CHS_MAN_NONE.
 *
 *   type  meaning                          -> man            dir / sharp
 *     0   no turn (drawn by angle)         -> CONTINUE       by angle
 *     1   left                             -> TURN           LEFT
 *     2   right                            -> TURN           RIGHT
 *     3   straight (drawn by angle)        -> CONTINUE       by angle
 *     4   U-turn                           -> UTURN          left in right-hand traffic
 *     5   follow road (drawn by angle)     -> CONTINUE       by angle
 *     6   enter roundabout                 -> ROUNDABOUT     by angle, junction 1
 *     7   exit roundabout                  -> ROUNDABOUT_EXIT by angle, junction 1
 *     8   off-ramp                         -> RAMP_OFF       by angle, else driving side
 *     9   on-ramp                          -> RAMP_ON        driving side
 *    10   end of navigation (destination)  -> ARRIVE         -
 *    11   start of route                   -> DEPART         -
 *    12   arrived                          -> ARRIVE         -
 *    13   keep left (fork)                 -> KEEP           LEFT
 *    14   keep right (fork)                -> KEEP           RIGHT
 *    15   enter ferry                      -> FERRY          -
 *    16   exit ferry                       -> FERRY          -
 *    17   change ferry                     -> FERRY          -
 *    18   U-turn (second form)             -> UTURN          left in right-hand traffic
 *    19   roundabout U-turn                -> ROUNDABOUT     by angle, junction 1
 *    20   left at the end of the road      -> TURN           LEFT
 *    21   right at the end of the road     -> TURN           RIGHT
 *    22   highway exit left                -> RAMP_OFF       LEFT
 *    23   highway exit right               -> RAMP_OFF       RIGHT
 *    24   destination on the left          -> ARRIVE         LEFT
 *    25   destination on the right         -> ARRIVE         RIGHT
 *    26   U-turn (third form)             -> UTURN          left in right-hand traffic
 *    27   destination (straight)           -> ARRIVE         -
 *    28..46  roundabout exit 1..19         -> ROUNDABOUT     by angle, exit = type - 27, junction 1
 *    47   sharp left                       -> TURN           LEFT,  SHARP
 *    48   sharp right                      -> TURN           RIGHT, SHARP
 *    49   slight left                      -> TURN           LEFT,  SLIGHT
 *    50   slight right                     -> TURN           RIGHT, SLIGHT
 *    51   change highway (straight)        -> CONTINUE       -
 *    52   change highway left              -> FORK           LEFT
 *    53   change highway right             -> FORK           RIGHT
 *   other -> CHS_E_ARG, maneuver CHS_MAN_NONE
 *
 * "by angle": right if the exit angle is positive, left if negative (iAP2
 * convention: positive = clockwise, as the iPhone sends it). "driving side":
 * the on-ramp and the off-ramp without an angle turn to the left in left-hand
 * traffic (side 1), to the right otherwise. A U-turn goes the other way: to the
 * left in right-hand traffic.
 *
 * Android Auto (NavigationNextTurnType in the public NavigationStatus protocol,
 * navigation.proto of the AA protocol definitions, numbers 0..19; 15 and 18 are
 * not used there). The turn side is a separate field of the protocol and is not
 * an argument here, so direction comes from the sign of the exit angle
 * (negative = left) wherever the type turns.
 *
 *   type  name                       -> man            dir / sharp
 *     0   UNKNOWN                    -> CHS_E_ARG
 *     1   DEPART                     -> DEPART         -
 *     2   NAME_CHANGE                -> NAME_CHANGE    -
 *     3   SLIGHT_TURN               -> TURN           by angle, SLIGHT
 *     4   TURN                       -> TURN           by angle
 *     5   SHARP_TURN                 -> TURN           by angle, SHARP
 *     6   U_TURN                     -> UTURN          by angle
 *     7   ON_RAMP                    -> RAMP_ON        by angle
 *     8   OFF_RAMP                   -> RAMP_OFF       by angle
 *     9   FORK                       -> FORK           by angle
 *    10   MERGE                      -> MERGE          by angle
 *    11   ROUNDABOUT_ENTER          -> ROUNDABOUT     by angle, junction 1
 *    12   ROUNDABOUT_EXIT           -> ROUNDABOUT_EXIT by angle, junction 1
 *    13   ROUNDABOUT_ENTER_AND_EXIT -> ROUNDABOUT     by angle, junction 1
 *    14   STRAIGHT                  -> CONTINUE       -
 *    16   FERRY_BOAT                -> FERRY          -
 *    17   FERRY_TRAIN               -> FERRY          -
 *    19   DESTINATION               -> ARRIVE         -
 *   other -> CHS_E_ARG, maneuver CHS_MAN_NONE
 */
#include "clusterhud.h"

/* Direction from an exit angle: positive = right, negative = left, 0 = none. */
static uint8_t dir_by_angle(int16_t a) {
  if (a > 0)
    return CHS_DIR_RIGHT;
  if (a < 0)
    return CHS_DIR_LEFT;
  return CHS_DIR_NONE;
}

/* On- and off-ramps: left in left-hand traffic (side 1), right otherwise. */
static uint8_t dir_by_side(uint8_t side) {
  return side == 1 ? CHS_DIR_LEFT : CHS_DIR_RIGHT;
}

/* U-turns: left in right-hand traffic, right in left-hand traffic. */
static uint8_t dir_uturn(uint8_t side) {
  return side == 1 ? CHS_DIR_RIGHT : CHS_DIR_LEFT;
}

/* Fills the output; a roundabout is junction 1. */
static void put(struct chs_guidance *g, uint16_t raw, uint8_t source, uint8_t side,
                int16_t angle, uint8_t exit_no, uint16_t man, uint8_t dir,
                uint8_t sharp, uint8_t junction) {
  g->maneuver = man;
  g->direction = dir;
  g->sharpness = sharp;
  g->raw_type = raw;
  g->source = source;
  g->side = side;
  g->angle = angle;
  g->exit_number = exit_no;
  g->junction = junction;
}

int chs_from_iap2(struct chs_guidance *g, uint16_t t, int16_t exit_angle, uint8_t side) {
  uint8_t ang = dir_by_angle(exit_angle);
  uint8_t sd = dir_by_side(side);
  uint8_t ut = dir_uturn(side);
  uint8_t none = CHS_DIR_NONE;
  uint8_t n;

  if (!g)
    return CHS_E_ARG;
  switch (t) {
  case 0: put(g, t, CHS_NAVSRC_IAP2, side, exit_angle, 0, CHS_MAN_CONTINUE, ang, CHS_SHARP_NORMAL, 0); break;
  case 1: put(g, t, CHS_NAVSRC_IAP2, side, exit_angle, 0, CHS_MAN_TURN, CHS_DIR_LEFT, CHS_SHARP_NORMAL, 0); break;
  case 2: put(g, t, CHS_NAVSRC_IAP2, side, exit_angle, 0, CHS_MAN_TURN, CHS_DIR_RIGHT, CHS_SHARP_NORMAL, 0); break;
  case 3: put(g, t, CHS_NAVSRC_IAP2, side, exit_angle, 0, CHS_MAN_CONTINUE, ang, CHS_SHARP_NORMAL, 0); break;
  case 4: put(g, t, CHS_NAVSRC_IAP2, side, exit_angle, 0, CHS_MAN_UTURN, ut, CHS_SHARP_NORMAL, 0); break;
  case 5: put(g, t, CHS_NAVSRC_IAP2, side, exit_angle, 0, CHS_MAN_CONTINUE, ang, CHS_SHARP_NORMAL, 0); break;
  case 6: put(g, t, CHS_NAVSRC_IAP2, side, exit_angle, 0, CHS_MAN_ROUNDABOUT, ang, CHS_SHARP_NORMAL, 1); break;
  case 7: put(g, t, CHS_NAVSRC_IAP2, side, exit_angle, 0, CHS_MAN_ROUNDABOUT_EXIT, ang, CHS_SHARP_NORMAL, 1); break;
  case 8: put(g, t, CHS_NAVSRC_IAP2, side, exit_angle, 0, CHS_MAN_RAMP_OFF, exit_angle ? ang : sd, CHS_SHARP_NORMAL, 0); break;
  case 9: put(g, t, CHS_NAVSRC_IAP2, side, exit_angle, 0, CHS_MAN_RAMP_ON, sd, CHS_SHARP_NORMAL, 0); break;
  case 10: put(g, t, CHS_NAVSRC_IAP2, side, exit_angle, 0, CHS_MAN_ARRIVE, none, CHS_SHARP_NORMAL, 0); break;
  case 11: put(g, t, CHS_NAVSRC_IAP2, side, exit_angle, 0, CHS_MAN_DEPART, none, CHS_SHARP_NORMAL, 0); break;
  case 12: put(g, t, CHS_NAVSRC_IAP2, side, exit_angle, 0, CHS_MAN_ARRIVE, none, CHS_SHARP_NORMAL, 0); break;
  case 13: put(g, t, CHS_NAVSRC_IAP2, side, exit_angle, 0, CHS_MAN_KEEP, CHS_DIR_LEFT, CHS_SHARP_NORMAL, 0); break;
  case 14: put(g, t, CHS_NAVSRC_IAP2, side, exit_angle, 0, CHS_MAN_KEEP, CHS_DIR_RIGHT, CHS_SHARP_NORMAL, 0); break;
  case 15:
  case 16:
  case 17: put(g, t, CHS_NAVSRC_IAP2, side, exit_angle, 0, CHS_MAN_FERRY, none, CHS_SHARP_NORMAL, 0); break;
  case 18: put(g, t, CHS_NAVSRC_IAP2, side, exit_angle, 0, CHS_MAN_UTURN, ut, CHS_SHARP_NORMAL, 0); break;
  case 19: put(g, t, CHS_NAVSRC_IAP2, side, exit_angle, 0, CHS_MAN_ROUNDABOUT, ang, CHS_SHARP_NORMAL, 1); break;
  case 20: put(g, t, CHS_NAVSRC_IAP2, side, exit_angle, 0, CHS_MAN_TURN, CHS_DIR_LEFT, CHS_SHARP_NORMAL, 0); break;
  case 21: put(g, t, CHS_NAVSRC_IAP2, side, exit_angle, 0, CHS_MAN_TURN, CHS_DIR_RIGHT, CHS_SHARP_NORMAL, 0); break;
  case 22: put(g, t, CHS_NAVSRC_IAP2, side, exit_angle, 0, CHS_MAN_RAMP_OFF, CHS_DIR_LEFT, CHS_SHARP_NORMAL, 0); break;
  case 23: put(g, t, CHS_NAVSRC_IAP2, side, exit_angle, 0, CHS_MAN_RAMP_OFF, CHS_DIR_RIGHT, CHS_SHARP_NORMAL, 0); break;
  case 24: put(g, t, CHS_NAVSRC_IAP2, side, exit_angle, 0, CHS_MAN_ARRIVE, CHS_DIR_LEFT, CHS_SHARP_NORMAL, 0); break;
  case 25: put(g, t, CHS_NAVSRC_IAP2, side, exit_angle, 0, CHS_MAN_ARRIVE, CHS_DIR_RIGHT, CHS_SHARP_NORMAL, 0); break;
  case 26: put(g, t, CHS_NAVSRC_IAP2, side, exit_angle, 0, CHS_MAN_UTURN, ut, CHS_SHARP_NORMAL, 0); break;
  case 27: put(g, t, CHS_NAVSRC_IAP2, side, exit_angle, 0, CHS_MAN_ARRIVE, none, CHS_SHARP_NORMAL, 0); break;
  case 47: put(g, t, CHS_NAVSRC_IAP2, side, exit_angle, 0, CHS_MAN_TURN, CHS_DIR_LEFT, CHS_SHARP_SHARP, 0); break;
  case 48: put(g, t, CHS_NAVSRC_IAP2, side, exit_angle, 0, CHS_MAN_TURN, CHS_DIR_RIGHT, CHS_SHARP_SHARP, 0); break;
  case 49: put(g, t, CHS_NAVSRC_IAP2, side, exit_angle, 0, CHS_MAN_TURN, CHS_DIR_LEFT, CHS_SHARP_SLIGHT, 0); break;
  case 50: put(g, t, CHS_NAVSRC_IAP2, side, exit_angle, 0, CHS_MAN_TURN, CHS_DIR_RIGHT, CHS_SHARP_SLIGHT, 0); break;
  case 51: put(g, t, CHS_NAVSRC_IAP2, side, exit_angle, 0, CHS_MAN_CONTINUE, none, CHS_SHARP_NORMAL, 0); break;
  case 52: put(g, t, CHS_NAVSRC_IAP2, side, exit_angle, 0, CHS_MAN_FORK, CHS_DIR_LEFT, CHS_SHARP_NORMAL, 0); break;
  case 53: put(g, t, CHS_NAVSRC_IAP2, side, exit_angle, 0, CHS_MAN_FORK, CHS_DIR_RIGHT, CHS_SHARP_NORMAL, 0); break;
  default:
    if (t >= 28 && t <= 46) {
      n = (uint8_t)(t - 27); /* roundabout exit 1..19 */
      put(g, t, CHS_NAVSRC_IAP2, side, exit_angle, n, CHS_MAN_ROUNDABOUT, ang, CHS_SHARP_NORMAL, 1);
      break;
    }
    g->maneuver = CHS_MAN_NONE;
    g->raw_type = t;
    g->source = CHS_NAVSRC_IAP2;
    g->side = side;
    g->angle = exit_angle;
    return CHS_E_ARG;
  }
  return CHS_OK;
}

int chs_from_android_auto(struct chs_guidance *g, uint16_t t, int16_t exit_angle, uint8_t exit_number, uint8_t side) {
  uint8_t ang = dir_by_angle(exit_angle);
  uint8_t none = CHS_DIR_NONE;

  if (!g)
    return CHS_E_ARG;
  switch (t) {
  case 1:  put(g, t, CHS_NAVSRC_ANDROID_AUTO, side, exit_angle, 0, CHS_MAN_DEPART, none, CHS_SHARP_NORMAL, 0); break;
  case 2:  put(g, t, CHS_NAVSRC_ANDROID_AUTO, side, exit_angle, 0, CHS_MAN_NAME_CHANGE, none, CHS_SHARP_NORMAL, 0); break;
  case 3:  put(g, t, CHS_NAVSRC_ANDROID_AUTO, side, exit_angle, 0, CHS_MAN_TURN, ang, CHS_SHARP_SLIGHT, 0); break;
  case 4:  put(g, t, CHS_NAVSRC_ANDROID_AUTO, side, exit_angle, 0, CHS_MAN_TURN, ang, CHS_SHARP_NORMAL, 0); break;
  case 5:  put(g, t, CHS_NAVSRC_ANDROID_AUTO, side, exit_angle, 0, CHS_MAN_TURN, ang, CHS_SHARP_SHARP, 0); break;
  case 6:  put(g, t, CHS_NAVSRC_ANDROID_AUTO, side, exit_angle, 0, CHS_MAN_UTURN, ang, CHS_SHARP_NORMAL, 0); break;
  case 7:  put(g, t, CHS_NAVSRC_ANDROID_AUTO, side, exit_angle, 0, CHS_MAN_RAMP_ON, ang, CHS_SHARP_NORMAL, 0); break;
  case 8:  put(g, t, CHS_NAVSRC_ANDROID_AUTO, side, exit_angle, 0, CHS_MAN_RAMP_OFF, ang, CHS_SHARP_NORMAL, 0); break;
  case 9:  put(g, t, CHS_NAVSRC_ANDROID_AUTO, side, exit_angle, 0, CHS_MAN_FORK, ang, CHS_SHARP_NORMAL, 0); break;
  case 10: put(g, t, CHS_NAVSRC_ANDROID_AUTO, side, exit_angle, 0, CHS_MAN_MERGE, ang, CHS_SHARP_NORMAL, 0); break;
  case 11: put(g, t, CHS_NAVSRC_ANDROID_AUTO, side, exit_angle, exit_number, CHS_MAN_ROUNDABOUT, ang, CHS_SHARP_NORMAL, 1); break;
  case 12: put(g, t, CHS_NAVSRC_ANDROID_AUTO, side, exit_angle, exit_number, CHS_MAN_ROUNDABOUT_EXIT, ang, CHS_SHARP_NORMAL, 1); break;
  case 13: put(g, t, CHS_NAVSRC_ANDROID_AUTO, side, exit_angle, exit_number, CHS_MAN_ROUNDABOUT, ang, CHS_SHARP_NORMAL, 1); break;
  case 14: put(g, t, CHS_NAVSRC_ANDROID_AUTO, side, exit_angle, 0, CHS_MAN_CONTINUE, none, CHS_SHARP_NORMAL, 0); break;
  case 16:
  case 17: put(g, t, CHS_NAVSRC_ANDROID_AUTO, side, exit_angle, 0, CHS_MAN_FERRY, none, CHS_SHARP_NORMAL, 0); break;
  case 19: put(g, t, CHS_NAVSRC_ANDROID_AUTO, side, exit_angle, 0, CHS_MAN_ARRIVE, none, CHS_SHARP_NORMAL, 0); break;
  default:
    /* 0 UNKNOWN, 15, 18 and anything above 19 are not in the protocol */
    g->maneuver = CHS_MAN_NONE;
    g->raw_type = t;
    g->source = CHS_NAVSRC_ANDROID_AUTO;
    g->side = side;
    g->angle = exit_angle;
    return CHS_E_ARG;
  }
  return CHS_OK;
}

/* androidx.car.app.navigation.model.Maneuver TYPE_* (public API, values from
 * developer.android.com/reference/androidx/car/app/navigation/model/Maneuver),
 * 0..50; 30 and 31 do not exist. The type carries the side, so direction comes
 * from the type; only the merge without a side and the roundabouts (whose
 * exit side is a matter of the angle) use the sign of the exit angle.
 *
 *   type   name                                   -> man             dir / sharp
 *     0    UNKNOWN                                 -> CHS_E_ARG
 *     1    DEPART                                  -> DEPART          -
 *     2    NAME_CHANGE                             -> NAME_CHANGE     -
 *     3/4  KEEP_LEFT / KEEP_RIGHT                  -> KEEP            L / R
 *     5/6  TURN_SLIGHT_LEFT / _RIGHT               -> TURN            L / R, SLIGHT
 *     7/8  TURN_NORMAL_LEFT / _RIGHT               -> TURN            L / R
 *     9/10 TURN_SHARP_LEFT / _RIGHT                -> TURN            L / R, SHARP
 *     11/12 U_TURN_LEFT / _RIGHT                   -> UTURN           L / R
 *     13..18 ON_RAMP_{SLIGHT,NORMAL,SHARP}_{LEFT,RIGHT} -> RAMP_ON    L / R, SLIGHT / - / SHARP
 *     19/20 ON_RAMP_U_TURN_LEFT / _RIGHT           -> RAMP_ON         L / R, SHARP
 *     21..24 OFF_RAMP_{SLIGHT,NORMAL}_{LEFT,RIGHT} -> RAMP_OFF        L / R, SLIGHT / -
 *     25/26 FORK_LEFT / FORK_RIGHT                 -> FORK            L / R
 *     27/28 MERGE_LEFT / MERGE_RIGHT               -> MERGE           L / R
 *     29   MERGE_SIDE_UNSPECIFIED                  -> MERGE           by angle
 *     32..35 ROUNDABOUT_ENTER_AND_EXIT_{CW,CW_WITH_ANGLE,CCW,CCW_WITH_ANGLE}
 *                                                  -> ROUNDABOUT      by angle, exit_number, junction 1
 *     36   STRAIGHT                                -> CONTINUE        -
 *     37/38 FERRY_BOAT / FERRY_TRAIN               -> FERRY           -
 *     39   DESTINATION                             -> ARRIVE          -
 *     40/41/42 DESTINATION_STRAIGHT / _LEFT / _RIGHT -> ARRIVE        - / L / R
 *     43/45 ROUNDABOUT_ENTER_CW / _CCW             -> ROUNDABOUT      by angle, junction 1
 *     44/46 ROUNDABOUT_EXIT_CW / _CCW              -> ROUNDABOUT_EXIT by angle, junction 1
 *     47/49 FERRY_BOAT_LEFT / FERRY_TRAIN_LEFT     -> FERRY           L
 *     48/50 FERRY_BOAT_RIGHT / FERRY_TRAIN_RIGHT   -> FERRY           R
 *   other -> CHS_E_ARG, maneuver CHS_MAN_NONE
 */
int chs_from_androidx(struct chs_guidance *g, uint16_t t, int16_t exit_angle, uint8_t exit_number, uint8_t side) {
  uint8_t ang = dir_by_angle(exit_angle);
  uint8_t none = CHS_DIR_NONE;
  const uint8_t S = CHS_NAVSRC_ANDROID_AUTO;
  uint8_t L = CHS_DIR_LEFT, R = CHS_DIR_RIGHT;
  uint8_t norm = CHS_SHARP_NORMAL, slight = CHS_SHARP_SLIGHT, sharp = CHS_SHARP_SHARP;

  if (!g)
    return CHS_E_ARG;
  switch (t) {
  case 1:  put(g, t, S, side, exit_angle, 0, CHS_MAN_DEPART, none, norm, 0); break;
  case 2:  put(g, t, S, side, exit_angle, 0, CHS_MAN_NAME_CHANGE, none, norm, 0); break;
  case 3:  put(g, t, S, side, exit_angle, 0, CHS_MAN_KEEP, L, norm, 0); break;
  case 4:  put(g, t, S, side, exit_angle, 0, CHS_MAN_KEEP, R, norm, 0); break;
  case 5:  put(g, t, S, side, exit_angle, 0, CHS_MAN_TURN, L, slight, 0); break;
  case 6:  put(g, t, S, side, exit_angle, 0, CHS_MAN_TURN, R, slight, 0); break;
  case 7:  put(g, t, S, side, exit_angle, 0, CHS_MAN_TURN, L, norm, 0); break;
  case 8:  put(g, t, S, side, exit_angle, 0, CHS_MAN_TURN, R, norm, 0); break;
  case 9:  put(g, t, S, side, exit_angle, 0, CHS_MAN_TURN, L, sharp, 0); break;
  case 10: put(g, t, S, side, exit_angle, 0, CHS_MAN_TURN, R, sharp, 0); break;
  case 11: put(g, t, S, side, exit_angle, 0, CHS_MAN_UTURN, L, norm, 0); break;
  case 12: put(g, t, S, side, exit_angle, 0, CHS_MAN_UTURN, R, norm, 0); break;
  case 13: put(g, t, S, side, exit_angle, 0, CHS_MAN_RAMP_ON, L, slight, 0); break;
  case 14: put(g, t, S, side, exit_angle, 0, CHS_MAN_RAMP_ON, R, slight, 0); break;
  case 15: put(g, t, S, side, exit_angle, 0, CHS_MAN_RAMP_ON, L, norm, 0); break;
  case 16: put(g, t, S, side, exit_angle, 0, CHS_MAN_RAMP_ON, R, norm, 0); break;
  case 17:
  case 19: put(g, t, S, side, exit_angle, 0, CHS_MAN_RAMP_ON, L, sharp, 0); break;
  case 18:
  case 20: put(g, t, S, side, exit_angle, 0, CHS_MAN_RAMP_ON, R, sharp, 0); break;
  case 21: put(g, t, S, side, exit_angle, 0, CHS_MAN_RAMP_OFF, L, slight, 0); break;
  case 22: put(g, t, S, side, exit_angle, 0, CHS_MAN_RAMP_OFF, R, slight, 0); break;
  case 23: put(g, t, S, side, exit_angle, 0, CHS_MAN_RAMP_OFF, L, norm, 0); break;
  case 24: put(g, t, S, side, exit_angle, 0, CHS_MAN_RAMP_OFF, R, norm, 0); break;
  case 25: put(g, t, S, side, exit_angle, 0, CHS_MAN_FORK, L, norm, 0); break;
  case 26: put(g, t, S, side, exit_angle, 0, CHS_MAN_FORK, R, norm, 0); break;
  case 27: put(g, t, S, side, exit_angle, 0, CHS_MAN_MERGE, L, norm, 0); break;
  case 28: put(g, t, S, side, exit_angle, 0, CHS_MAN_MERGE, R, norm, 0); break;
  case 29: put(g, t, S, side, exit_angle, 0, CHS_MAN_MERGE, ang, norm, 0); break;
  case 32:
  case 33:
  case 34:
  case 35: put(g, t, S, side, exit_angle, exit_number, CHS_MAN_ROUNDABOUT, ang, norm, 1); break;
  case 36: put(g, t, S, side, exit_angle, 0, CHS_MAN_CONTINUE, none, norm, 0); break;
  case 37:
  case 38: put(g, t, S, side, exit_angle, 0, CHS_MAN_FERRY, none, norm, 0); break;
  case 39: put(g, t, S, side, exit_angle, 0, CHS_MAN_ARRIVE, none, norm, 0); break;
  case 40: put(g, t, S, side, exit_angle, 0, CHS_MAN_ARRIVE, none, norm, 0); break;
  case 41: put(g, t, S, side, exit_angle, 0, CHS_MAN_ARRIVE, L, norm, 0); break;
  case 42: put(g, t, S, side, exit_angle, 0, CHS_MAN_ARRIVE, R, norm, 0); break;
  case 43:
  case 45: put(g, t, S, side, exit_angle, 0, CHS_MAN_ROUNDABOUT, ang, norm, 1); break;
  case 44:
  case 46: put(g, t, S, side, exit_angle, 0, CHS_MAN_ROUNDABOUT_EXIT, ang, norm, 1); break;
  case 47:
  case 49: put(g, t, S, side, exit_angle, 0, CHS_MAN_FERRY, L, norm, 0); break;
  case 48:
  case 50: put(g, t, S, side, exit_angle, 0, CHS_MAN_FERRY, R, norm, 0); break;
  default:
    /* 0 UNKNOWN, 30, 31 and anything above 50 are not in the class */
    g->maneuver = CHS_MAN_NONE;
    g->raw_type = t;
    g->source = S;
    g->side = side;
    g->angle = exit_angle;
    return CHS_E_ARG;
  }
  return CHS_OK;
}
