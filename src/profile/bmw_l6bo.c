/* bmw_l6bo.c - F01/F10-era and Rolls-Royce variants of the 6WB cluster.
 * Figures from docs/FAMILIES.md, section bmw-l6bo, and the common MOST section.
 * "Everything else" in that section is "?": those fields stay 0.
 */
#include "profile_internal.h"

const struct chs_profile chs_profile_bmw_l6bo = {
  .family = "bmw-l6bo",
  .display = {
    [CHS_DISPLAY_CLUSTER] = {
      .transport = CHS_TRANSPORT_MOST,  /* Transport: MOST; set S plus C00 */
      .most_inst = 0x00,                /* Common: instance 0x00 (no row names one) */
      .most_tx = 4,                     /* Common: default transmission type 4 */
      .most_tx_fallback = 0,
      .width = 960,                     /* Display 960x160 */
      .height = 160,
      .tone_day = CHS_PROFILE_TONES_152, /* colour table not known (HUD_COLOURS.md covers no L6BO unit): the tones 1.5.2 sends */
      .tone_night = CHS_PROFILE_TONES_152,
      .near_m_div10 = 30,               /* Near distance 300 m, "Common to every family" */
      .area = {
        [CHS_AREA_GUIDANCE] = {
          .kinds = CHS_KIND_DRAWING,         /* MOST: the unit takes the app's polygons and texts */
          .text_roles = CHS_PROFILE_ROLES_GUIDANCE, /* Handles: street, distance, unit */
          .poly_flags = CHS_POLY_FILLED | CHS_POLY_CONCAVE, /* Common: whole filled polygons, as 1.5.2 sends them */
          .poly_points_batch = 40,      /* Common */
          .poly_points_ctrl = 96, /* Common: 96 on the control channel, as 1.5.2 sends */
          /* no GUIDANCE box in FAMILIES.md: the documented guess (profile_internal.h) until measured */
          .box = CHS_PROFILE_GUESS_BOX,
          .buf_w = CHS_PROFILE_GUESS_BUF_W, .buf_h = CHS_PROFILE_GUESS_BUF_H,
          .src = CHS_SRC_GUESSED,
        },
        [CHS_AREA_SIDE] = {
          .kinds = CHS_KIND_DRAWING,
          .text_roles = CHS_PROFILE_ROLES_FRAME3, /* Frame 3 texts */
        },
      },
    },
    [CHS_DISPLAY_HUD] = {
      /* Only one display is listed for this family. */
      .transport = CHS_TRANSPORT_NONE,
      .most_inst = 0xFF,
      .most_tx = 0xFF,
      .near_m_div10 = 30,
    },
  },
};
