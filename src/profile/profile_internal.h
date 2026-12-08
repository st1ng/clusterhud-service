/* profile_internal.h - helpers shared by the family profile files (package H).
 * Not part of the contract: the public lookups are in backend.h.
 */
#ifndef CHS_PROFILE_INTERNAL_H
#define CHS_PROFILE_INTERNAL_H

#include "backend.h"

/* A drawing box given by its two corners, the way docs/FAMILIES.md writes
 * "(x0,y0)-(x1,y1)". Width and height are compile-time subtractions. */
#define CHS_PROFILE_BOX(x0, y0, x1, y1) \
  { (x0), (y0), (uint16_t)((x1) - (x0)), (uint16_t)((y1) - (y0)) }

/* Text lines a drawing may fill: the GUIDANCE frame's street, distance and
 * unit; frame 3's two texts in SIDE (FAMILIES.md rows "Handles", "Frame 3"). */
#define CHS_PROFILE_ROLES_GUIDANCE \
  ((uint8_t)((1u << CHS_TEXT_ROAD) | (1u << CHS_TEXT_DISTANCE) | (1u << CHS_TEXT_UNIT)))
#define CHS_PROFILE_ROLES_FRAME3 ((uint8_t)((1u << CHS_TEXT_LINE1) | (1u << CHS_TEXT_LINE2)))

/* The documented guess for a MOST GUIDANCE picture that has no figure of its own (mini-digital, the 6WA's HUD, bmw-l6bo,
 * generic-most): BMW's arrow at the 6WA cluster's (70,20)-(170,120) in a buffer of 170x120, FAMILIES.md bmw-6wa "GUIDANCE box ...
 * when the buffer is 170x120 or larger" (what 1.5.2 drew into before a set-up or a size answer). Reported as CHS_SRC_GUESSED
 * (`src`) until the back end measures the buffer. tools/check_profiles.py checks these numbers against the bmw-6wa section. */
#define CHS_PROFILE_GUESS_BOX CHS_PROFILE_BOX(70, 20, 170, 120)
#define CHS_PROFILE_GUESS_BUF_W 170
#define CHS_PROFILE_GUESS_BUF_H 120

/* Tones of the MOST families whose colour table is not known: route 4, context 3, effect 5, the indexes 1.5.2 sends on every unit
 * (docs/HUD_COLOURS.md "What the plugin sends"; FAMILIES.md "Common to every MOST family", row "Tones"). */
#define CHS_PROFILE_TONES_152 { 4, 3, 5 }

/* Bit for one area on the same display (for shares / covers fields). */
#define CHS_PROFILE_AREA_BIT(a) (1u << (a))

extern const struct chs_profile chs_profile_mini_f5x_hud;
extern const struct chs_profile chs_profile_mini_digital;
extern const struct chs_profile chs_profile_bmw_6wa;
extern const struct chs_profile chs_profile_bmw_6wb;
extern const struct chs_profile chs_profile_bmw_l6bo;
extern const struct chs_profile chs_profile_g30_mid;
extern const struct chs_profile chs_profile_g30_high;
extern const struct chs_profile chs_profile_rr_bo;
extern const struct chs_profile chs_profile_supra_mid;
extern const struct chs_profile chs_profile_generic_most;
extern const struct chs_profile chs_profile_generic_someip;

#endif
