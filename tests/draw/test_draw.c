/* test_draw.c - the drawing helper (src/draw) through clusterhud_draw.h.
 *
 * chsd_guidance: every iAP2 type and neutral maneuver laid out in several areas (the 120x72 area with the arrow box 35,15 50x50; areas
 * of 10 points per polygon and of 4; areas with no arrow box; an outline-only area), text lines by role, the bar, progress and blink,
 * lanes. chsd_format_distance, chsd_widgets. The picture-for-picture parity with nbtevo-carplay-advanced 1.5.2 is parity.cpp.
 * Last, what the helper makes goes through the service's fit (src/render/fit.c): an area's own limits are kept by the helper, so the
 * service has nothing left to cut.
 * Usage: test_draw           exit 0 when everything holds.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "clusterhud_draw.h"
#include "render.h"

static int g_fail, g_checks;

#define CHECK(c)                                                                   \
  do {                                                                             \
    g_checks++;                                                                    \
    if (!(c)) {                                                                    \
      g_fail++;                                                                    \
      if (g_fail < 40)                                                             \
        printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c);                        \
    }                                                                              \
  } while (0)

#define CHECKF(c, ...)                                                             \
  do {                                                                             \
    g_checks++;                                                                    \
    if (!(c)) {                                                                    \
      g_fail++;                                                                    \
      if (g_fail < 40) {                                                           \
        printf("FAIL %s:%d: %s: ", __FILE__, __LINE__, #c);                        \
        printf(__VA_ARGS__);                                                       \
        printf("\n");                                                              \
      }                                                                            \
    }                                                                              \
  } while (0)

static struct chs_drawing D, D2;

/* ---- areas ------------------------------------------------------------------------------------------------------------------------ */

#define ROLES_ALL ((1u << CHS_TEXT_ROAD) | (1u << CHS_TEXT_DISTANCE) | (1u << CHS_TEXT_UNIT))

static struct chs_area_info mkarea(unsigned w, unsigned h, struct chs_box arrow, unsigned points, unsigned count, unsigned flags, unsigned roles)
{
  struct chs_area_info a;
  memset(&a, 0, sizeof a);
  a.installed = a.allowed = a.available = CHS_KIND_DRAWING;
  a.width = (uint16_t)w;
  a.height = (uint16_t)h;
  a.arrow = arrow;
  a.poly_points = (uint16_t)points;
  a.poly_count = (uint16_t)count;
  a.poly_flags = (uint8_t)flags;
  a.text_roles = (uint8_t)roles;
  a.text_slots = 3;
  return a;
}

static struct chs_box bx(int x, int y, unsigned w, unsigned h)
{
  struct chs_box b;
  b.x = (int16_t)x;
  b.y = (int16_t)y;
  b.w = (uint16_t)w;
  b.h = (uint16_t)h;
  return b;
}

/* the areas the tests go through */
struct areadef {
  const char *name;
  struct chs_area_info a;
};
static struct areadef g_areas[8];
static unsigned g_nareas;

static void mkareas(void)
{
  struct chs_box none = bx(0, 0, 0, 0);
  unsigned i = 0;
  g_areas[i].name = "120x72 arrow 35,15 50x50, whole polygons of 96";
  g_areas[i++].a = mkarea(120, 72, bx(35, 15, 50, 50), 96, 64, CHS_POLY_FILLED | CHS_POLY_CONCAVE, ROLES_ALL);
  g_areas[i].name = "120x72 arrow 35,15 50x50, convex pieces of 10 points";
  g_areas[i++].a = mkarea(120, 72, bx(35, 15, 50, 50), 10, 64, CHS_POLY_FILLED, ROLES_ALL);
  g_areas[i].name = "240x160 arrow 70,20 100x100 (6WA), 10 points, 40 polygons";
  g_areas[i++].a = mkarea(240, 160, bx(70, 20, 100, 100), 10, 40, CHS_POLY_FILLED, (1u << CHS_TEXT_ROAD) | (1u << CHS_TEXT_DISTANCE));
  g_areas[i].name = "240x160 arrow 66,18 100x125 (6WB), 8 points";
  g_areas[i++].a = mkarea(240, 160, bx(66, 18, 100, 125), 8, 64, CHS_POLY_FILLED, ROLES_ALL);
  g_areas[i].name = "no arrow box, 200x100, 4 points";
  g_areas[i++].a = mkarea(200, 100, none, 4, 64, CHS_POLY_FILLED, 0);
  g_areas[i].name = "no arrow box, 80x120 portrait, concave allowed";
  g_areas[i++].a = mkarea(80, 120, none, 0, 0, CHS_POLY_FILLED | CHS_POLY_CONCAVE, 0);
  g_areas[i].name = "outline only 120x72";
  g_areas[i++].a = mkarea(120, 72, bx(35, 15, 50, 50), 96, 64, CHS_POLY_OUTLINE | CHS_POLY_CONCAVE, ROLES_ALL);
  g_nareas = i;
}

/* the box the arrow gets in an area */
static struct chs_box arrow_box(const struct chs_area_info *a)
{
  if (a->arrow.w)
    return a->arrow;
  {
    unsigned s = a->width < a->height ? a->width : a->height;
    return bx((int)(a->width - s) / 2, (int)(a->height - s) / 2, s, s);
  }
}

/* ---- checks on a drawing ----------------------------------------------------------------------------------------------------------- */

static int cross(struct chs_pt o, struct chs_pt a, struct chs_pt b)
{
  return (a.x - o.x) * (b.y - o.y) - (a.y - o.y) * (b.x - o.x);
}

static int convex_poly(const struct chs_drawing *d, unsigned i)
{
  const struct chs_pt *p = &d->pt[d->poly[i].first];
  unsigned n = d->poly[i].n, k;
  int pos = 0, neg = 0;
  for (k = 0; k < n; k++) {
    int c = cross(p[k], p[(k + 1) % n], p[(k + 2) % n]);
    pos |= c > 0;
    neg |= c < 0;
  }
  return !(pos && neg);
}

/* structure, tones, limits of the area, the box */
static int well_formed(const struct chs_drawing *d, const struct chs_area_info *a, struct chs_box box, char *why, size_t wn)
{
  unsigned i, j, at = 0, M = a->poly_points ? a->poly_points : 96, cap = a->poly_count ? a->poly_count : CHS_DRAW_POLYS;
  if (d->n_poly > CHS_DRAW_POLYS || d->n_pt > CHS_DRAW_POINTS || d->n_poly > cap) {
    snprintf(why, wn, "%u polygons %u points (cap %u)", d->n_poly, d->n_pt, cap);
    return 0;
  }
  for (i = 0; i < d->n_poly; i++) {
    const struct chs_draw_poly *q = &d->poly[i];
    if (q->first != at || q->n < 3 || q->n > M || q->tone > CHS_TONE_EFFECT || q->colour != 0) {
      snprintf(why, wn, "polygon %u: first %u (want %u) n %u (limit %u) tone %u", i, q->first, at, q->n, M, q->tone);
      return 0;
    }
    at += q->n;
    if (!(a->poly_flags & CHS_POLY_CONCAVE) && !convex_poly(d, i)) {
      snprintf(why, wn, "polygon %u is concave in a convex-only area", i);
      return 0;
    }
    for (j = 0; j < q->n; j++) {
      const struct chs_pt *p = &d->pt[q->first + j];
      if (p->x < box.x || p->y < box.y || p->x > box.x + (int)box.w || p->y > box.y + (int)box.h) {
        snprintf(why, wn, "polygon %u point %u (%d,%d) outside %d,%d %ux%u", i, j, p->x, p->y, box.x, box.y, box.w, box.h);
        return 0;
      }
    }
  }
  if (at != d->n_pt) {
    snprintf(why, wn, "n_pt %u, polygons use %u", d->n_pt, at);
    return 0;
  }
  return 1;
}

static const struct chs_draw_text *text_of(const struct chs_drawing *d, unsigned role)
{
  unsigned i;
  for (i = 0; i < d->n_text; i++)
    if (d->text[i].role == role)
      return &d->text[i];
  return 0;
}

static struct chs_guidance iap2(unsigned type, int angle, unsigned side)
{
  struct chs_guidance g;
  memset(&g, 0, sizeof g);
  g.state = CHS_NAV_ACTIVE;
  g.source = CHS_NAVSRC_IAP2;
  g.raw_type = (uint16_t)type;
  g.angle = (int16_t)angle;
  g.side = (uint8_t)side;
  g.distance_m = 350;
  strcpy(g.road, "Hauptstrasse");
  return g;
}

static const struct chsd_opts kFilled = { 1, 0, 0, 0, 0, { 0, 0, 0 } };

/* ---- chsd_guidance ----------------------------------------------------------------------------------------------------------------- */

static void test_every_type_every_area(void)
{
  unsigned ai, t, side, k;
  for (ai = 0; ai < g_nareas; ai++) {
    const struct chs_area_info *a = &g_areas[ai].a;
    struct chs_box box = arrow_box(a);
    unsigned bad = 0, empty = 0, total = 0;
    char why[160] = "";
    for (t = 0; t < 54; t++)
      for (side = 0; side < 2; side++)
        for (k = 0; k < 4; k++) {
          struct chs_guidance g = iap2(t, k == 1 ? 40 : k == 2 ? -100 : 0, side);
          struct chsd_opts o = kFilled;
          char w[160];
          int r;
          g.n_lanes = k == 3 ? 3 : 0;
          g.lanes[0].shapes = CHS_LANE_LEFT;
          g.lanes[1].shapes = CHS_LANE_STRAIGHT | CHS_LANE_RIGHT;
          g.lanes[1].take = CHS_LANE_STRAIGHT;
          g.lanes[2].shapes = CHS_LANE_STRAIGHT;
          g.lanes[2].take = CHS_LANE_STRAIGHT;
          o.lanes = k == 3;
          o.progress = k == 2 ? 140 : 0;
          o.filled = (a->poly_flags & CHS_POLY_FILLED) != 0;
          r = chsd_guidance(&g, a, &o, &D);
          total++;
          if (r != CHS_OK || !D.n_poly) {
            empty++;
            continue;
          }
          if (!well_formed(&D, a, box, w, sizeof w)) {
            if (!bad)
              snprintf(why, sizeof why, "type %u side %u variant %u: %s", t, side, k, w);
            bad++;
          }
        }
    CHECKF(!bad && !empty, "%s: %u of %u pictures wrong (%s), %u empty", g_areas[ai].name, bad, total, why, empty);
  }
}

static void test_neutral(void)
{
  struct chs_area_info a = g_areas[0].a;
  struct chs_guidance g, h;
  unsigned m, x0, x1, y0, y1, i, ok_man = 0;
  int r;
  memset(&g, 0, sizeof g);
  g.state = CHS_NAV_ACTIVE;
  g.distance_m = 120;
  g.raw_type = 0xFFFF;
  for (m = 1; m < CHS_MAN_COUNT; m++) {
    g.maneuver = (uint16_t)m;
    g.direction = CHS_DIR_RIGHT;
    g.exit_number = m == CHS_MAN_ROUNDABOUT ? 2 : 0;
    r = chsd_guidance(&g, &a, &kFilled, &D);
    if (r == CHS_OK && D.n_poly)
      ok_man++;
  }
  CHECKF(ok_man == CHS_MAN_COUNT - 1, "%u of %u neutral maneuvers drew an arrow", ok_man, CHS_MAN_COUNT - 1);
  /* no maneuver: no arrow, but the words are still there */
  memset(&g, 0, sizeof g);
  g.maneuver = CHS_MAN_NONE;
  g.raw_type = 0xFFFF;
  g.distance_m = 80;
  strcpy(g.road, "Ring");
  r = chsd_guidance(&g, &a, &kFilled, &D);
  CHECK(r == CHS_OK && D.n_poly == 0 && D.n_pt == 0 && text_of(&D, CHS_TEXT_ROAD) && !strcmp(text_of(&D, CHS_TEXT_ROAD)->text, "Ring"));
  /* a turn right and a turn left are mirror images of each other */
  memset(&g, 0, sizeof g);
  g.maneuver = CHS_MAN_TURN;
  g.raw_type = 0xFFFF;
  g.direction = CHS_DIR_RIGHT;
  h = g;
  h.direction = CHS_DIR_LEFT;
  r = chsd_guidance(&g, &a, &kFilled, &D);
  CHECK(r == CHS_OK && D.n_poly > 0);
  r = chsd_guidance(&h, &a, &kFilled, &D2);
  CHECK(r == CHS_OK && D2.n_poly == D.n_poly);
  x0 = y0 = 9999;
  x1 = y1 = 0;
  for (i = 0; i < D.n_pt; i++) {
    x0 = (unsigned)D.pt[i].x < x0 ? (unsigned)D.pt[i].x : x0;
    x1 = (unsigned)D.pt[i].x > x1 ? (unsigned)D.pt[i].x : x1;
    y0 = (unsigned)D.pt[i].y < y0 ? (unsigned)D.pt[i].y : y0;
    y1 = (unsigned)D.pt[i].y > y1 ? (unsigned)D.pt[i].y : y1;
  }
  CHECK(x1 > x0 && y1 > y0 && x0 >= 35 && x1 <= 85 && y0 >= 15 && y1 <= 65);
  /* the neutral right turn is the iAP2 right turn */
  g = iap2(2, 0, 0);
  r = chsd_guidance(&g, &a, &kFilled, &D2);
  {
    struct chs_guidance n;
    memset(&n, 0, sizeof n);
    n.maneuver = CHS_MAN_TURN;
    n.direction = CHS_DIR_RIGHT;
    n.raw_type = 0xFFFF;
    n.distance_m = 350;
    strcpy(n.road, "Hauptstrasse");
    r = chsd_guidance(&n, &a, &kFilled, &D);
    CHECK(r == CHS_OK && D.n_pt == D2.n_pt && D.n_poly == D2.n_poly && !memcmp(D.pt, D2.pt, D.n_pt * sizeof D.pt[0]));
  }
}

static void test_layout(void)
{
  struct chs_guidance g = iap2(2, 0, 0);
  struct chs_area_info a;
  unsigned i;
  int r;
  /* the 120x72 area: the arrow fills its box 35,15 50x50 and stays inside it */
  a = g_areas[0].a;
  r = chsd_guidance(&g, &a, &kFilled, &D);
  CHECK(r == CHS_OK && D.n_poly > 0);
  {
    int x0 = 999, y0 = 999, x1 = -999, y1 = -999;
    for (i = 0; i < D.n_pt; i++) {
      x0 = D.pt[i].x < x0 ? D.pt[i].x : x0;
      x1 = D.pt[i].x > x1 ? D.pt[i].x : x1;
      y0 = D.pt[i].y < y0 ? D.pt[i].y : y0;
      y1 = D.pt[i].y > y1 ? D.pt[i].y : y1;
    }
    CHECKF(x0 >= 35 && x1 <= 85 && y0 >= 15 && y1 <= 65 && x1 - x0 >= 20 && y1 - y0 >= 30, "bounds %d,%d-%d,%d", x0, y0, x1, y1);
  }
  /* the picture is the same when the arrow box is the whole 6WA box: identity mapping, so the glyph's own numbers */
  a = g_areas[2].a;
  r = chsd_guidance(&g, &a, &kFilled, &D);
  CHECK(r == CHS_OK && D.n_poly > 0);
  for (i = 0; i < D.n_pt; i++)
    CHECK(D.pt[i].x >= 70 && D.pt[i].x <= 170 && D.pt[i].y >= 20 && D.pt[i].y <= 120);
  /* no arrow box: the largest square, centred, and not stretched */
  a = g_areas[4].a; /* 200x100 */
  r = chsd_guidance(&g, &a, &kFilled, &D);
  CHECK(r == CHS_OK && D.n_poly > 0);
  {
    int x0 = 999, x1 = -999, y0 = 999, y1 = -999;
    for (i = 0; i < D.n_pt; i++) {
      x0 = D.pt[i].x < x0 ? D.pt[i].x : x0;
      x1 = D.pt[i].x > x1 ? D.pt[i].x : x1;
      y0 = D.pt[i].y < y0 ? D.pt[i].y : y0;
      y1 = D.pt[i].y > y1 ? D.pt[i].y : y1;
    }
    CHECKF(x0 >= 50 && x1 <= 150 && y0 >= 0 && y1 <= 100, "centred square: %d,%d-%d,%d", x0, y0, x1, y1);
    CHECKF((x0 + x1) / 2 >= 90 && (x0 + x1) / 2 <= 110, "centred in x: %d", (x0 + x1) / 2);
  }
  a = g_areas[5].a; /* 80x120 portrait: the square sits in the middle of the height */
  r = chsd_guidance(&g, &a, &kFilled, &D);
  CHECK(r == CHS_OK);
  for (i = 0; i < D.n_pt; i++)
    CHECK(D.pt[i].x >= 0 && D.pt[i].x <= 80 && D.pt[i].y >= 20 && D.pt[i].y <= 100);
  /* an arrow box that sticks out of the area is cut back to it */
  a = mkarea(100, 60, bx(60, 30, 100, 100), 96, 64, CHS_POLY_FILLED | CHS_POLY_CONCAVE, 0);
  r = chsd_guidance(&g, &a, &kFilled, &D);
  CHECK(r == CHS_OK && D.n_poly > 0);
  for (i = 0; i < D.n_pt; i++)
    CHECK(D.pt[i].x >= 60 && D.pt[i].x <= 100 && D.pt[i].y >= 30 && D.pt[i].y <= 60);
  /* nothing to draw into */
  a = mkarea(1, 1, bx(0, 0, 0, 0), 96, 64, CHS_POLY_FILLED, 0);
  CHECK(chsd_guidance(&g, &a, &kFilled, &D) == CHS_E_ARG);
  a = g_areas[0].a;
  a.installed = CHS_KIND_GUIDANCE;
  CHECK(chsd_guidance(&g, &a, &kFilled, &D) == CHS_E_UNSUPPORTED);
  a.installed = 0;
  CHECK(chsd_guidance(&g, &a, &kFilled, &D) == CHS_E_UNSUPPORTED);
  a = g_areas[0].a;
  CHECK(chsd_guidance(0, &a, &kFilled, &D) == CHS_E_ARG && chsd_guidance(&g, 0, &kFilled, &D) == CHS_E_ARG &&
        chsd_guidance(&g, &a, 0, &D) == CHS_E_ARG && chsd_guidance(&g, &a, &kFilled, 0) == CHS_E_ARG);
}

static void test_limits(void)
{
  struct chs_guidance g;
  struct chs_area_info a;
  unsigned t, pts, over = 0, tested = 0;
  memset(&g, 0, sizeof g);
  /* every point limit from 3 up: no polygon is longer, convex ones are convex, the count stays under the area's */
  for (pts = 3; pts <= 12; pts++)
    for (t = 0; t < 54; t += 1) {
      char w[160];
      g = iap2(t, 60, t & 1);
      a = mkarea(120, 72, bx(35, 15, 50, 50), pts, 64, CHS_POLY_FILLED, 0);
      if (chsd_guidance(&g, &a, &kFilled, &D) != CHS_OK)
        continue;
      tested++;
      if (!well_formed(&D, &a, a.arrow, w, sizeof w)) {
        over++;
        if (over < 4)
          printf("  limits: points %u type %u: %s\n", pts, t, w);
      }
    }
  CHECKF(tested > 400 && !over, "%u of %u pictures broke their area's limits", over, tested);
  /* the same with whole polygons allowed */
  over = tested = 0;
  for (pts = 3; pts <= 12; pts++)
    for (t = 0; t < 54; t += 1) {
      char w[160];
      g = iap2(t, -60, t & 1);
      a = mkarea(120, 72, bx(35, 15, 50, 50), pts, 64, CHS_POLY_FILLED | CHS_POLY_CONCAVE, 0);
      if (chsd_guidance(&g, &a, &kFilled, &D) != CHS_OK)
        continue;
      tested++;
      if (!well_formed(&D, &a, a.arrow, w, sizeof w))
        over++;
    }
  CHECKF(tested > 400 && !over, "whole: %u of %u pictures broke their area's limits", over, tested);
  /* the polygon count: pictures are cut off from the end, never beyond it; a roundabout with lanes needs more than 8 */
  g = iap2(30, 90, 0);
  g.n_lanes = 4;
  g.lanes[0].shapes = CHS_LANE_LEFT;
  g.lanes[1].shapes = CHS_LANE_STRAIGHT;
  g.lanes[2].shapes = CHS_LANE_STRAIGHT;
  g.lanes[3].shapes = CHS_LANE_RIGHT;
  {
    struct chsd_opts o = kFilled;
    unsigned cap;
    o.lanes = 1;
    for (cap = 1; cap <= 12; cap++) {
      a = mkarea(120, 72, bx(35, 15, 50, 50), 10, cap, CHS_POLY_FILLED, 0);
      CHECK(chsd_guidance(&g, &a, &o, &D) == CHS_OK && D.n_poly == cap);
    }
  }
  /* point and polygon limits of 0 mean "not given": the largest the struct holds */
  a = mkarea(120, 72, bx(35, 15, 50, 50), 0, 0, CHS_POLY_FILLED | CHS_POLY_CONCAVE, 0);
  g = iap2(2, 0, 0);
  CHECK(chsd_guidance(&g, &a, &kFilled, &D) == CHS_OK && D.n_poly >= 1 && D.n_poly <= CHS_DRAW_POLYS);
  /* filled or outline as the area allows */
  a = g_areas[6].a;
  CHECK(chsd_guidance(&g, &a, &kFilled, &D) == CHS_OK && D.n_poly > 0);
  for (t = 0; t < D.n_poly; t++)
    CHECK(!(D.poly[t].flags & CHS_DRAW_FILLED)); /* the unit only outlines: asked filled, got outline */
  a = g_areas[0].a;
  {
    struct chsd_opts o = kFilled;
    o.filled = 0;
    a.poly_flags = CHS_POLY_FILLED | CHS_POLY_OUTLINE | CHS_POLY_CONCAVE;
    CHECK(chsd_guidance(&g, &a, &o, &D) == CHS_OK && D.n_poly > 0);
    for (t = 0; t < D.n_poly; t++)
      CHECK(!(D.poly[t].flags & CHS_DRAW_FILLED)); /* the app asked for outlines and the unit can */
    a.poly_flags = CHS_POLY_FILLED | CHS_POLY_CONCAVE;
    CHECK(chsd_guidance(&g, &a, &o, &D) == CHS_OK);
    for (t = 0; t < D.n_poly; t++)
      CHECK(D.poly[t].flags & CHS_DRAW_FILLED); /* ... and when the unit cannot, filled */
  }
}

static void test_effects_lanes(void)
{
  struct chs_guidance g = iap2(2, 0, 0);
  struct chs_area_info a = g_areas[0].a;
  struct chsd_opts o = kFilled;
  unsigned i, n0, n1, eff;
  int r;
  /* progress: a part of the arrow in the effect tone, all of it at 255, none at 0 */
  r = chsd_guidance(&g, &a, &o, &D);
  CHECK(r == CHS_OK);
  for (i = 0; i < D.n_poly; i++)
    CHECK(D.poly[i].tone != CHS_TONE_EFFECT);
  o.progress = 128;
  r = chsd_guidance(&g, &a, &o, &D);
  eff = 0;
  n0 = 0;
  for (i = 0; i < D.n_poly; i++) {
    eff += D.poly[i].tone == CHS_TONE_EFFECT;
    n0 += D.poly[i].tone == CHS_TONE_ROUTE;
  }
  CHECKF(r == CHS_OK && eff > 0 && n0 > 0, "half: %u effect %u route", eff, n0);
  o.progress = 255;
  r = chsd_guidance(&g, &a, &o, &D);
  n0 = 0;
  for (i = 0; i < D.n_poly; i++)
    n0 += D.poly[i].tone == CHS_TONE_ROUTE;
  CHECK(r == CHS_OK && n0 == 0);
  /* blink: the whole maneuver in the effect tone (the context stays) */
  o.progress = 0;
  o.blink = 1;
  r = chsd_guidance(&g, &a, &o, &D);
  n0 = 0;
  for (i = 0; i < D.n_poly; i++)
    n0 += D.poly[i].tone == CHS_TONE_ROUTE;
  CHECK(r == CHS_OK && n0 == 0 && D.n_poly > 0);
  o.blink = 0;
  /* lanes: more polygons with lanes asked, the same without, none when the box is small */
  g.n_lanes = 3;
  g.lanes[0].shapes = CHS_LANE_LEFT;
  g.lanes[1].shapes = CHS_LANE_STRAIGHT | CHS_LANE_RIGHT;
  g.lanes[1].take = CHS_LANE_STRAIGHT;
  g.lanes[2].shapes = CHS_LANE_STRAIGHT;
  g.lanes[2].take = CHS_LANE_STRAIGHT;
  r = chsd_guidance(&g, &a, &o, &D);
  n0 = D.n_poly;
  o.lanes = 1;
  r = chsd_guidance(&g, &a, &o, &D);
  n1 = D.n_poly;
  CHECKF(r == CHS_OK && n1 > n0 + 2, "lanes: %u -> %u polygons", n0, n1);
  {
    int low = 0;
    for (i = 0; i < D.n_pt; i++)
      low |= D.pt[i].y > 15 + 35; /* the strip sits under the arrow */
    CHECK(low);
  }
  a = mkarea(120, 72, bx(35, 15, 20, 20), 96, 64, CHS_POLY_FILLED | CHS_POLY_CONCAVE, 0);
  r = chsd_guidance(&g, &a, &o, &D);
  n1 = D.n_poly;
  o.lanes = 0;
  r = chsd_guidance(&g, &a, &o, &D);
  CHECKF(r == CHS_OK && n1 == D.n_poly, "a 20x20 box takes no lanes: %u vs %u", n1, D.n_poly);
  /* the service's urgency is carried into the drawing */
  g.urgent = CHS_URGENT_HIGH;
  CHECK(chsd_guidance(&g, &a, &o, &D) == CHS_OK && D.urgent == CHS_URGENT_HIGH);
}

static void test_texts_bar(void)
{
  struct chs_guidance g = iap2(2, 0, 0);
  struct chs_area_info a = g_areas[0].a;
  struct chsd_opts o = kFilled;
  const struct chs_draw_text *t;
  unsigned i;
  /* all three roles */
  CHECK(chsd_guidance(&g, &a, &o, &D) == CHS_OK && D.n_text == 3);
  t = text_of(&D, CHS_TEXT_ROAD);
  CHECK(t && !strcmp(t->text, "Hauptstrasse") && t->colour == 0);
  t = text_of(&D, CHS_TEXT_DISTANCE);
  CHECK(t && !strcmp(t->text, "350"));
  t = text_of(&D, CHS_TEXT_UNIT);
  CHECK(t && !strcmp(t->text, "m"));
  /* the road after the maneuver, else the road driven now, else an empty line (it blanks the old one) */
  g.road[0] = 0;
  strcpy(g.now_road, "Ring");
  chsd_guidance(&g, &a, &o, &D);
  CHECK(!strcmp(text_of(&D, CHS_TEXT_ROAD)->text, "Ring"));
  g.now_road[0] = 0;
  chsd_guidance(&g, &a, &o, &D);
  CHECK(text_of(&D, CHS_TEXT_ROAD) && !text_of(&D, CHS_TEXT_ROAD)->text[0]);
  /* a distance in kilometres, the phone's own words, UTF-8 kept whole */
  g.distance_m = 1450;
  strcpy(g.road, "Stra\xc3\x9f" "e des 17. Juni");
  chsd_guidance(&g, &a, &o, &D);
  CHECK(!strcmp(text_of(&D, CHS_TEXT_DISTANCE)->text, "1.4") && !strcmp(text_of(&D, CHS_TEXT_UNIT)->text, "km"));
  CHECK(!strcmp(text_of(&D, CHS_TEXT_ROAD)->text, "Stra\xc3\x9f" "e des 17. Juni"));
  strcpy(g.dist_text, "0.9");
  g.dist_unit = CHS_UNIT_MI;
  chsd_guidance(&g, &a, &o, &D);
  CHECK(!strcmp(text_of(&D, CHS_TEXT_DISTANCE)->text, "0.9") && !strcmp(text_of(&D, CHS_TEXT_UNIT)->text, "mi"));
  g.dist_text[0] = 0;
  /* a long road fits the line whole (the guidance holds 95 bytes, the line 95) */
  memset(g.road, 'a', 94);
  g.road[94] = 0;
  chsd_guidance(&g, &a, &o, &D);
  CHECK(strlen(text_of(&D, CHS_TEXT_ROAD)->text) == 94);
  /* an area with one line for the distance: number and unit together */
  a = mkarea(120, 72, bx(35, 15, 50, 50), 96, 64, CHS_POLY_FILLED, 1u << CHS_TEXT_DISTANCE);
  g = iap2(2, 0, 0);
  CHECK(chsd_guidance(&g, &a, &o, &D) == CHS_OK && D.n_text == 1 && D.text[0].role == CHS_TEXT_DISTANCE && !strcmp(D.text[0].text, "350 m"));
  /* only the roads: one line; none: no text at all, and the unit line lacking is an unsupported role never sent */
  a.text_roles = 1u << CHS_TEXT_ROAD;
  CHECK(chsd_guidance(&g, &a, &o, &D) == CHS_OK && D.n_text == 1 && D.text[0].role == CHS_TEXT_ROAD);
  a.text_roles = 0;
  CHECK(chsd_guidance(&g, &a, &o, &D) == CHS_OK && D.n_text == 0);
  a.text_roles = (1u << CHS_TEXT_UNIT) | (1u << CHS_TEXT_LINE1);
  CHECK(chsd_guidance(&g, &a, &o, &D) == CHS_OK && D.n_text == 0); /* a unit line alone has no number to go with; line 1 is for widgets */
  /* the bar: what is left of the step, only when asked and the area has one */
  a = g_areas[0].a;
  g.step_m = 500;
  g.distance_m = 125;
  CHECK(chsd_guidance(&g, &a, &o, &D) == CHS_OK && D.bar == CHS_DRAW_NO_BAR);
  o.bar = 1;
  CHECK(chsd_guidance(&g, &a, &o, &D) == CHS_OK && D.bar == CHS_DRAW_NO_BAR); /* the area has no bar */
  a.bar = 1;
  CHECK(chsd_guidance(&g, &a, &o, &D) == CHS_OK && D.bar == 63);
  g.distance_m = 500;
  chsd_guidance(&g, &a, &o, &D);
  CHECK(D.bar == 254);
  g.distance_m = 0;
  chsd_guidance(&g, &a, &o, &D);
  CHECK(D.bar == 0);
  g.distance_m = 900; /* beyond the step: full */
  chsd_guidance(&g, &a, &o, &D);
  CHECK(D.bar == 254);
  g.step_m = 0; /* the step's length unknown */
  chsd_guidance(&g, &a, &o, &D);
  CHECK(D.bar == CHS_DRAW_NO_BAR);
  g.step_m = 100000;
  g.distance_m = 99999;
  chsd_guidance(&g, &a, &o, &D);
  CHECK(D.bar == 253);
  /* no distance (CHS_DIST_NONE): blank distance and unit lines (they blank the old ones), no bar, the arrow still drawn */
  g.distance_m = CHS_DIST_NONE;
  CHECK(chsd_guidance(&g, &a, &o, &D) == CHS_OK && D.bar == CHS_DRAW_NO_BAR && D.n_poly > 0);
  CHECK(text_of(&D, CHS_TEXT_DISTANCE) && !text_of(&D, CHS_TEXT_DISTANCE)->text[0]);
  CHECK(text_of(&D, CHS_TEXT_UNIT) && !text_of(&D, CHS_TEXT_UNIT)->text[0]);
  strcpy(g.dist_text, "4");
  g.dist_unit = CHS_UNIT_KM;
  CHECK(chsd_guidance(&g, &a, &o, &D) == CHS_OK && !text_of(&D, CHS_TEXT_DISTANCE)->text[0]); /* no distance wins over a text */
  g.dist_text[0] = 0;
  /* a drawing always starts clean: nothing of an earlier picture stays */
  memset(&D, 0x77, sizeof D);
  g = iap2(2, 0, 0);
  o.bar = 0;
  CHECK(chsd_guidance(&g, &a, &o, &D) == CHS_OK && D.bar == CHS_DRAW_NO_BAR && D.n_text == 3);
  for (i = 0; i < D.n_text; i++)
    CHECK(D.text[i].colour == 0 && D.text[i].reserved[0] == 0);
}

/* ---- chsd_format_distance ------------------------------------------------------------------------------------------------------- */

static void dist(uint32_t m, const char *text, uint8_t unit, const char *want_n, const char *want_u)
{
  struct chs_guidance g;
  char n[16], u[8];
  memset(&g, 0, sizeof g);
  g.distance_m = m;
  g.dist_unit = unit;
  if (text)
    strcpy(g.dist_text, text);
  chsd_format_distance(&g, n, sizeof n, u, sizeof u);
  CHECKF(!strcmp(n, want_n) && !strcmp(u, want_u), "%u '%s' -> '%s' '%s' (want '%s' '%s')", (unsigned)m, text ? text : "", n, u, want_n, want_u);
}

static void test_distance(void)
{
  struct chs_guidance g;
  char n[3], u[2];
  dist(0, 0, 0, "0", "m");
  dist(50, 0, 0, "50", "m");
  dist(350, 0, 0, "350", "m");
  dist(999, 0, 0, "999", "m");
  dist(1000, 0, 0, "1.0", "km");
  dist(1450, 0, 0, "1.4", "km");
  dist(3961, 0, 0, "3.9", "km");
  dist(12345, 0, 0, "12.3", "km");
  dist(1234567, 0, 0, "1234.5", "km");
  dist(350, "350", CHS_UNIT_M, "350", "m");
  dist(5000, "1.4", CHS_UNIT_MI, "1.4", "mi");
  dist(5000, " 800", CHS_UNIT_FT, "800", "ft");
  dist(5000, "50", CHS_UNIT_YD, "50", "yd");
  dist(5000, "4", CHS_UNIT_KM, "4", "km");
  dist(5000, "4", CHS_UNIT_NONE, "4", "");
  dist(CHS_DIST_NONE, 0, 0, "", "");      /* no distance: both empty */
  dist(CHS_DIST_NONE, "4", CHS_UNIT_KM, "", "");
  /* small buffers never overrun, null ones are left alone */
  memset(&g, 0, sizeof g);
  g.distance_m = 12345;
  chsd_format_distance(&g, n, sizeof n, u, sizeof u);
  CHECK(strlen(n) <= 2 && strlen(u) <= 1);
  chsd_format_distance(&g, 0, 0, 0, 0);
  chsd_format_distance(0, n, sizeof n, u, sizeof u);
  CHECK(!n[0] && !u[0]);
}

/* ---- chsd_widgets ---------------------------------------------------------------------------------------------------------------- */

static struct chsd_widget mkw(unsigned style, const char *label, int32_t v, const char *unit)
{
  struct chsd_widget w;
  memset(&w, 0, sizeof w);
  w.style = (uint8_t)style;
  w.value = v;
  w.min = 0;
  w.max = 100;
  strcpy(w.label, label);
  strcpy(w.unit, unit);
  return w;
}

#define LINES3 ((1u << CHS_TEXT_LINE1) | (1u << CHS_TEXT_LINE2) | (1u << CHS_TEXT_LINE3))

static void test_widgets(void)
{
  struct chsd_widget w[8];
  struct chs_area_info a;
  unsigned i, b;
  int r;
  const unsigned sizes[4][2] = { { 120, 72 }, { 100, 100 }, { 60, 40 }, { 300, 200 } };
  /* numbers and text go into the text lines, in order, none into polygons */
  a = mkarea(120, 72, bx(0, 0, 0, 0), 96, 64, CHS_POLY_FILLED | CHS_POLY_CONCAVE, LINES3);
  w[0] = mkw(CHSD_STYLE_NUMBER, "Oil", 104, "\xc2\xb0" "C");
  w[1] = mkw(CHSD_STYLE_TEXT, "", 0, "");
  strcpy(w[1].text, "Park assist off");
  w[2] = mkw(CHSD_STYLE_NUMBER, "Boost", 1045, "bar");
  w[2].decimals = 1;
  w[3] = mkw(CHSD_STYLE_NUMBER, "", -5, "");
  w[3].decimals = 1;
  w[4] = mkw(CHSD_STYLE_NUMBER, "T", 5, "");
  w[4].decimals = 2;
  w[5] = mkw(CHSD_STYLE_NUMBER, "V", -1234, "V");
  w[5].decimals = 2;
  w[6] = mkw(CHSD_STYLE_TEXT, "Gear", 0, "");
  strcpy(w[6].text, "D3");
  r = chsd_widgets(w, 7, &a, &D);
  CHECKF(r == 3 && D.n_poly == 0 && D.n_text == 3, "three lines: %d shown, %u texts", r, D.n_text); /* three lines in the area: the fourth does not fit */
  CHECK(!strcmp(D.text[0].text, "Oil 104 \xc2\xb0" "C") && D.text[0].role == CHS_TEXT_LINE1);
  CHECK(!strcmp(D.text[1].text, "Park assist off") && D.text[1].role == CHS_TEXT_LINE2);
  CHECK(!strcmp(D.text[2].text, "Boost 104.5 bar") && D.text[2].role == CHS_TEXT_LINE3);
  a.text_roles = (1u << CHS_TEXT_LINE1) | (1u << CHS_TEXT_LINE3) | (1u << CHS_TEXT_ROAD); /* lines the area has, not the ones it counts */
  r = chsd_widgets(&w[3], 4, &a, &D);
  CHECKF(r == 2 && D.n_text == 2 && D.text[0].role == CHS_TEXT_LINE1 && D.text[1].role == CHS_TEXT_LINE3, "line roles: %d, %u texts", r, D.n_text);
  CHECK(!strcmp(D.text[0].text, "-0.5") && !strcmp(D.text[1].text, "T 0.05"));
  a.text_roles = LINES3;
  w[0] = mkw(CHSD_STYLE_NUMBER, "V", -1234, "V");
  w[0].decimals = 2;
  r = chsd_widgets(w, 1, &a, &D);
  CHECK(r == 1 && !strcmp(D.text[0].text, "V -12.34 V"));
  w[0] = mkw(CHSD_STYLE_TEXT, "Gear", 0, "");
  strcpy(w[0].text, "D3");
  r = chsd_widgets(w, 1, &a, &D);
  CHECK(r == 1 && !strcmp(D.text[0].text, "Gear D3"));
  /* an area with no lines takes no reading; with no widgets, an empty drawing */
  a.text_roles = ROLES_ALL;
  CHECK(chsd_widgets(w, 1, &a, &D) == 0 && D.n_text == 0 && D.n_poly == 0);
  CHECK(chsd_widgets(w, 0, &a, &D) == 0 && D.n_text == 0 && D.bar == CHS_DRAW_NO_BAR);
  a.text_roles = LINES3;
  CHECK(chsd_widgets(0, 1, &a, &D) == CHS_E_ARG && chsd_widgets(w, 1, 0, &D) == CHS_E_ARG && chsd_widgets(w, 1, &a, 0) == CHS_E_ARG);
  a.installed = CHS_KIND_GUIDANCE;
  CHECK(chsd_widgets(w, 1, &a, &D) == CHS_E_UNSUPPORTED);
  /* a graphic widget does not need a line: a bar without its label is still a bar */
  a = mkarea(120, 72, bx(0, 0, 0, 0), 96, 64, CHS_POLY_FILLED | CHS_POLY_CONCAVE, 0);
  w[0] = mkw(CHSD_STYLE_BAR, "Fuel", 60, "%");
  r = chsd_widgets(w, 1, &a, &D);
  CHECK(r == 1 && D.n_poly == 2 && D.n_text == 0);
  /* graphics widgets in each box, every limit */
  for (b = 0; b < 4; b++) {
    unsigned st, vals, m;
    static const unsigned styles[3] = { CHSD_STYLE_BAR, CHSD_STYLE_ARC, CHSD_STYLE_SERIES };
    for (st = 0; st < 3; st++)
      for (vals = 0; vals < 4; vals++)
        for (m = 0; m < 3; m++) {
          char what[96], why[160] = "";
          unsigned k;
          struct chs_area_info p = mkarea(sizes[b][0], sizes[b][1], bx(0, 0, 0, 0), m == 2 ? 4 : 96, m == 2 ? 16 : 64,
                                          m == 1 ? CHS_POLY_FILLED : CHS_POLY_FILLED | CHS_POLY_CONCAVE, LINES3);
          w[0] = mkw(styles[st], "Fuel", vals == 0 ? 0 : vals == 1 ? 35 : vals == 2 ? 100 : 250, "%");
          w[0].n_series = 32;
          for (k = 0; k < 32; k++)
            w[0].series[k] = (int16_t)(vals == 3 ? 50 : (k * 7 + vals * 13) % 100);
          if (vals == 2)
            w[0].max = w[0].min; /* no range: the series is scaled to what it holds */
          snprintf(what, sizeof what, "widget style %u area %u vals %u mode %u", styles[st], b, vals, m);
          r = chsd_widgets(w, 1, &p, &D);
          CHECKF(r == 1 && D.n_text == 1 && D.n_poly >= 1, "%s: %d", what, r);
          CHECKF(well_formed(&D, &p, bx(0, 0, p.width, p.height), why, sizeof why), "%s: %s", what, why);
          if (styles[st] == CHSD_STYLE_BAR)
            CHECKF(!strncmp(D.text[0].text, "Fuel ", 5), "%s", what);
        }
  }
  /* a bar at 50 %: the value polygon about half as wide as the track, in the route tone over a context track */
  {
    int tw, vw, minx, maxx;
    unsigned k;
    a = mkarea(120, 72, bx(0, 0, 0, 0), 96, 64, CHS_POLY_FILLED | CHS_POLY_CONCAVE, LINES3);
    w[0] = mkw(CHSD_STYLE_BAR, "Fuel", 50, "%");
    chsd_widgets(w, 1, &a, &D);
    CHECK(D.n_poly == 2 && D.poly[0].tone == CHS_TONE_CONTEXT && D.poly[1].tone == CHS_TONE_ROUTE);
    minx = 9999;
    maxx = -9999;
    for (k = 0; k < D.poly[0].n; k++) {
      int x = D.pt[D.poly[0].first + k].x;
      minx = x < minx ? x : minx;
      maxx = x > maxx ? x : maxx;
    }
    tw = maxx - minx;
    minx = 9999;
    maxx = -9999;
    for (k = 0; k < D.poly[1].n; k++) {
      int x = D.pt[D.poly[1].first + k].x;
      minx = x < minx ? x : minx;
      maxx = x > maxx ? x : maxx;
    }
    vw = maxx - minx;
    CHECKF(vw * 2 >= tw - 4 && vw * 2 <= tw + 2, "track %d value %d", tw, vw);
  }
  /* stacking: four graphics widgets use the four bands, the fifth does not fit */
  a = mkarea(100, 100, bx(0, 0, 0, 0), 96, 64, CHS_POLY_FILLED | CHS_POLY_CONCAVE, LINES3);
  for (i = 0; i < 6; i++)
    w[i] = mkw(CHSD_STYLE_BAR, "B", (int32_t)(i * 20), "");
  r = chsd_widgets(w, 6, &a, &D);
  CHECKF(r == 4 && D.n_poly == 7 && D.n_text == 3, "bars: %d shown, %u polygons, %u lines", r, D.n_poly, D.n_text); /* four bands; three lines, the fourth bar goes without */
  a.text_roles = 0;
  r = chsd_widgets(w, 6, &a, &D);
  CHECKF(r == 4 && D.n_poly == 7 && D.n_text == 0, "bars with no lines: %d shown, %u polygons", r, D.n_poly); /* the first bar is at 0: track only */
  a.text_roles = LINES3;
  /* the polygon limit leaves widgets out from the end */
  a.poly_count = 3;
  for (i = 0; i < 4; i++)
    w[i] = mkw(CHSD_STYLE_BAR, "B", 80, "");
  r = chsd_widgets(w, 4, &a, &D);
  CHECKF(D.n_poly <= 3 && r == 1, "polys %u shown %d", D.n_poly, r);
  /* the longest text line a widget can make */
  a = mkarea(100, 100, bx(0, 0, 0, 0), 96, 64, CHS_POLY_FILLED, LINES3);
  w[0] = mkw(CHSD_STYLE_TEXT, "", 0, "");
  for (i = 0; i < 11; i++)
    strcat(w[0].text, "\xc3\xa4\xc3\xb6"); /* 44 bytes */
  strcat(w[0].label, "\xc3\xa4\xc3\xb6\xc3\xa4\xc3\xb6\xc3\xa4\xc3\xb6"); /* 12 bytes */
  r = chsd_widgets(w, 1, &a, &D);
  CHECK(r == 1 && strlen(D.text[0].text) == 12 + 1 + 44);
  /* more widgets than slots: only eight are looked at */
  a = mkarea(100, 100, bx(0, 0, 0, 0), 96, 64, CHS_POLY_FILLED, 0);
  {
    struct chsd_widget many[12];
    for (i = 0; i < 12; i++)
      many[i] = mkw(CHSD_STYLE_BAR, "x", 50, "");
    r = chsd_widgets(many, 12, &a, &D);
    CHECK(r == 4);
  }
  /* an area of text lines only (0 x 0): one line per widget, graphic ones too, no polygons */
  a = mkarea(0, 0, bx(0, 0, 0, 0), 0, 0, 0, LINES3);
  w[0] = mkw(CHSD_STYLE_NUMBER, "Oil", 104, "\xc2\xb0" "C");
  w[1] = mkw(CHSD_STYLE_BAR, "Boost", 18, "bar");
  w[1].decimals = 1;
  w[2] = mkw(CHSD_STYLE_TEXT, "", 0, "");
  strcpy(w[2].text, "Park assist off");
  w[3] = mkw(CHSD_STYLE_ARC, "Fuel", 60, "%");
  r = chsd_widgets(w, 4, &a, &D);
  CHECKF(r == 3 && D.n_poly == 0 && D.n_pt == 0 && D.n_text == 3 && D.bar == CHS_DRAW_NO_BAR, "text only: %d shown, %u polys, %u texts", r, D.n_poly, D.n_text);
  CHECK(!strcmp(D.text[0].text, "Oil 104 \xc2\xb0" "C") && D.text[0].role == CHS_TEXT_LINE1);
  CHECK(!strcmp(D.text[1].text, "Boost 1.8 bar") && D.text[1].role == CHS_TEXT_LINE2);
  CHECK(!strcmp(D.text[2].text, "Park assist off") && D.text[2].role == CHS_TEXT_LINE3);
  /* only the lines the area has; a widget with no line left is left out */
  a.text_roles = (1u << CHS_TEXT_LINE2) | (1u << CHS_TEXT_ROAD);
  r = chsd_widgets(w, 4, &a, &D);
  CHECK(r == 1 && D.n_text == 1 && D.text[0].role == CHS_TEXT_LINE2 && !strcmp(D.text[0].text, "Oil 104 \xc2\xb0" "C") && D.n_poly == 0);
  a.text_roles = 0;
  CHECK(chsd_widgets(w, 4, &a, &D) == 0 && D.n_text == 0 && D.n_poly == 0);
  CHECK(chsd_widgets(w, 0, &a, &D) == 0);
  /* cut to text_chars characters, in the middle of no UTF-8 character */
  a.text_roles = LINES3;
  a.text_chars = 5;
  w[0] = mkw(CHSD_STYLE_TEXT, "", 0, "");
  strcpy(w[0].text, "\xc3\xa4\xc3\xb6\xc3\xbc\xc3\x9f" "abcdef"); /* four two-byte characters, then six */
  r = chsd_widgets(w, 1, &a, &D);
  CHECK(r == 1 && !strcmp(D.text[0].text, "\xc3\xa4\xc3\xb6\xc3\xbc\xc3\x9f" "a"));
  a.text_chars = 20;
  r = chsd_widgets(w, 1, &a, &D);
  CHECK(r == 1 && strlen(D.text[0].text) == 8 + 6);
  a.text_chars = 0; /* unknown: the whole line */
  r = chsd_widgets(w, 1, &a, &D);
  CHECK(r == 1 && strlen(D.text[0].text) == 8 + 6);
  a.installed = CHS_KIND_GUIDANCE;
  CHECK(chsd_widgets(w, 1, &a, &D) == CHS_E_UNSUPPORTED);
  /* a size on one side only is no text-only area */
  a = mkarea(0, 40, bx(0, 0, 0, 0), 96, 64, CHS_POLY_FILLED, LINES3);
  CHECK(chsd_widgets(w, 1, &a, &D) == CHS_E_ARG);
}

/* ---- the helper's pictures go through the service's fit as they are ------------------------------------------------------------------ */

static void test_through_fit(void)
{
  unsigned ai, t, bad = 0, total = 0;
  for (ai = 0; ai < g_nareas; ai++) {
    const struct chs_area_info *a = &g_areas[ai].a;
    struct chs_fit f;
    memset(&f, 0, sizeof f);
    f.box = bx(0, 0, a->width, a->height);
    f.max_points = a->poly_points;
    f.max_polys = a->poly_count;
    f.convex_only = !(a->poly_flags & CHS_POLY_CONCAVE);
    f.straight_first = 0; /* the service's rule for the MINI digital cluster; the helper does not know it */
    f.outline_only = !(a->poly_flags & CHS_POLY_FILLED);
    for (t = 0; t < 54; t++) {
      struct chs_guidance g = iap2(t, 30, t & 1);
      struct chsd_opts o = kFilled;
      struct chs_limit lim;
      o.filled = (a->poly_flags & CHS_POLY_FILLED) != 0;
      if (chsd_guidance(&g, a, &o, &D) != CHS_OK || !D.n_poly)
        continue;
      total++;
      if (chs_fit_check(&D, &f, &lim) != CHS_OK || chs_fit_drawing(&D, &f, &D2) != (int)D.n_poly || D2.n_pt != D.n_pt)
        bad++;
    }
  }
  CHECKF(total > 300 && !bad, "%u of %u helper pictures needed more than a move", bad, total);
}

int main(void)
{
  mkareas();
  test_every_type_every_area();
  test_neutral();
  test_layout();
  test_limits();
  test_effects_lanes();
  test_texts_bar();
  test_distance();
  test_widgets();
  test_through_fit();
  printf("draw: %d checks, %d failed\n", g_checks, g_fail);
  return g_fail ? 1 : 0;
}
