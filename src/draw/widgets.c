/* widgets.c - chsd_widgets: typed readings laid out in an area, as a struct chs_drawing.
 *
 * Moved from src/render/widgets.c (chs_render_widgets), written for this project; runs in the app. The picture is cut into up to four
 * equal bands from the top. A widget that needs graphics (BAR, ARC, SERIES) takes the next free band; NUMBER and TEXT take none. Every
 * widget takes the next text line the area has (CHS_TEXT_LINE1, 2, 3 that are in info->text_roles), the graphic ones when one is left
 * (a bar without its label is still a bar), NUMBER and TEXT only with one. Widgets are taken in order and the first one that does not
 * fit ends the layout: the ones after it are left out too.
 *
 *   NUMBER  "Oil 104 C"
 *   TEXT    "label text"  (just the text when there is no label)
 *   BAR     the line "Oil 104 C", a track polygon (context tone) with the value polygon (route tone) inside it
 *   ARC     the line, a 270 degree gauge in 45 degree pieces (track in the context tone, the value part in the route tone)
 *   SERIES  the line, the series as a thin polyline polygon in the route tone (one polygon when the area takes concave ones and the
 *           points fit its poly_points, else as quads, a few of them)
 *
 * An area of text lines only (chs_area_info width x height 0 x 0) has no polygons: every widget, the graphic ones too, is just its line
 * ("label value unit"), one per line the area has, cut to info->text_chars characters when that is known.
 *
 * Values are scaled by 10^decimals; the number is built without a division by a variable (shift and subtract).
 */
#include "clusterhud_draw.h"
#include "dutil.h"

#define CHSD_WIDGETS_MAX 8


static const int16_t kSin5[19] = { 0, 89, 178, 265, 350, 433, 512, 587, 658, 724, 784, 839, 887, 928, 962, 989, 1008, 1020, 1024 }; /* x 1024 */

static int sin_q(int d) /* 0..90 */
{
  int v = kSin5[d / 5], fr = d % 5; /* constants */
  if (fr)
    v += (kSin5[d / 5 + 1] - kSin5[d / 5]) * fr / 5;
  return v;
}
static int isin(int d)
{
  while (d < 0)
    d += 360;
  while (d >= 360)
    d -= 360;
  if (d <= 90)
    return sin_q(d);
  if (d <= 180)
    return sin_q(180 - d);
  if (d <= 270)
    return -sin_q(d - 180);
  return -sin_q(360 - d);
}
static int icos(int d)
{
  return isin(d + 90);
}

struct lay {
  uint8_t convex_only, flags;
  struct chs_drawing *d;
  uint32_t max_polys, M;
  int band_h, bands_used, n_bands;
};

/* the point at degrees (0 up, clockwise) and radius r from c, in whole units, rounded */
static void polar(int cx, int cy, int deg, int r, int16_t *x, int16_t *y)
{
  int sx = r * isin(deg), sy = -r * icos(deg);
  *x = (int16_t)(cx + (sx >= 0 ? (sx + 512) / 1024 : -((-sx + 512) / 1024)));
  *y = (int16_t)(cy + (sy >= 0 ? (sy + 512) / 1024 : -((-sy + 512) / 1024)));
}

/* one polygon into the drawing (the unit-only first-point rule is the service's: chs_fit_drawing) */
static int emit(struct lay *l, const struct chs_pt *p, uint32_t n, uint8_t tone)
{
  struct chs_pt t[CHS_DRAW_POINTS > 96 ? 96 : CHS_DRAW_POINTS];
  struct chs_drawing *d = l->d;
  uint32_t i;
  if (n > sizeof t / sizeof t[0])
    return 0;
  for (i = 0; i < n; i++)
    t[i] = p[i];
  if (n < 3)
    return 1; /* nothing left of it, not an error */
  if (d->n_poly >= l->max_polys || d->n_pt + n > CHS_DRAW_POINTS)
    return 0;
  d->poly[d->n_poly].first = d->n_pt;
  d->poly[d->n_poly].n = (uint16_t)n;
  d->poly[d->n_poly].tone = tone;
  d->poly[d->n_poly].colour = 0;
  d->poly[d->n_poly].flags = l->flags;
  d->poly[d->n_poly].reserved = 0;
  d->n_poly++;
  for (i = 0; i < n; i++)
    d->pt[d->n_pt++] = t[i];
  return 1;
}

/* a convex polygon, cut into convex ones of at most M points when it has more */
static int emit_convex(struct lay *l, const struct chs_pt *p, uint32_t n, uint8_t tone)
{
  uint32_t M = l->M, at, last, m, i;
  struct chs_pt part[8];
  if (n <= M)
    return emit(l, p, n, tone);
  if (M > 8)
    M = 8;
  for (i = 0; i < M; i++)
    part[i] = p[i];
  if (!emit(l, part, M, tone))
    return 0;
  at = M;
  last = M - 1;
  while (at < n) {
    m = 0;
    part[m++] = p[0];
    part[m++] = p[last];
    while (m < M && at < n) {
      part[m++] = p[at];
      last = at++;
    }
    if (m >= 3 && !emit(l, part, m, tone))
      return 0;
  }
  return 1;
}

static int emit_rect(struct lay *l, int x0, int y0, int x1, int y1, uint8_t tone)
{
  struct chs_pt q[4];
  q[0].x = (int16_t)x0;
  q[0].y = (int16_t)y0;
  q[1].x = (int16_t)x1;
  q[1].y = (int16_t)y0;
  q[2].x = (int16_t)x1;
  q[2].y = (int16_t)y1;
  q[3].x = (int16_t)x0;
  q[3].y = (int16_t)y1;
  return emit_convex(l, q, 4, tone);
}

/* ---- text ----------------------------------------------------------------------------------------------------------------------- */

static const uint32_t kPow10[10] = { 1u, 10u, 100u, 1000u, 10000u, 100000u, 1000000u, 10000000u, 100000000u, 1000000000u };

/* value scaled by 10^decimals as text: "-12.5" */
static void put_value(char *s, unsigned size, unsigned *n, int32_t v, unsigned decimals)
{
  uint32_t mag = v < 0 ? 0u - (uint32_t)v : (uint32_t)v;
  if (decimals > 9)
    decimals = 9;
  if (v < 0)
    chsd_put_s(s, size, n, "-");
  if (!decimals)
    chsd_put_u(s, size, n, mag);
  else {
    uint32_t ip = chsd_udiv(mag, kPow10[decimals]), fp = mag - ip * kPow10[decimals];
    unsigned digits = 0, z;
    uint32_t t = fp;
    chsd_put_u(s, size, n, ip);
    chsd_put_s(s, size, n, ".");
    while (t) { /* digits in fp */
      t = t / 10u;
      digits++;
    }
    for (z = digits; z < decimals; z++)
      chsd_put_s(s, size, n, "0");
    if (fp)
      chsd_put_u(s, size, n, fp);
  }
}

static void line_of(const struct chsd_widget *w, char *text, unsigned size)
{
  unsigned n = 0;
  text[0] = 0;
  if (w->style == CHSD_STYLE_TEXT) {
    if (w->label[0]) {
      chsd_put_s(text, size, &n, w->label);
      chsd_put_s(text, size, &n, " ");
    }
    chsd_put_s(text, size, &n, w->text);
    return;
  }
  if (w->label[0]) {
    chsd_put_s(text, size, &n, w->label);
    chsd_put_s(text, size, &n, " ");
  }
  put_value(text, size, &n, w->value, w->decimals);
  if (w->unit[0]) {
    chsd_put_s(text, size, &n, " ");
    chsd_put_s(text, size, &n, w->unit);
  }
}

/* the line cut after `max` characters (UTF-8: never inside one); max 0 leaves it as it is */
static void cut_chars(char *s, unsigned max)
{
  unsigned chars = 0, i;
  if (!max)
    return;
  for (i = 0; s[i]; i++) {
    if (((uint8_t)s[i] & 0xC0u) == 0x80u) /* continuation byte: part of the character before */
      continue;
    if (chars == max) {
      s[i] = 0;
      return;
    }
    chars++;
  }
}

/* text lines only: one line per widget, in order, into the lines the area has */
static int widgets_text_only(const struct chsd_widget *w, unsigned n, const struct chs_area_info *info, struct chs_drawing *out)
{
  unsigned i, shown = 0, role = CHS_TEXT_LINE1;
  for (i = 0; i < n && i < CHSD_WIDGETS_MAX; i++) {
    struct chs_draw_text *t;
    while (role <= CHS_TEXT_LINE3 && !(info->text_roles & (1u << role)))
      role++;
    if (role > CHS_TEXT_LINE3 || out->n_text >= CHS_DRAW_TEXTS)
      break; /* no line left: the rest is left out */
    t = &out->text[out->n_text++];
    t->role = (uint8_t)role++;
    t->colour = 0;
    t->reserved[0] = t->reserved[1] = 0;
    line_of(&w[i], t->text, sizeof t->text);
    cut_chars(t->text, info->text_chars);
    shown++;
  }
  return (int)shown;
}

/* ---- graphics ---------------------------------------------------------------------------------------------------------------------- */

/* where the value lies between min and max: *num / *den with den < 65536 (so a product with a coordinate stays in 32 bits); 0 when the
 * range is empty */
static int fraction(int32_t value, int32_t lo, int32_t hi, uint32_t *num, uint32_t *den)
{
  uint32_t n, d;
  if (hi <= lo)
    return 0;
  if (value < lo)
    value = lo;
  if (value > hi)
    value = hi;
  n = (uint32_t)value - (uint32_t)lo;
  d = (uint32_t)hi - (uint32_t)lo;
  while (d >= 65536u) {
    d >>= 1;
    n >>= 1;
  }
  *num = n;
  *den = d ? d : 1;
  return 1;
}

static int draw_bar(struct lay *l, const struct chsd_widget *w, int bx, int y, int bw)
{
  int h = l->band_h, ty0 = y + h / 4, ty1 = y + h - h / 4, tx0 = bx + 1, tx1 = bx + bw - 1, inset = (ty1 - ty0 >= 4) ? 1 : 0;
  uint32_t num, den;
  if (tx1 - tx0 < 4 || ty1 - ty0 < 2)
    return 1;
  if (!emit_rect(l, tx0, ty0, tx1, ty1, CHS_TONE_CONTEXT))
    return 0;
  if (fraction(w->value, w->min, w->max, &num, &den)) {
    int room = tx1 - tx0 - 2 * inset, fw = (int)chsd_udiv(num * (uint32_t)room, den);
    if (fw > 0 && !emit_rect(l, tx0 + inset, ty0 + inset, tx0 + inset + fw, ty1 - inset, CHS_TONE_ROUTE))
      return 0;
  }
  return 1;
}

/* one piece of the gauge between two angles (0 up, clockwise) */
static int arc_piece(struct lay *l, int cx, int cy, int ro, int ri, int a0, int a1, uint8_t tone)
{
  struct chs_pt q[4];
  polar(cx, cy, a0, ro, &q[0].x, &q[0].y);
  polar(cx, cy, a1, ro, &q[1].x, &q[1].y);
  polar(cx, cy, a1, ri, &q[2].x, &q[2].y);
  polar(cx, cy, a0, ri, &q[3].x, &q[3].y);
  return emit_convex(l, q, 4, tone);
}

static int draw_arc(struct lay *l, const struct chsd_widget *w, int bx, int y, int bw)
{
  int h = l->band_h, side = bw < h ? bw : h, ro = (side >> 1) - 1, thick = ro >> 2, ri, cx = bx + (bw >> 1), cy = y + (h >> 1), a, filled = 0;
  uint32_t num, den;
  if (ro < 4)
    return 1;
  if (thick < 2)
    thick = 2;
  ri = ro - thick;
  if (fraction(w->value, w->min, w->max, &num, &den))
    filled = (int)chsd_udiv(num * 270u, den);
  for (a = 0; a < 270; a += 45) /* the track, from lower left over the top to lower right */
    if (!arc_piece(l, cx, cy, ro, ri, 225 + a, 225 + a + 45, CHS_TONE_CONTEXT))
      return 0;
  for (a = 0; a < filled; a += 45) {
    int end = a + 45 < filled ? a + 45 : filled;
    if (end - a >= 3 && !arc_piece(l, cx, cy, ro, ri, 225 + a, 225 + end, CHS_TONE_ROUTE))
      return 0;
  }
  return 1;
}

static int draw_series(struct lay *l, const struct chsd_widget *w, int bx, int y, int bw)
{
  int n = w->n_series > 32 ? 32 : w->n_series, h = l->band_h, x0 = bx + 2, pw = bw - 4, y0 = y + 2, ph = h - 4;
  int32_t lo, hi;
  uint32_t range, m, i;
  struct chs_pt top[32], bot[32], poly[64];
  int whole;
  if (n < 2 || pw < 4 || ph < 2)
    return 1;
  if (w->max > w->min) {
    lo = w->min;
    hi = w->max;
  } else {
    lo = hi = w->series[0];
    for (i = 1; i < (uint32_t)n; i++) {
      if (w->series[i] < lo)
        lo = w->series[i];
      if (w->series[i] > hi)
        hi = w->series[i];
    }
  }
  range = (uint32_t)hi - (uint32_t)lo;
  whole = !l->convex_only && l->M >= 8;
  m = (uint32_t)n;
  if (whole) {
    if (m > l->M / 2)
      m = l->M / 2;
  } else {
    if (m > 9)
      m = 9;
    if (l->d->n_poly + (m - 1) > l->max_polys)
      m = l->max_polys > l->d->n_poly ? l->max_polys - l->d->n_poly + 1 : 0;
  }
  if (m < 2)
    return 1;
  for (i = 0; i < m; i++) {
    uint32_t idx = chsd_udiv(i * (uint32_t)(n - 1), m - 1);
    int32_t v = w->series[idx];
    int yy, xx = x0 + (int)chsd_udiv(i * (uint32_t)pw, m - 1);
    if (v < lo)
      v = lo;
    if (v > hi)
      v = hi;
    yy = y0 + ph - (range ? (int)chsd_udiv(((uint32_t)v - (uint32_t)lo) * (uint32_t)ph, range) : ph >> 1);
    top[i].x = bot[i].x = (int16_t)xx;
    top[i].y = (int16_t)(yy - 1); /* a line two units thick */
    bot[i].y = (int16_t)(yy + 1);
    if (top[i].y < y0 - 1)
      top[i].y = (int16_t)(y0 - 1);
  }
  if (whole) {
    for (i = 0; i < m; i++)
      poly[i] = top[i];
    for (i = 0; i < m; i++)
      poly[m + i] = bot[m - 1 - i];
    return emit(l, poly, 2 * m, CHS_TONE_ROUTE);
  }
  for (i = 0; i + 1 < m; i++) {
    struct chs_pt q[4];
    q[0] = top[i];
    q[1] = top[i + 1];
    q[2] = bot[i + 1];
    q[3] = bot[i];
    if (!emit_convex(l, q, 4, CHS_TONE_ROUTE))
      return 0;
  }
  return 1;
}

int chsd_widgets(const struct chsd_widget *w, unsigned n, const struct chs_area_info *info, struct chs_drawing *out)
{
  struct lay l;
  unsigned i, shown = 0, next_line = CHS_TEXT_LINE1;
  int W, H;
  if (!out || !info || (n && !w))
    return CHS_E_ARG;
  out->n_poly = 0;
  out->n_pt = 0;
  out->n_text = 0;
  out->bar = CHS_DRAW_NO_BAR;
  out->urgent = 0;
  out->reserved = 0;
  if (!(info->installed & CHS_KIND_DRAWING))
    return CHS_E_UNSUPPORTED;
  W = info->width;
  H = info->height;
  if (!W && !H)
    return widgets_text_only(w, n, info, out);
  if (W < 4 || H < 2)
    return CHS_E_ARG;
  l.max_polys = info->poly_count && info->poly_count < CHS_DRAW_POLYS ? info->poly_count : CHS_DRAW_POLYS;
  l.M = info->poly_points ? info->poly_points : 96;
  if (l.M < 3)
    l.M = 3;
  if (l.M > 96)
    l.M = 96;
  l.convex_only = (info->poly_flags & CHS_POLY_CONCAVE) ? 0 : 1;
  l.flags = 0;
  if (info->poly_flags == 0 || (info->poly_flags & CHS_POLY_FILLED))
    l.flags = CHS_DRAW_FILLED; /* the gauges are drawn filled where the unit can; else as outlines */
  l.d = out;
  l.n_bands = H >= 24 ? 4 : H >= 18 ? 3 : H >= 12 ? 2 : 1;
  l.band_h = l.n_bands == 4 ? (H >> 2) : l.n_bands == 3 ? (int)(chsd_udiv((uint32_t)H, 3u)) : l.n_bands == 2 ? (H >> 1) : H;
  l.bands_used = 0;
  for (i = 0; i < n && i < CHSD_WIDGETS_MAX; i++) {
    const struct chsd_widget *x = &w[i];
    unsigned before_poly = out->n_poly, before_pt = out->n_pt;
    int gfx = x->style == CHSD_STYLE_BAR || x->style == CHSD_STYLE_ARC || x->style == CHSD_STYLE_SERIES, ok = 1;
    int have_line;
    while (next_line <= CHS_TEXT_LINE3 && !(info->text_roles & (1u << next_line)))
      next_line++;
    have_line = next_line <= CHS_TEXT_LINE3 && out->n_text < CHS_DRAW_TEXTS;
    if (!gfx && !have_line)
      break; /* a reading with nowhere to be written */
    if (gfx) {
      int y = l.bands_used * l.band_h;
      if (l.bands_used >= l.n_bands)
        break;
      ok = x->style == CHSD_STYLE_BAR ? draw_bar(&l, x, 0, y, W)
           : x->style == CHSD_STYLE_ARC ? draw_arc(&l, x, 0, y, W)
                                        : draw_series(&l, x, 0, y, W);
      if (!ok) { /* the drawing is full: this widget and the rest are left out */
        out->n_poly = (uint16_t)before_poly;
        out->n_pt = (uint16_t)before_pt;
        break;
      }
      l.bands_used++;
    }
    if (have_line) {
      struct chs_draw_text *t = &out->text[out->n_text++];
      t->role = (uint8_t)next_line++;
      t->colour = 0;
      t->reserved[0] = t->reserved[1] = 0;
      line_of(x, t->text, sizeof t->text);
    }
    shown++;
  }
  return (int)shown;
}
