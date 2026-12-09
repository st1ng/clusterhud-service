/* mini_digital.c - MINI F5x/F60 digital cluster (IC_MID-G3_5, unit 6690).
 * Every figure is from docs/FAMILIES.md, section mini-digital, or from the
 * "Common to every MOST family" section. Fields not listed are 0: no figure.
 */
#include "profile_internal.h"

const struct chs_profile chs_profile_mini_digital = {
  .family = "mini-digital",
  .quirks = CHS_QUIRK_POLY_FIRST_POINT | CHS_QUIRK_NO_TX0,
  /* POLY_FIRST_POINT: a filled polygon whose first point lies on a straight
   * upward edge stops the display; drop straight-line points before sending.
   * NO_TX0: type 0 answers ErrorAck 0x41, type 4 only. */
  .display = {
    [CHS_DISPLAY_CLUSTER] = {
      .transport = CHS_TRANSPORT_MOST,
      .most_inst = 0x00,        /* Transport: MOST, instance 0x00 */
      .most_tx = 4,             /* Transport: type 4, then type 1 (no type 0) */
      .most_tx_fallback = 1,
      .width = 368,             /* Displays: cluster 368x480 */
      .height = 480,
      /* Colours: one map for all (5 = green); every tone in 5, as this profile has sent since it was written */
      .tone_day = { 5, 5, 5 },
      .tone_night = { 5, 5, 5 },
      /* Colour table: docs/HUD_COLOURS.md, MINI digital cluster: all eight tables of the unit hold the same bytes, so day, night,
       * display and coding change nothing. Index 10 draws nothing (written 0). */
      .colours = 12,
      .palette_src = CHS_SRC_PROFILE,
      .palette_day = { 0xFCFCFC, 0xFCFCFC, 0x64F000, 0x434343, 0xFCFCFC, 0x64F000, 0xFCFCFC, 0xFCFCFC, 0xFCFCFC, 0x000000, CHS_COLOUR_TRANSPARENT, 0xFC5C00 },
      .palette_night = { 0xFCFCFC, 0xFCFCFC, 0x64F000, 0x434343, 0xFCFCFC, 0x64F000, 0xFCFCFC, 0xFCFCFC, 0xFCFCFC, 0x000000, CHS_COLOUR_TRANSPARENT, 0xFC5C00 },
      .near_m_div10 = 30,       /* Near distance 300 m, "Common to every family" */
      .area = {
        [CHS_AREA_GUIDANCE] = {
          .kinds = CHS_KIND_DRAWING,         /* MOST: the unit takes the app's polygons and texts */
          .text_roles = CHS_PROFILE_ROLES_GUIDANCE, /* Handles: street, distance, unit */
          .poly_flags = CHS_POLY_FILLED | CHS_POLY_OUTLINE, /* Polygons: kinds 2 and 3 only (filled: see quirk) */
          .poly_points_batch = 40,       /* Common: 40 points in a batch */
          .poly_points_ctrl = 10,        /* Common: mini-digital 10 points per record on the control channel */
          /* no GUIDANCE box or buffer in FAMILIES.md: the documented guess (profile_internal.h) until measured */
          .box = CHS_PROFILE_GUESS_BOX,
          .buf_w = CHS_PROFILE_GUESS_BUF_W, .buf_h = CHS_PROFILE_GUESS_BUF_H,
          .src = CHS_SRC_GUESSED,
        },
        /* Bitmap format C05 0x83 has no consumer in the HMI: no BITMAP or MAP kind. */
        [CHS_AREA_SIDE] = {
          .kinds = CHS_KIND_DRAWING,
          .text_roles = CHS_PROFILE_ROLES_FRAME3, /* Frame 3 texts */
        },
      },
    },
    [CHS_DISPLAY_HUD] = {
      /* Displays: HUD 480x240 when fitted. No transport row, so none is set. */
      .transport = CHS_TRANSPORT_NONE,
      .most_inst = 0xFF,
      .most_tx = 0xFF,
      .width = 480,
      .height = 240,
      .near_m_div10 = 30,
    },
  },
};
