/* clusterhud_draw.h - optional helper library for apps that have no renderer
 * of their own: standard turn arrows, lanes and gauges as a struct chs_drawing
 * to pass to chs_draw(). Runs in the app, never in the service. An app with
 * its own look does not need it.
 *
 * Static library libclusterhud-draw.a, or compile src/draw into the app.
 * Same build rules as the client: integer only, no allocation, no blocking.
 * Not re-entrant (static work memory): call it from one thread.
 * MIT licence.
 */
#ifndef CLUSTERHUD_DRAW_H
#define CLUSTERHUD_DRAW_H

#include "clusterhud.h"

#ifdef __cplusplus
extern "C" {
#endif

struct chsd_opts {
  uint8_t filled;      /* 1 filled shapes, 0 outlines; pick by chs_area_info.poly_flags */
  uint8_t lanes;       /* 1: add lane pictures when the box has room */
  uint8_t progress;    /* 0..255: how much of the approach is driven, shown in CHS_TONE_EFFECT; 0 none */
  uint8_t blink;       /* 1: this phase shows the whole maneuver in CHS_TONE_EFFECT; the app alternates 1 and 0 */
  uint8_t bar;         /* 1: set chs_drawing.bar to the share of the step still ahead (254 at its start, 0 at the maneuver) when the area has a bar */
  uint8_t reserved[3];
};

/* Arrow (and lanes), road, distance and unit lines for one guidance state,
 * laid out for the area described by `info` (its box, point limits and text
 * roles). With source iAP2 and a raw_type the shapes are those of
 * nbtevo-carplay-advanced 1.5.x. Returns CHS_OK, or CHS_E_UNSUPPORTED when
 * the area takes no drawing. */
int chsd_guidance(const struct chs_guidance *g, const struct chs_area_info *info,
                  const struct chsd_opts *o, struct chs_drawing *out);

/* Number and unit as chsd_guidance words them: dist_text/dist_unit when
 * given, else from distance_m (metres below 1000, then one decimal km). */
void chsd_format_distance(const struct chs_guidance *g, char *number, unsigned nsize, char *unit, unsigned usize);

/* Gauges. */
enum { CHSD_STYLE_NUMBER = 0, CHSD_STYLE_BAR = 1, CHSD_STYLE_ARC = 2, CHSD_STYLE_TEXT = 3, CHSD_STYLE_SERIES = 4 };

struct chsd_widget {
  uint8_t  style;      /* CHSD_STYLE_* */
  uint8_t  n_series;   /* entries used in series[], oldest first */
  uint8_t  decimals;   /* value, min, max are scaled by 10^decimals */
  uint8_t  reserved;
  int32_t  value, min, max;
  char     label[16];
  char     unit[8];
  char     text[48];   /* for CHSD_STYLE_TEXT */
  int16_t  series[32];
};

/* Lays n widgets, most important first, into the area: numbers and texts
 * into the text lines the area has, bars / arcs / series as polygons. Widgets
 * that do not fit are left out from the end; returns how many were laid out,
 * or a CHS_E_*. An area of 0 x 0 (text lines only) gets one line per widget,
 * "label value unit", cut to the area's text length. Staleness is the app's:
 * leave a widget out when its reading is old. */
int chsd_widgets(const struct chsd_widget *w, unsigned n, const struct chs_area_info *info, struct chs_drawing *out);

#ifdef __cplusplus
}
#endif
#endif
