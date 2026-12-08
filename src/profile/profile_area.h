/* profile_area.h - what a profile says about an area before anything is measured, shared by every back end (package H).
 *
 * One set of drawing defaults: the MOST back end and the null back end (which adapters test against) both start their
 * chs_area_info from chs_profile_area_info(), so the two report the same figures for a family until the MOST back end
 * measures or learns something (buffer size, handles, a transmission type fallback). The tone -> palette index mapping the
 * MOST back end draws with is chs_profile_tone(), the same profile data chs_area_info reports as tone_day / tone_night.
 * Not a contract file.
 */
#ifndef CHS_PROFILE_AREA_H
#define CHS_PROFILE_AREA_H

#include "backend.h"

/* The weaker of two CHS_SRC_* (MEASURED < PROFILE < GUESSED); 0 counts as PROFILE. */
uint8_t chs_src_weaker(uint8_t a, uint8_t b);

/* The handles a MOST terminal serving display d (HUDTerminal instance inst) starts from: the display's own, else those of another
 * display of the profile with the same instance, else the 6WB's (layout6wb) or the 6WA's cluster handles; NULL if none. */
const struct chs_profile_handles *chs_profile_handles_of(const struct chs_profile *p, uint8_t d, uint8_t inst, int layout6wb);

/* Frame 3, its junction view and its two texts: the handles' own, else the 6WB's when `frame` is in the 6WB numbering (0x17..0x25),
 * else the 6WA's (= the F54's). */
struct chs_profile_names { uint16_t frame3, jv[2], side[2]; };
void chs_profile_names_of(uint16_t frame, const struct chs_profile_handles *h, struct chs_profile_names *n);

/* The palette index a tone (CHS_TONE_*) is drawn in: tone_day by day (night == 0), tone_night at night and while day / night is
 * not known (night < 0), as 1.5.2's hudFill did on the 6WB's HUD. */
uint8_t chs_profile_tone(const struct chs_profile_display *pd, uint8_t tone, int night);

/* Points in one polygon at transmission type tx: the GUIDANCE area's batch figure for type 4, the control-channel one otherwise,
 * 96 without a figure (1.5.2), at most 98 (one record of at most 400 bytes). */
uint16_t chs_profile_poly_points(const struct chs_profile_display *pd, uint8_t tx);

/* Polygons in one picture: only a MOST GUIDANCE area that takes drawings has any; the profile's figure, at most CHS_DRAW_POLYS. */
uint16_t chs_profile_poly_count(const struct chs_profile_display *pd, uint8_t area);

/* Time one average drawing takes at transmission type tx and pacing pace_ms (0: 110 ms): the profile's figure, else type 4 100 ms a
 * batch, type 1 40 ms a call, type 0 a call per pace_ms; GUIDANCE about 12 calls, SIDE 2 (FAMILIES.md "Time per drawing"). */
uint16_t chs_profile_refresh_ms(const struct chs_profile_display *pd, uint8_t area, uint8_t tx, uint16_t pace_ms);

/* The text roles of an area that have a handle among the starting handles (GUIDANCE: street, distance, unit; SIDE: frame 3's two
 * texts); a back end that learns handles may offer more later. */
uint8_t chs_profile_text_roles(const struct chs_profile *p, uint8_t d, uint8_t area);

/* chs_area_info from the profile alone. installed = the profile's kinds (a back end masks what it does not offer), allowed and
 * available 0 (state: the back end's). For MOST, at the profile's default transmission type and pacing. */
void chs_profile_area_info(const struct chs_profile *p, uint8_t d, uint8_t area, struct chs_area_info *out);

#endif
