/* fit.c - chs_fit_check, chs_fit_drawing: making the app's drawing acceptable to the unit, and nothing more.
 *
 * Written for this project; the geometry (cutting along the polygon's own edges, splitting concave shapes into convex ones, the
 * first-point rule) takes over the job the old vector renderer's output stage did for its own shapes (nbtevo-carplay-advanced 1.5.2,
 * src/hudshapes.h, the maintainer's own work) and does it for any polygon the app sends.
 *
 * What it does to a polygon, in this order:
 *   1. moves it into the unit's coordinates (the drawing's origin is the box's corner);
 *   2. leaves it alone when it has at most max_points points and, on a unit that takes only convex ones, is convex;
 *   3. else cuts it into pieces (ear clipping would do; this takes the largest piece each time instead): each piece is a run of
 *      neighbouring points of what is left of the polygon, closed by a diagonal that lies wholly inside it, with at most max_points
 *      points (and convex when the unit needs that). The pieces cover exactly the pixels of the polygon: they are cut along lines
 *      between its own corners, nothing is moved, rounded or added;
 *   4. rotates each polygon's points so that the first one is a real corner (the unit that stops on a point lying on a straight line
 *      between its neighbours: CHS_QUIRK_POLY_FIRST_POINT). Order and shape stay.
 *
 * What it refuses, never alters: a point outside the box (CHS_E_TOO_BIG, CHS_LIM_X / CHS_LIM_Y: the drawing is not clipped, the
 * app is told), a filled polygon on a unit that cannot fill (CHS_E_UNSUPPORTED), an outline that would need cutting (an outline cut
 * along a diagonal would show the diagonal; too many points is CHS_LIM_POINTS, concave on a convex-only unit CHS_E_UNSUPPORTED), a
 * polygon that crosses itself where it must be cut (CHS_E_UNSUPPORTED), more polygons or points after cutting than the unit or a
 * struct chs_drawing takes (CHS_LIM_POLYS, CHS_LIM_POINTS with the figure asked), anything malformed (CHS_E_ARG).
 *
 * Integer only, no libc, no division. The work memory is file-level zero data: not re-entrant (the core calls it from one thread).
 * Corners that lie exactly on a straight line (collinear) are dropped before a polygon is cut: they change no pixel. A polygon is
 * cut only when it is simple (no edges that cross or touch but neighbours).
 */
#include "render.h"

typedef struct {
  int32_t x, y;
} P;

static P g_p[CHS_DRAW_POINTS];      /* the polygon being worked on, in the drawing's coordinates */
static uint16_t g_r[CHS_DRAW_POINTS]; /* what is left of it: indices into g_p */
static uint16_t g_t[CHS_DRAW_POINTS];

static int64_t cr(P a, P b, P c)
{
  return (int64_t)(b.x - a.x) * (int64_t)(c.y - a.y) - (int64_t)(b.y - a.y) * (int64_t)(c.x - a.x);
}
static int same(P a, P b)
{
  return a.x == b.x && a.y == b.y;
}
static int mn(int32_t a, int32_t b)
{
  return a < b ? a : b;
}
static int mx(int32_t a, int32_t b)
{
  return a > b ? a : b;
}
/* p lies on the closed segment a-b */
static int onseg(P a, P b, P p)
{
  return cr(a, b, p) == 0 && p.x >= mn(a.x, b.x) && p.x <= mx(a.x, b.x) && p.y >= mn(a.y, b.y) && p.y <= mx(a.y, b.y);
}
static int sgn(int64_t v)
{
  return v > 0 ? 1 : v < 0 ? -1 : 0;
}
/* the closed segments a-b and c-d share a point */
static int touch(P a, P b, P c, P d)
{
  int d1 = sgn(cr(a, b, c)), d2 = sgn(cr(a, b, d)), d3 = sgn(cr(c, d, a)), d4 = sgn(cr(c, d, b));
  if (d1 * d2 < 0 && d3 * d4 < 0)
    return 1;
  return onseg(a, b, c) || onseg(a, b, d) || onseg(c, d, a) || onseg(c, d, b);
}
static unsigned nxt(unsigned i, unsigned n)
{
  return i + 1 < n ? i + 1 : 0;
}
static unsigned prv(unsigned i, unsigned n)
{
  return i ? i - 1 : n - 1;
}

/* ---- polygon tests --------------------------------------------------------------------------------------------------------------- */

/* convex: every turn the same way, and each coordinate changes direction at most twice round the polygon (a star that crosses itself
 * turns the same way all the time, but not that). A there-and-back spike is not convex. */
static int is_convex(const uint16_t *r, unsigned n)
{
  int turn = 0, chx = 0, chy = 0, lx = 0, ly = 0, fx = 0, fy = 0;
  unsigned i;
  for (i = 0; i < n; i++) {
    P a = g_p[r[i]], b = g_p[r[nxt(i, n)]], c = g_p[r[nxt(nxt(i, n), n)]];
    int s = sgn(cr(a, b, c)), dx = sgn(b.x - a.x), dy = sgn(b.y - a.y);
    if (s) {
      if (turn && s != turn)
        return 0;
      turn = s;
    } else if ((int64_t)(b.x - a.x) * (c.x - b.x) + (int64_t)(b.y - a.y) * (c.y - b.y) < 0)
      return 0;
    if (dx) {
      if (!fx)
        fx = dx;
      else if (dx != lx)
        chx++;
      lx = dx;
    }
    if (dy) {
      if (!fy)
        fy = dy;
      else if (dy != ly)
        chy++;
      ly = dy;
    }
  }
  if (fx && lx != fx)
    chx++; /* closing the ring */
  if (fy && ly != fy)
    chy++;
  return chx <= 2 && chy <= 2;
}

/* twice the signed area */
static int64_t area2(const uint16_t *r, unsigned n)
{
  int64_t a = 0;
  unsigned i;
  for (i = 0; i < n; i++) {
    P p = g_p[r[i]], q = g_p[r[nxt(i, n)]];
    a += (int64_t)p.x * q.y - (int64_t)q.x * p.y;
  }
  return a;
}

/* q (in doubled coordinates, as are the polygon's here) against the polygon: 1 inside, 0 outside, -1 on its edge */
static int inside2(const uint16_t *r, unsigned n, P q)
{
  int in = 0;
  unsigned i;
  for (i = 0; i < n; i++) {
    P a = g_p[r[i]], b = g_p[r[nxt(i, n)]];
    a.x *= 2;
    a.y *= 2;
    b.x *= 2;
    b.y *= 2;
    if (onseg(a, b, q))
      return -1;
    if ((a.y > q.y) != (b.y > q.y)) {
      int64_t lhs = (int64_t)(q.x - a.x) * (b.y - a.y), rhs = (int64_t)(q.y - a.y) * (b.x - a.x);
      if (b.y > a.y ? lhs < rhs : lhs > rhs)
        in = !in;
    }
  }
  return in;
}

/* No two edges touch but neighbours, and those only at their shared end (not run back along each other). */
static int is_simple(const uint16_t *r, unsigned n)
{
  unsigned i, j;
  for (i = 0; i < n; i++)
    for (j = i + 1; j < n; j++) {
      P a = g_p[r[i]], b = g_p[r[nxt(i, n)]], c = g_p[r[j]], d = g_p[r[nxt(j, n)]];
      if (j == i + 1 || (i == 0 && j == n - 1)) {
        P sh = j == i + 1 ? c : a, o = j == i + 1 ? a : b, q = j == i + 1 ? d : c;
        if (cr(sh, o, q) == 0 && (int64_t)(o.x - sh.x) * (q.x - sh.x) + (int64_t)(o.y - sh.y) * (q.y - sh.y) > 0)
          return 0;
      } else if (touch(a, b, c, d))
        return 0;
    }
  return 1;
}

/* Drops repeated points and points on a straight line between their neighbours (through, not a spike back). */
static unsigned clean(uint16_t *r, unsigned n)
{
  int ch = 1;
  while (ch && n >= 3) {
    unsigned i;
    ch = 0;
    for (i = 0; i < n; i++) {
      P a = g_p[r[prv(i, n)]], b = g_p[r[i]], c = g_p[r[nxt(i, n)]];
      int drop = same(b, c) || same(a, b) ||
                 (cr(a, b, c) == 0 && (int64_t)(b.x - a.x) * (c.x - b.x) + (int64_t)(b.y - a.y) * (c.y - b.y) > 0);
      if (drop) {
        unsigned m;
        for (m = i; m + 1 < n; m++)
          r[m] = r[m + 1];
        n--;
        ch = 1;
        break;
      }
    }
  }
  return n;
}

/* The diagonal between positions a and b of r lies inside the polygon and touches nothing of it but its two ends. */
static int diag_ok(const uint16_t *r, unsigned n, unsigned a, unsigned b)
{
  P pa = g_p[r[a]], pb = g_p[r[b]], mid;
  unsigned i;
  for (i = 0; i < n; i++) {
    unsigned j = nxt(i, n);
    P u = g_p[r[i]], v = g_p[r[j]];
    int ia = (i == a || j == a), ib = (i == b || j == b);
    if (ia || ib) { /* an edge at an end of the diagonal: it must not lie along it */
      P shared = ia ? pa : pb, far_end = ia ? pb : pa, other = (ia ? (i == a ? v : u) : (i == b ? v : u));
      if (onseg(shared, far_end, other) || onseg(shared, other, far_end))
        return 0;
    } else if (touch(pa, pb, u, v))
      return 0;
  }
  mid.x = pa.x + pb.x;
  mid.y = pa.y + pb.y;
  return inside2(r, n, mid) == 1;
}

/* ---- output ---------------------------------------------------------------------------------------------------------------------- */

struct sink {
  struct chs_drawing *out; /* NULL: only count */
  const struct chs_fit *f;
  const struct chs_draw_poly *src;
  unsigned n_poly, n_pt, cap_polys;
};

/* One polygon out: the points idx[0..n-1] (indices into g_p), translated, the first one a real corner when the unit wants that. */
static void put(struct sink *k, const uint16_t *idx, unsigned n)
{
  unsigned st = 0, j;
  if (k->f->straight_first) {
    unsigned i;
    for (i = 0; i < n; i++)
      if (cr(g_p[idx[prv(i, n)]], g_p[idx[i]], g_p[idx[nxt(i, n)]])) {
        st = i;
        break;
      }
  }
  if (k->out && k->n_poly < k->cap_polys && k->n_pt + n <= CHS_DRAW_POINTS) {
    struct chs_drawing *d = k->out;
    struct chs_draw_poly *q = &d->poly[k->n_poly];
    q->first = (uint16_t)k->n_pt;
    q->n = (uint16_t)n;
    q->tone = k->src->tone;
    q->colour = k->src->colour;
    q->flags = k->src->flags;
    q->reserved = 0;
    for (j = 0; j < n; j++) {
      unsigned at = st + j;
      P p;
      if (at >= n)
        at -= n;
      p = g_p[idx[at]];
      d->pt[k->n_pt + j].x = (int16_t)(p.x + k->f->box.x);
      d->pt[k->n_pt + j].y = (int16_t)(p.y + k->f->box.y);
    }
  }
  k->n_poly++;
  k->n_pt += n;
}

/* The largest piece starting at position s of r: m points (3..mmax), 0 when none. Convex pieces when asked. */
static unsigned piece_at(const uint16_t *r, unsigned n, unsigned s, unsigned mmax, int convex_only, int orient)
{
  unsigned m, best = 0;
  if (convex_only) {
    for (m = 3; m <= mmax; m++) {
      unsigned e = s + m - 1, mid = s + m - 2;
      P a, b, c;
      e = e >= n ? e - n : e;
      mid = mid >= n ? mid - n : mid;
      { /* the corner at the point that has just become inner */
        unsigned pr = mid ? mid - 1 : n - 1;
        a = g_p[r[pr]];
        b = g_p[r[mid]];
        c = g_p[r[e]];
        if (sgn(cr(a, b, c)) != orient)
          break;
      }
      { /* closing corners: at the end and at the start */
        unsigned e1 = prv(e, n);
        if (sgn(cr(g_p[r[e1]], g_p[r[e]], g_p[r[s]])) != orient || sgn(cr(g_p[r[e]], g_p[r[s]], g_p[r[nxt(s, n)]])) != orient)
          continue;
      }
      if (diag_ok(r, n, s, e))
        best = m;
    }
  } else {
    for (m = mmax; m >= 3; m--) {
      unsigned e = s + m - 1;
      e = e >= n ? e - n : e;
      if (diag_ok(r, n, s, e))
        return m;
    }
  }
  return best;
}

/* One polygon that needs cutting: g_p[0..n-1]. Returns 0, or CHS_E_UNSUPPORTED when it cannot be done. */
static int cut(struct sink *k, unsigned n, unsigned M, int convex_only)
{
  unsigned rn = n, i, guard;
  int64_t a2;
  int orient;
  for (i = 0; i < n; i++)
    g_r[i] = (uint16_t)i;
  rn = clean(g_r, rn);
  if (rn < 3)
    return 0;
  a2 = area2(g_r, rn);
  if (!is_simple(g_r, rn)) {
    for (i = 2; i < rn && cr(g_p[g_r[0]], g_p[g_r[1]], g_p[g_r[i]]) == 0; i++)
      ;
    return i == rn ? 0 : CHS_E_UNSUPPORTED; /* all on one line: no area, no pixel to keep; else it crosses itself */
  }
  if (!a2)
    return 0;
  orient = a2 > 0 ? 1 : -1;
  for (guard = 0; guard <= n; guard++) {
    unsigned mmax, best = 0, bs = 0, s, j, o;
    rn = clean(g_r, rn);
    if (rn < 3)
      return 0;
    if (rn <= M && (!convex_only || is_convex(g_r, rn))) {
      put(k, g_r, rn);
      return 0;
    }
    mmax = M < rn - 1 ? M : rn - 1;
    for (s = 0; s < rn && best < mmax; s++) {
      unsigned m = piece_at(g_r, rn, s, mmax, convex_only, orient);
      if (m > best) {
        best = m;
        bs = s;
      }
    }
    if (best < 3)
      return CHS_E_UNSUPPORTED; /* crosses itself, or has no corner it can be cut at */
    for (j = 0; j < best; j++) {
      unsigned at = bs + j;
      g_t[j] = g_r[at >= rn ? at - rn : at];
    }
    put(k, g_t, best);
    o = 0; /* what is left: the start, then everything from the piece's end on */
    for (j = 0; j < rn; j++) {
      unsigned at = bs + j;
      at = at >= rn ? at - rn : at;
      if (j == 0 || j >= best - 1)
        g_t[o++] = g_r[at];
    }
    for (j = 0; j < o; j++)
      g_r[j] = g_t[j];
    rn = o;
  }
  return CHS_E_UNSUPPORTED;
}

static void limit(struct chs_limit *lim, uint8_t what, int32_t limit_, int32_t asked)
{
  if (!lim)
    return;
  lim->what = what;
  lim->limit = limit_;
  lim->asked = asked;
}

static int fit(const struct chs_drawing *in, const struct chs_fit *f, struct chs_drawing *out, struct chs_limit *lim)
{
  unsigned pi, M, cap;
  struct sink k;
  if (lim) {
    lim->what = 0;
    lim->reserved[0] = lim->reserved[1] = lim->reserved[2] = 0;
    lim->limit = lim->asked = 0;
  }
  if (!in || !f || out == in)
    return CHS_E_ARG;
  if (!f->box.w || !f->box.h || in->n_poly > CHS_DRAW_POLYS || in->n_pt > CHS_DRAW_POINTS || in->n_text > CHS_DRAW_TEXTS)
    return CHS_E_ARG;
  M = f->max_points ? f->max_points : 0xFFFFu;
  if (M < 3)
    return CHS_E_ARG;
  cap = f->max_polys && f->max_polys < CHS_DRAW_POLYS ? f->max_polys : CHS_DRAW_POLYS;

  /* first everything that can be refused for what it is, so that the app hears the first fault in drawing order */
  for (pi = 0; pi < in->n_poly; pi++) {
    const struct chs_draw_poly *q = &in->poly[pi];
    unsigned j;
    if (q->n < 3 || (unsigned)q->first + q->n > in->n_pt)
      return CHS_E_ARG;
    for (j = 0; j < q->n; j++) {
      const struct chs_pt *p = &in->pt[q->first + j];
      if (p->x < 0 || p->x > (int32_t)f->box.w) {
        limit(lim, CHS_LIM_X, p->x < 0 ? 0 : (int32_t)f->box.w, p->x);
        return CHS_E_TOO_BIG;
      }
      if (p->y < 0 || p->y > (int32_t)f->box.h) {
        limit(lim, CHS_LIM_Y, p->y < 0 ? 0 : (int32_t)f->box.h, p->y);
        return CHS_E_TOO_BIG;
      }
    }
    if (f->outline_only && (q->flags & CHS_DRAW_FILLED))
      return CHS_E_UNSUPPORTED;
  }

  k.out = out;
  k.f = f;
  k.n_poly = k.n_pt = 0;
  k.cap_polys = cap;
  for (pi = 0; pi < in->n_poly; pi++) {
    const struct chs_draw_poly *q = &in->poly[pi];
    unsigned n = q->n, j;
    int filled = (q->flags & CHS_DRAW_FILLED) != 0, convex;
    for (j = 0; j < n; j++) {
      g_p[j].x = in->pt[q->first + j].x;
      g_p[j].y = in->pt[q->first + j].y;
      g_r[j] = (uint16_t)j;
    }
    k.src = q;
    convex = is_convex(g_r, n);
    if (n <= M && (convex || !f->convex_only)) {
      put(&k, g_r, n);
      continue;
    }
    if (!filled) { /* an outline cannot be cut without drawing the cuts */
      if (n > M) {
        limit(lim, CHS_LIM_POINTS, (int32_t)M, (int32_t)n);
        return CHS_E_TOO_BIG;
      }
      return CHS_E_UNSUPPORTED;
    }
    if (cut(&k, n, M, f->convex_only) < 0)
      return CHS_E_UNSUPPORTED;
  }
  if (k.n_poly > cap) {
    limit(lim, CHS_LIM_POLYS, (int32_t)cap, (int32_t)k.n_poly);
    return CHS_E_TOO_BIG;
  }
  if (k.n_pt > CHS_DRAW_POINTS) {
    limit(lim, CHS_LIM_POINTS, CHS_DRAW_POINTS, (int32_t)k.n_pt);
    return CHS_E_TOO_BIG;
  }
  if (out) {
    unsigned t, c;
    out->n_poly = (uint16_t)k.n_poly;
    out->n_pt = (uint16_t)k.n_pt;
    out->n_text = in->n_text;
    out->bar = in->bar;
    out->urgent = in->urgent;
    out->reserved = 0;
    for (t = 0; t < in->n_text; t++) {
      out->text[t].role = in->text[t].role;
      out->text[t].colour = in->text[t].colour;
      out->text[t].reserved[0] = out->text[t].reserved[1] = 0;
      for (c = 0; c < sizeof out->text[t].text; c++)
        out->text[t].text[c] = in->text[t].text[c];
    }
  }
  return (int)k.n_poly;
}

int chs_fit_check(const struct chs_drawing *in, const struct chs_fit *f, struct chs_limit *lim)
{
  int r = fit(in, f, 0, lim);
  return r < 0 ? r : CHS_OK;
}

int chs_fit_drawing(const struct chs_drawing *in, const struct chs_fit *f, struct chs_drawing *out)
{
  if (!out)
    return CHS_E_ARG;
  return fit(in, f, out, 0);
}
