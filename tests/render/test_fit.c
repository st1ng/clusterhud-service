/* test_fit.c - chs_fit_check / chs_fit_drawing (src/render/fit.c) through render.h.
 *
 * The promise of fitting is "the same pixels": polygons are cut and split, never changed. So the tests rasterise on the host, before
 * and after, and compare. The raster is the closed set of every point of a grid twice as fine as the unit's (pixel corners, pixel
 * centres and edge middles), so a polygon and the union of the pieces cut from it must agree on every one of them, edges included.
 * Polygons: hand-made ones (arrow, L, U, comb, rectangles with extra points, circles, both windings) and random ones (star-shaped
 * and rectilinear, concave, with collinear points), cut for many point limits, with and without the convex-only rule.
 * Also: first-point rotation, translation, every refusal with the limit it names, check and fit agreeing, the text and bar passed on.
 * Usage: test_fit            exit 0 when everything holds.
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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

static struct chs_drawing A, B;
static uint32_t g_seed = 987654321u;
static uint32_t rnd(void)
{
  g_seed ^= g_seed << 13;
  g_seed ^= g_seed >> 17;
  g_seed ^= g_seed << 5;
  return g_seed;
}

/* ---- the oracle ------------------------------------------------------------------------------------------------------------------ */

#define BW 240
#define BH 160
#define GW (2 * BW + 1)
#define GH (2 * BH + 1)
static uint8_t gridA[GW * GH], gridB[GW * GH];

static long long crs(long long ax, long long ay, long long bx, long long by, long long cx, long long cy)
{
  return (bx - ax) * (cy - ay) - (by - ay) * (cx - ax);
}

/* q (doubled coordinates) in or on the polygon (points doubled here) */
static int in_closed(const struct chs_pt *p, unsigned n, long long qx, long long qy)
{
  int in = 0;
  unsigned i;
  for (i = 0; i < n; i++) {
    long long ax = 2 * p[i].x, ay = 2 * p[i].y, bx = 2 * p[(i + 1) % n].x, by = 2 * p[(i + 1) % n].y;
    if (crs(ax, ay, bx, by, qx, qy) == 0 && qx >= (ax < bx ? ax : bx) && qx <= (ax > bx ? ax : bx) && qy >= (ay < by ? ay : by) &&
        qy <= (ay > by ? ay : by))
      return 1;
    if ((ay > qy) != (by > qy)) {
      long long lhs = (qx - ax) * (by - ay), rhs = (qy - ay) * (bx - ax);
      if (by > ay ? lhs < rhs : lhs > rhs)
        in = !in;
    }
  }
  return in;
}

/* every grid point covered by the drawing, shifted back by (dx, dy) */
static void raster(const struct chs_drawing *d, int dx, int dy, uint8_t *grid)
{
  unsigned i, j;
  memset(grid, 0, GW * GH);
  for (i = 0; i < d->n_poly; i++) {
    const struct chs_pt *p = &d->pt[d->poly[i].first];
    struct chs_pt q[CHS_DRAW_POINTS];
    int x0 = 9999, y0 = 9999, x1 = -9999, y1 = -9999, X, Y;
    for (j = 0; j < d->poly[i].n; j++) {
      q[j].x = (int16_t)(p[j].x - dx);
      q[j].y = (int16_t)(p[j].y - dy);
      x0 = q[j].x < x0 ? q[j].x : x0;
      x1 = q[j].x > x1 ? q[j].x : x1;
      y0 = q[j].y < y0 ? q[j].y : y0;
      y1 = q[j].y > y1 ? q[j].y : y1;
    }
    for (Y = 2 * y0; Y <= 2 * y1; Y++)
      for (X = 2 * x0; X <= 2 * x1; X++)
        if (X >= 0 && X < GW && Y >= 0 && Y < GH && in_closed(q, d->poly[i].n, X, Y))
          grid[Y * GW + X] = 1;
  }
}

static int simple_edges(const struct chs_pt *p, unsigned n) /* no two edges touch but neighbours at their shared end */
{
  unsigned i, j;
  for (i = 0; i < n; i++)
    for (j = i + 1; j < n; j++) {
      long long ax = p[i].x, ay = p[i].y, bx = p[(i + 1) % n].x, by = p[(i + 1) % n].y;
      long long cx = p[j].x, cy = p[j].y, dx = p[(j + 1) % n].x, dy = p[(j + 1) % n].y;
      int adj = (j == i + 1) || (i == 0 && j == n - 1);
      long long d1 = crs(ax, ay, bx, by, cx, cy), d2 = crs(ax, ay, bx, by, dx, dy), d3 = crs(cx, cy, dx, dy, ax, ay),
                d4 = crs(cx, cy, dx, dy, bx, by);
      if (ax == bx && ay == by)
        return 0; /* repeated point */
      if (((d1 > 0) != (d2 > 0)) && d1 && d2 && ((d3 > 0) != (d4 > 0)) && d3 && d4)
        return 0;
      if (!adj) {
        if ((d1 == 0 && cx >= (ax < bx ? ax : bx) && cx <= (ax > bx ? ax : bx) && cy >= (ay < by ? ay : by) && cy <= (ay > by ? ay : by)) ||
            (d2 == 0 && dx >= (ax < bx ? ax : bx) && dx <= (ax > bx ? ax : bx) && dy >= (ay < by ? ay : by) && dy <= (ay > by ? ay : by)) ||
            (d3 == 0 && ax >= (cx < dx ? cx : dx) && ax <= (cx > dx ? cx : dx) && ay >= (cy < dy ? cy : dy) && ay <= (cy > dy ? cy : dy)) ||
            (d4 == 0 && bx >= (cx < dx ? cx : dx) && bx <= (cx > dx ? cx : dx) && by >= (cy < dy ? cy : dy) && by <= (cy > dy ? cy : dy)))
          return 0;
      } else {
        /* neighbours may share only their end: not run back along each other */
        long long sx, sy, ox, oy, qx2, qy2;
        if (j == i + 1) {
          sx = cx; sy = cy; ox = ax; oy = ay; qx2 = dx; qy2 = dy;
        } else {
          sx = ax; sy = ay; ox = bx; oy = by; qx2 = cx; qy2 = cy;
        }
        if (crs(sx, sy, ox, oy, qx2, qy2) == 0 && (ox - sx) * (qx2 - sx) + (oy - sy) * (qy2 - sy) > 0)
          return 0;
      }
    }
  return 1;
}

static int convex_poly(const struct chs_pt *p, unsigned n)
{
  int pos = 0, neg = 0;
  unsigned i;
  for (i = 0; i < n; i++) {
    long long c = crs(p[i].x, p[i].y, p[(i + 1) % n].x, p[(i + 1) % n].y, p[(i + 2) % n].x, p[(i + 2) % n].y);
    if (c > 0)
      pos = 1;
    if (c < 0)
      neg = 1;
  }
  return !(pos && neg);
}

/* ---- building drawings ----------------------------------------------------------------------------------------------------------- */

static void clear(struct chs_drawing *d)
{
  memset(d, 0, sizeof *d);
  d->bar = CHS_DRAW_NO_BAR;
}

static int add_poly(struct chs_drawing *d, const struct chs_pt *p, unsigned n, unsigned tone, unsigned flags)
{
  unsigned i;
  if (d->n_poly >= CHS_DRAW_POLYS || d->n_pt + n > CHS_DRAW_POINTS)
    return 0;
  d->poly[d->n_poly].first = d->n_pt;
  d->poly[d->n_poly].n = (uint16_t)n;
  d->poly[d->n_poly].tone = (uint8_t)tone;
  d->poly[d->n_poly].flags = (uint8_t)flags;
  d->n_poly++;
  for (i = 0; i < n; i++)
    d->pt[d->n_pt++] = p[i];
  return 1;
}

static struct chs_fit mkfit(unsigned M, int convex, int straight)
{
  struct chs_fit f;
  memset(&f, 0, sizeof f);
  f.box.x = 7;
  f.box.y = 5;
  f.box.w = BW;
  f.box.h = BH;
  f.max_points = (uint16_t)M;
  f.max_polys = CHS_DRAW_POLYS;
  f.convex_only = (uint8_t)convex;
  f.straight_first = (uint8_t)straight;
  return f;
}

/* the whole contract for one polygon: cut, same pixels, within the limits */
static void fit_one(const char *what, const struct chs_pt *p, unsigned n, unsigned M, int convex, int straight)
{
  struct chs_fit f = mkfit(M, convex, straight);
  struct chs_limit lim;
  unsigned i, j, bad_first = 0, too_long = 0, concave = 0;
  int r, c;
  clear(&A);
  add_poly(&A, p, n, CHS_TONE_ROUTE, CHS_DRAW_FILLED);
  c = chs_fit_check(&A, &f, &lim);
  clear(&B);
  r = chs_fit_drawing(&A, &f, &B);
  CHECKF(r >= 1 && c == CHS_OK && r == (int)B.n_poly, "%s: M %u convex %d: check %d fit %d", what, M, convex, c, r);
  if (r < 1)
    return;
  raster(&A, 0, 0, gridA);
  raster(&B, f.box.x, f.box.y, gridB);
  CHECKF(!memcmp(gridA, gridB, sizeof gridA), "%s: M %u convex %d: the covered pixels differ", what, M, convex);
  for (i = 0; i < B.n_poly; i++) {
    const struct chs_pt *q = &B.pt[B.poly[i].first];
    if (B.poly[i].n > M)
      too_long++;
    if (convex && !convex_poly(q, B.poly[i].n))
      concave++;
    if (B.poly[i].tone != CHS_TONE_ROUTE || B.poly[i].flags != CHS_DRAW_FILLED || B.poly[i].first + B.poly[i].n > B.n_pt)
      too_long++;
    if (straight) {
      unsigned m = B.poly[i].n;
      if (!crs(q[m - 1].x, q[m - 1].y, q[0].x, q[0].y, q[1].x, q[1].y))
        bad_first++;
    }
    for (j = 0; j < B.poly[i].n; j++)
      if (q[j].x < f.box.x || q[j].y < f.box.y || q[j].x > f.box.x + (int)f.box.w || q[j].y > f.box.y + (int)f.box.h)
        too_long++;
  }
  CHECKF(!too_long && !concave && !bad_first, "%s: M %u convex %d straight %d: %u too long/out, %u concave, %u bad first points", what, M, convex,
         straight, too_long, concave, bad_first);
}

static void fit_all_limits(const char *what, const struct chs_pt *p, unsigned n)
{
  static const unsigned Ms[] = { 3, 4, 5, 6, 8, 10, 16, 96 };
  unsigned m;
  int cv;
  for (m = 0; m < sizeof Ms / sizeof *Ms; m++)
    for (cv = 0; cv < 2; cv++)
      fit_one(what, p, n, Ms[m], cv, cv); /* the straight-first rule rides along with the convex runs */
}

/* ---- polygons ------------------------------------------------------------------------------------------------------------------- */

static void reverse(struct chs_pt *p, unsigned n)
{
  unsigned i;
  for (i = 0; i < n / 2; i++) {
    struct chs_pt t = p[i];
    p[i] = p[n - 1 - i];
    p[n - 1 - i] = t;
  }
}

static void both_windings(const char *what, const struct chs_pt *p0, unsigned n)
{
  struct chs_pt p[256];
  char w[96];
  memcpy(p, p0, n * sizeof *p);
  CHECKF(simple_edges(p, n), "%s: test polygon is not simple", what);
  fit_all_limits(what, p, n);
  reverse(p, n);
  snprintf(w, sizeof w, "%s (reversed)", what);
  fit_all_limits(w, p, n);
}

static void test_hand_made(void)
{
  static const struct chs_pt arrow[7] = { { 100, 20 }, { 140, 70 }, { 115, 70 }, { 115, 130 }, { 85, 130 }, { 85, 70 }, { 60, 70 } };
  static const struct chs_pt ell[6] = { { 20, 20 }, { 50, 20 }, { 50, 80 }, { 120, 80 }, { 120, 110 }, { 20, 110 } };
  static const struct chs_pt uu[8] = { { 20, 20 }, { 50, 20 }, { 50, 90 }, { 90, 90 }, { 90, 20 }, { 120, 20 }, { 120, 120 }, { 20, 120 } };
  static const struct chs_pt rect_extra[8] = { { 30, 30 }, { 60, 30 }, { 90, 30 }, { 90, 60 }, { 90, 90 }, { 60, 90 }, { 30, 90 }, { 30, 60 } };
  static const struct chs_pt chevron[6] = { { 20, 20 }, { 70, 60 }, { 120, 20 }, { 120, 50 }, { 70, 100 }, { 20, 50 } };
  static const struct chs_pt triangle[3] = { { 10, 10 }, { 100, 20 }, { 40, 90 } };
  static const struct chs_pt zig[12] = { { 10, 10 }, { 150, 10 }, { 150, 40 }, { 40, 40 }, { 40, 55 }, { 150, 55 }, { 150, 120 }, { 10, 120 }, { 10, 90 }, { 120, 90 }, { 120, 80 }, { 10, 80 } };
  struct chs_pt comb[64], circ[200];
  const unsigned ncirc = 60;
  unsigned i, n = 0;
  both_windings("arrow", arrow, 7);
  both_windings("L", ell, 6);
  both_windings("U", uu, 8);
  both_windings("rectangle with points on its edges", rect_extra, 8);
  both_windings("chevron", chevron, 6);
  both_windings("triangle", triangle, 3);
  both_windings("S bend", zig, 12);
  /* a comb: eight teeth, lots of collinear points on the base line */
  /* teeth up at x = 10 + 20 i .. 20 + 20 i, gaps between */
  n = 0;
  comb[n].x = 10;
  comb[n++].y = 120;
  for (i = 0; i < 8; i++) {
    comb[n].x = (int16_t)(10 + i * 20);
    comb[n++].y = 30;
    comb[n].x = (int16_t)(20 + i * 20);
    comb[n++].y = 30;
    comb[n].x = (int16_t)(20 + i * 20);
    comb[n++].y = 70;
    comb[n].x = (int16_t)(30 + i * 20);
    comb[n++].y = 70;
  }
  comb[n - 1].y = 70;
  n--; /* the last point (x 170, y 70) goes: the last tooth ends at x 160, and the base closes below it */
  comb[n].x = 160;
  comb[n++].y = 120;
  both_windings("comb", comb, n);
  /* a circle of 60 points: convex but for the rounding, many points, some of them rounded onto a line */
  for (i = 0; i < ncirc; i++) {
    double a = 6.283185307179586 * i / (double)ncirc;
    circ[i].x = (int16_t)floor(120 + 90 * cos(a) + 0.5);
    circ[i].y = (int16_t)floor(80 + 60 * sin(a) + 0.5);
  }
  {
    struct chs_pt t[200];
    unsigned m = 0;
    for (i = 0; i < ncirc; i++)
      if (!m || circ[i].x != t[m - 1].x || circ[i].y != t[m - 1].y)
        t[m++] = circ[i];
    if (t[m - 1].x == t[0].x && t[m - 1].y == t[0].y)
      m--;
    if (simple_edges(t, m))
      both_windings("circle", t, m);
    else
      CHECK(0);
  }
}

static int small_polygon_ok(const struct chs_pt *p, unsigned n)
{
  return n >= 3 && simple_edges(p, n);
}

static void test_random(void)
{
  unsigned made = 0, tried = 0;
  while (made < 220 && tried < 5000) {
    struct chs_pt p[64];
    unsigned n, i;
    char w[48];
    tried++;
    if (made % 2 == 0) { /* star-shaped, ragged */
      double ang[48], t;
      unsigned j;
      int cx = 40 + (int)(rnd() % 120), cy = 40 + (int)(rnd() % 80), rmin = 4 + (int)(rnd() % 10), rmax = rmin + 6 + (int)(rnd() % 30);
      n = 3 + rnd() % 30;
      for (i = 0; i < n; i++)
        ang[i] = 6.283185307179586 * (i + (rnd() % 1000) / 1100.0) / n;
      for (i = 0; i < n; i++)
        for (j = i + 1; j < n; j++)
          if (ang[j] < ang[i]) {
            t = ang[i];
            ang[i] = ang[j];
            ang[j] = t;
          }
      for (i = 0; i < n; i++) {
        double r = rmin + (rnd() % 1000) / 1000.0 * (rmax - rmin);
        p[i].x = (int16_t)floor(cx + r * cos(ang[i]) + 0.5);
        p[i].y = (int16_t)floor(cy + r * sin(ang[i]) + 0.5);
      }
      snprintf(w, sizeof w, "random star %u", made);
    } else { /* a histogram outline: right angles and lots of collinear points */
      unsigned bars = 2 + rnd() % 9, x = 10 + rnd() % 40;
      int base = 140, last = -1;
      n = 0;
      p[n].x = (int16_t)x;
      p[n++].y = (int16_t)base;
      for (i = 0; i < bars; i++) {
        int h = 20 + (int)(rnd() % 100), wd = 6 + (int)(rnd() % 14);
        if (h != last) {
          p[n].x = (int16_t)x;
          p[n++].y = (int16_t)(base - h);
        }
        x += (unsigned)wd;
        p[n].x = (int16_t)x;
        p[n++].y = (int16_t)(base - h);
        last = h;
      }
      p[n].x = (int16_t)x;
      p[n++].y = (int16_t)base;
      if (rnd() & 1) { /* a point in the middle of the base line: collinear on purpose */
        p[n].x = (int16_t)(x - 3);
        p[n++].y = (int16_t)base;
      }
      snprintf(w, sizeof w, "random histogram %u", made);
    }
    if (!small_polygon_ok(p, n))
      continue;
    made++;
    if (rnd() & 1)
      reverse(p, n);
    fit_all_limits(w, p, n);
  }
  CHECKF(made == 220, "made %u of 220 random polygons in %u tries", made, tried);
}

/* ---- the rest of the contract ---------------------------------------------------------------------------------------------------- */

static void test_basics(void)
{
  static const struct chs_pt sq[4] = { { 0, 0 }, { 10, 0 }, { 10, 10 }, { 0, 10 } };
  static const struct chs_pt sq2[4] = { { 20, 20 }, { 30, 20 }, { 30, 30 }, { 20, 30 } };
  struct chs_fit f = mkfit(10, 1, 0);
  struct chs_limit lim;
  unsigned i;
  int r;
  /* moved by the box's corner, nothing else touched, tones, colours, flags, texts, bar and urgency carried over */
  clear(&A);
  add_poly(&A, sq, 4, CHS_TONE_CONTEXT, CHS_DRAW_FILLED);
  add_poly(&A, sq2, 4, CHS_TONE_EFFECT, 0);
  A.poly[1].colour = 3;
  A.n_text = 2;
  A.text[0].role = CHS_TEXT_ROAD;
  strcpy(A.text[0].text, "Kurfürstendamm");
  A.text[1].role = CHS_TEXT_DISTANCE;
  A.text[1].colour = 2;
  strcpy(A.text[1].text, "350");
  A.bar = 77;
  A.urgent = CHS_URGENT_HIGH;
  memset(&B, 0x55, sizeof B);
  r = chs_fit_drawing(&A, &f, &B);
  CHECK(r == 2 && B.n_poly == 2 && B.n_pt == 8);
  for (i = 0; i < 4; i++)
    CHECK(B.pt[i].x == sq[i].x + 7 && B.pt[i].y == sq[i].y + 5 && B.pt[4 + i].x == sq2[i].x + 7 && B.pt[4 + i].y == sq2[i].y + 5);
  CHECK(B.poly[0].tone == CHS_TONE_CONTEXT && B.poly[0].flags == CHS_DRAW_FILLED && B.poly[1].tone == CHS_TONE_EFFECT && B.poly[1].flags == 0 &&
        B.poly[1].colour == 3 && B.poly[0].first == 0 && B.poly[1].first == 4 && B.poly[1].n == 4);
  CHECK(B.n_text == 2 && !strcmp(B.text[0].text, "Kurfürstendamm") && B.text[0].role == CHS_TEXT_ROAD && !strcmp(B.text[1].text, "350") &&
        B.text[1].role == CHS_TEXT_DISTANCE && B.text[1].colour == 2 && B.bar == 77 && B.urgent == CHS_URGENT_HIGH);
  CHECK(chs_fit_check(&A, &f, &lim) == CHS_OK);
  /* an empty drawing (texts only) is fine; polygons written are none */
  clear(&A);
  A.n_text = 1;
  strcpy(A.text[0].text, "x");
  A.text[0].role = CHS_TEXT_LINE1;
  CHECK(chs_fit_drawing(&A, &f, &B) == 0 && B.n_poly == 0 && B.n_text == 1 && chs_fit_check(&A, &f, &lim) == CHS_OK);
  /* a polygon inside the limits is passed on as it is: same points, same order */
  {
    struct chs_pt c[5] = { { 20, 0 }, { 40, 0 }, { 40, 30 }, { 20, 30 }, { 10, 15 } };
    clear(&A);
    add_poly(&A, c, 5, 0, CHS_DRAW_FILLED);
    f = mkfit(5, 1, 0);
    r = chs_fit_drawing(&A, &f, &B);
    CHECK(r == 1 && B.poly[0].n == 5);
    for (i = 0; i < 5; i++)
      CHECK(B.pt[i].x == c[i].x + 7 && B.pt[i].y == c[i].y + 5);
    f = mkfit(0, 1, 0); /* no point limit given: none */
    CHECK(chs_fit_drawing(&A, &f, &B) == 1);
  }
}

static void test_first_point(void)
{
  /* a rectangle that starts in the middle of its top edge, and with another point in the middle of its right edge */
  static const struct chs_pt r0[6] = { { 20, 10 }, { 40, 10 }, { 40, 25 }, { 40, 40 }, { 0, 40 }, { 0, 10 } };
  struct chs_fit f = mkfit(10, 0, 1);
  struct chs_limit lim;
  unsigned i, n;
  int r;
  clear(&A);
  add_poly(&A, r0, 6, 0, CHS_DRAW_FILLED);
  r = chs_fit_drawing(&A, &f, &B);
  CHECK(r == 1 && B.poly[0].n == 6 && chs_fit_check(&A, &f, &lim) == CHS_OK);
  n = B.poly[0].n;
  {
    const struct chs_pt *q = &B.pt[B.poly[0].first];
    CHECK(crs(q[n - 1].x, q[n - 1].y, q[0].x, q[0].y, q[1].x, q[1].y) != 0);
    /* the same ring, only started elsewhere: (40,10) is the first real corner */
    CHECK(q[0].x == 40 + 7 && q[0].y == 10 + 5);
    for (i = 0; i < n; i++) { /* same cyclic order */
      const struct chs_pt *a = &q[i], *b = &q[(i + 1) % n];
      unsigned s, found = 0;
      for (s = 0; s < 6; s++)
        if (r0[s].x + 7 == a->x && r0[s].y + 5 == a->y && r0[(s + 1) % 6].x + 7 == b->x && r0[(s + 1) % 6].y + 5 == b->y)
          found = 1;
      CHECK(found);
    }
  }
  f.straight_first = 0;
  r = chs_fit_drawing(&A, &f, &B);
  CHECK(r == 1 && B.pt[0].x == 20 + 7 && B.pt[0].y == 10 + 5); /* off: untouched */
  /* a rotated polygon needs no more points than it had; one that is only a line has no real corner and is left as it is */
  {
    static const struct chs_pt line[3] = { { 0, 0 }, { 10, 0 }, { 20, 0 } };
    f.straight_first = 1;
    clear(&A);
    add_poly(&A, line, 3, 0, CHS_DRAW_FILLED);
    r = chs_fit_drawing(&A, &f, &B);
    CHECK(r == 1 && B.poly[0].n == 3 && B.pt[0].x == 7);
  }
}

static void test_refusals(void)
{
  static const struct chs_pt sq[4] = { { 0, 0 }, { 10, 0 }, { 10, 10 }, { 0, 10 } };
  static const struct chs_pt bow[4] = { { 0, 0 }, { 20, 20 }, { 20, 0 }, { 0, 20 } };
  struct chs_pt big[40], q[4];
  struct chs_fit f = mkfit(10, 0, 0);
  struct chs_limit lim;
  unsigned i;
  int r;
  /* a point outside the box: which axis, the bound it broke, the value asked */
  clear(&A);
  memcpy(q, sq, sizeof q);
  q[1].x = BW + 3;
  add_poly(&A, q, 4, 0, CHS_DRAW_FILLED);
  r = chs_fit_check(&A, &f, &lim);
  CHECKF(r == CHS_E_TOO_BIG && lim.what == CHS_LIM_X && lim.limit == BW && lim.asked == BW + 3, "%d what %u limit %d asked %d", r, lim.what, (int)lim.limit,
         (int)lim.asked);
  CHECK(chs_fit_drawing(&A, &f, &B) == CHS_E_TOO_BIG);
  q[1].x = 10;
  q[2].y = -2;
  clear(&A);
  add_poly(&A, q, 4, 0, CHS_DRAW_FILLED);
  r = chs_fit_check(&A, &f, &lim);
  CHECKF(r == CHS_E_TOO_BIG && lim.what == CHS_LIM_Y && lim.limit == 0 && lim.asked == -2, "%d what %u limit %d asked %d", r, lim.what, (int)lim.limit,
         (int)lim.asked);
  q[2].y = BH + 1;
  clear(&A);
  add_poly(&A, q, 4, 0, CHS_DRAW_FILLED);
  r = chs_fit_check(&A, &f, &lim);
  CHECK(r == CHS_E_TOO_BIG && lim.what == CHS_LIM_Y && lim.limit == BH && lim.asked == BH + 1);
  q[2].y = BH; /* on the edge: allowed */
  q[1].x = BW;
  clear(&A);
  add_poly(&A, q, 4, 0, CHS_DRAW_FILLED);
  CHECK(chs_fit_check(&A, &f, &lim) == CHS_OK);
  /* too many polygons: as sent, and as they come out of the cutting (a 12-gon at 4 points is 5 pieces) */
  f = mkfit(10, 0, 0);
  f.max_polys = 2;
  clear(&A);
  for (i = 0; i < 3; i++)
    add_poly(&A, sq, 4, 0, CHS_DRAW_FILLED);
  r = chs_fit_check(&A, &f, &lim);
  CHECKF(r == CHS_E_TOO_BIG && lim.what == CHS_LIM_POLYS && lim.limit == 2 && lim.asked == 3, "%d what %u limit %d asked %d", r, lim.what, (int)lim.limit,
         (int)lim.asked);
  for (i = 0; i < 12; i++) {
    double a = 6.283185307179586 * i / 12.0;
    big[i].x = (int16_t)floor(100 + 50 * cos(a) + 0.5);
    big[i].y = (int16_t)floor(80 + 50 * sin(a) + 0.5);
  }
  f = mkfit(4, 0, 0);
  f.max_polys = 4;
  clear(&A);
  add_poly(&A, big, 12, 0, CHS_DRAW_FILLED);
  r = chs_fit_check(&A, &f, &lim);
  CHECKF(r == CHS_E_TOO_BIG && lim.what == CHS_LIM_POLYS && lim.limit == 4 && lim.asked == 5, "%d what %u limit %d asked %d", r, lim.what, (int)lim.limit,
         (int)lim.asked);
  f.max_polys = 5;
  CHECKF(chs_fit_check(&A, &f, &lim) == CHS_OK && chs_fit_drawing(&A, &f, &B) == 5, "5 pieces of 4 points");
  /* the struct's own capacity: more than 64 polygons or 1024 points cannot come out whatever the unit says */
  f = mkfit(3, 0, 0);
  f.max_polys = 0;
  clear(&A);
  for (i = 0; i < 12; i++) {
    unsigned k;
    struct chs_pt h[12];
    for (k = 0; k < 12; k++) {
      double a = 6.283185307179586 * k / 12.0;
      h[k].x = (int16_t)floor(100 + 50 * cos(a) + 0.5);
      h[k].y = (int16_t)floor(80 + 50 * sin(a) + 0.5);
    }
    add_poly(&A, h, 12, 0, CHS_DRAW_FILLED);
  }
  r = chs_fit_check(&A, &f, &lim);
  CHECKF(r == CHS_E_TOO_BIG && lim.what == CHS_LIM_POLYS && lim.limit == CHS_DRAW_POLYS && lim.asked == 120, "%d what %u limit %d asked %d", r, lim.what,
         (int)lim.limit, (int)lim.asked);
  /* an outline on a unit that cannot fill, a fill on one that cannot */
  f = mkfit(10, 0, 0);
  f.outline_only = 1;
  clear(&A);
  add_poly(&A, sq, 4, 0, CHS_DRAW_FILLED);
  CHECK(chs_fit_check(&A, &f, &lim) == CHS_E_UNSUPPORTED && chs_fit_drawing(&A, &f, &B) == CHS_E_UNSUPPORTED);
  clear(&A);
  add_poly(&A, sq, 4, 0, 0);
  CHECK(chs_fit_check(&A, &f, &lim) == CHS_OK && chs_fit_drawing(&A, &f, &B) == 1 && B.poly[0].flags == 0);
  /* an outline is never cut: too many points is a limit, a concave one on a convex-only unit is unsupported */
  f = mkfit(10, 0, 0);
  clear(&A);
  add_poly(&A, big, 12, 0, 0);
  r = chs_fit_check(&A, &f, &lim);
  CHECKF(r == CHS_E_TOO_BIG && lim.what == CHS_LIM_POINTS && lim.limit == 10 && lim.asked == 12, "%d what %u limit %d asked %d", r, lim.what, (int)lim.limit,
         (int)lim.asked);
  {
    static const struct chs_pt ell[6] = { { 20, 20 }, { 50, 20 }, { 50, 80 }, { 120, 80 }, { 120, 110 }, { 20, 110 } };
    f = mkfit(10, 1, 0);
    clear(&A);
    add_poly(&A, ell, 6, 0, 0);
    CHECK(chs_fit_check(&A, &f, &lim) == CHS_E_UNSUPPORTED);
    A.poly[0].flags = CHS_DRAW_FILLED; /* the same filled is split instead */
    CHECK(chs_fit_check(&A, &f, &lim) == CHS_OK && chs_fit_drawing(&A, &f, &B) >= 2);
  }
  /* a polygon that crosses itself cannot be cut */
  f = mkfit(3, 0, 0);
  clear(&A);
  add_poly(&A, bow, 4, 0, CHS_DRAW_FILLED);
  CHECK(chs_fit_check(&A, &f, &lim) == CHS_E_UNSUPPORTED && chs_fit_drawing(&A, &f, &B) == CHS_E_UNSUPPORTED);
  f = mkfit(4, 0, 0); /* within the limits it is none of the unit's business */
  CHECK(chs_fit_check(&A, &f, &lim) == CHS_OK);
  /* malformed */
  f = mkfit(10, 0, 0);
  clear(&A);
  add_poly(&A, sq, 4, 0, CHS_DRAW_FILLED);
  A.poly[0].n = 5;
  CHECK(chs_fit_check(&A, &f, &lim) == CHS_E_ARG);
  A.poly[0].n = 2;
  CHECK(chs_fit_check(&A, &f, &lim) == CHS_E_ARG);
  A.poly[0].n = 4;
  A.poly[0].first = 1;
  CHECK(chs_fit_check(&A, &f, &lim) == CHS_E_ARG);
  A.poly[0].first = 0;
  A.n_text = CHS_DRAW_TEXTS + 1;
  CHECK(chs_fit_check(&A, &f, &lim) == CHS_E_ARG);
  A.n_text = 0;
  CHECK(chs_fit_check(0, &f, &lim) == CHS_E_ARG && chs_fit_check(&A, 0, &lim) == CHS_E_ARG);
  CHECK(chs_fit_drawing(&A, &f, 0) == CHS_E_ARG && chs_fit_drawing(&A, &f, &A) == CHS_E_ARG);
  CHECK(chs_fit_check(&A, &f, 0) == CHS_OK); /* the limit is optional */
  f = mkfit(2, 0, 0);
  CHECK(chs_fit_check(&A, &f, &lim) == CHS_E_ARG); /* a polygon of two points is no polygon */
  f = mkfit(10, 0, 0);
  f.box.w = 0;
  CHECK(chs_fit_check(&A, &f, &lim) == CHS_E_ARG);
}

/* check and fit give the same answer, on drawings of every kind */
static void test_check_matches_fit(void)
{
  unsigned round, bad = 0;
  for (round = 0; round < 300; round++) {
    struct chs_fit f = mkfit(3 + rnd() % 10, (int)(rnd() & 1), (int)(rnd() & 1));
    struct chs_limit lim;
    unsigned np = 1 + rnd() % 6, i;
    int c, r;
    f.max_polys = (uint16_t)(1 + rnd() % 12);
    f.outline_only = (uint8_t)(rnd() % 5 == 0);
    clear(&A);
    for (i = 0; i < np; i++) {
      struct chs_pt p[16];
      unsigned n = 3 + rnd() % 12, k;
      int cx = (int)(rnd() % 200), cy = (int)(rnd() % 120);
      for (k = 0; k < n; k++) {
        double a = 6.283185307179586 * k / n, rr = 10 + rnd() % 30;
        p[k].x = (int16_t)floor(cx + rr * cos(a) + 0.5);
        p[k].y = (int16_t)floor(cy + rr * sin(a) + 0.5);
      }
      add_poly(&A, p, n, rnd() % 3, (rnd() % 4) ? CHS_DRAW_FILLED : 0);
    }
    c = chs_fit_check(&A, &f, &lim);
    r = chs_fit_drawing(&A, &f, &B);
    if ((c == CHS_OK) != (r >= 0) || (c != CHS_OK && c != r))
      bad++;
  }
  CHECKF(!bad, "%u of 300 drawings where check and fit disagree", bad);
}

/* a big one: a polygon of six hundred points cut to ten (more than 64 pieces: refused with the figure) and to ninety-six */
static void test_big(void)
{
  struct chs_pt p[CHS_DRAW_POINTS];
  struct chs_fit f = mkfit(10, 1, 1);
  unsigned i, n = 0;
  int r;
  for (i = 0; i < 1000; i++) {
    double a = 6.283185307179586 * i / 1000.0;
    p[n].x = (int16_t)floor(120 + 110 * cos(a) + 0.5);
    p[n].y = (int16_t)floor(80 + 70 * sin(a) + 0.5);
    if (!n || p[n].x != p[n - 1].x || p[n].y != p[n - 1].y)
      n++;
  }
  clear(&A);
  add_poly(&A, p, n, 0, CHS_DRAW_FILLED);
  f.max_polys = 0;
  r = chs_fit_drawing(&A, &f, &B);
  /* ~500 distinct points at ten per piece is more than 64 polygons: refused with the figure */
  {
    struct chs_limit lim;
    CHECK(r == CHS_E_TOO_BIG && chs_fit_check(&A, &f, &lim) == CHS_E_TOO_BIG && lim.what == CHS_LIM_POLYS && lim.limit == CHS_DRAW_POLYS && lim.asked > 50);
  }
  f = mkfit(96, 0, 1);
  r = chs_fit_drawing(&A, &f, &B);
  CHECKF(r >= 3 && r <= 12, "%d pieces of at most 96 points for %u points", r, n);
  raster(&A, 0, 0, gridA);
  raster(&B, f.box.x, f.box.y, gridB);
  CHECK(!memcmp(gridA, gridB, sizeof gridA));
}

int main(void)
{
  test_basics();
  test_first_point();
  test_refusals();
  test_check_matches_fit();
  test_hand_made();
  test_random();
  test_big();
  printf("fit: %d checks, %d failed\n", g_checks, g_fail);
  return g_fail ? 1 : 0;
}
