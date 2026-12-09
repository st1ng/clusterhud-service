/* arbiter.c - who is shown where (docs/ARCHITECTURE.md, "Priority rule").
 *
 * A pure function of (claims, env): no clock, no I/O, no state. Hysteresis is
 * the core's job. Ships to the unit: C99, no floating point, no division, no
 * allocation, no libc at all (names are compared by hand).
 *
 * Per display:
 *   rules 1-2  standalone / off / factory decide the whole display at once;
 *   rules 3-4  each claim is cut to the kinds it can show here now;
 *   rules 5-8  each area gets its best claim (level, user order, recency);
 *   shares     areas that exclude each other: the better area winner keeps the
 *              surface, the other area gets nobody (why COVERED);
 *   rule 9     extended bitmaps take the areas they cover from lower owners.
 *
 * Readings of the rule text where it leaves a choice (also in the report):
 *  - Levels: CRITICAL 3, HIGH 2, normal 1. `near` guidance counts as HIGH, but
 *    only in GUIDANCE and only while the claim's guidance kind is usable there
 *    (rule 4 may have removed it). urgent_off_<app> removes the app's urgency
 *    but not `near`: near is the service's own judgement of the road, not the
 *    app's request.
 *  - `shares` is treated as symmetric: a excludes b if either side says so
 *    (profile data may list it on one side only; showing two things on one
 *    surface is the unsafe mistake).
 *  - Between areas that exclude each other the user's order lists cannot be
 *    compared (they are per area), so the cross-area rank is: level, then the
 *    fixed area precedence GUIDANCE > SIDE > MAP. That keeps the surface stable
 *    (no flip when an app merely restarts its content) and keeps guidance up:
 *    normal guidance beats a normal widget; a HIGH widget beats normal guidance
 *    ("HIGH wins its area"); near guidance (HIGH) beats a HIGH widget - this is
 *    the "may take SIDE when both cannot be up together" of rule 6; CRITICAL
 *    beats everything it shares a surface with (rule 5). Two CRITICALs on one
 *    surface: area precedence.
 *  - Rule 9, "unless they rank higher by rules 5-7": the covered owner keeps its
 *    area when its level is higher, or the levels are equal and the user's
 *    order puts it ahead of the bitmap's app in either the covered area's list
 *    or the bitmap area's list (conflicting lists: the covered owner keeps it -
 *    nothing hidden is the safer side). Otherwise the bitmap takes the area,
 *    whose owner becomes nobody with why COVERED (the bitmap's session is not
 *    reported as owner there: it never claimed that area).
 *  - When a covered owner keeps its area, the bitmap's area gets
 *    nominal_only = 1 (the core draws it clipped to the nominal box) and the
 *    bitmap then takes none of the areas it covers - a picture in the nominal
 *    box hides nothing. Areas it does take: nobody, why COVERED, by = bitmap
 *    session. A `shares` loser: nobody, why COVERED, by = the session that
 *    kept the surface.
 *  - A covered or shares-excluded area gets nobody, not its next candidate:
 *    the surface is hidden for every app.
 *  - Ties: rule 8 compares active_since as a signed 32-bit difference (the ms
 *    clock wraps after 49 days); then the lower session id wins. Claims are
 *    visited in a canonical order (session, display, area, bytes), so the
 *    result never depends on the order of claims[].
 *  - An area with nobody says why: OFF if an off_<app> claim was skipped,
 *    EITHER_OR if a claim lost all its kinds to rule 4, COVERED if hidden.
 *  - Urgency values above CRITICAL are not valid and count as normal.
 */
/* No system layer: the arbiter calls nothing from the C library, so it needs
 * neither src/port/chs_port.h nor sys.h; <stdint.h> comes via clusterhud.h. */
#include "arbiter.h"

/* every kind that exists: guidance data, bitmap, video, drawing (0x02 and 0x04 are free) */
#define KINDS_VALID (CHS_KIND_GUIDANCE | CHS_KIND_BITMAP | CHS_KIND_VIDEO | CHS_KIND_DRAWING)

enum { LV_NONE = 0, LV_NORMAL = 1, LV_HIGH = 2, LV_CRITICAL = 3 };

#define NAME_LEN 16

struct pick {
  int     ci;     /* index into claims[], -1: nobody */
  uint8_t kinds;  /* fresh, claimed and usable now */
  uint8_t level;  /* LV_* */
  uint8_t why;    /* ARB_WHY_* */
  uint8_t nominal_only; /* 1: its extended bitmap was refused (rule 9) */
  uint32_t by;    /* why COVERED: the session whose content hides the area */
};

/* ---- names --------------------------------------------------------------- */

/* Both are NUL-terminated or exactly NAME_LEN bytes long. */
static int name_eq(const char *x, const char *y)
{
  unsigned i;
  for (i = 0; i < NAME_LEN; i++) {
    if (x[i] != y[i]) return 0;
    if (!x[i]) return 1;
  }
  return 1;
}

/* Switch lists (off_<app>, urgent_off_<app>): every non-empty entry counts. */
static int in_set(const char (*l)[NAME_LEN], const char *app)
{
  unsigned i;
  for (i = 0; i < ARB_ORDER_MAX; i++)
    if (l[i][0] && name_eq(l[i], app)) return 1;
  return 0;
}

/* Position in an order list ("" ends it); ARB_ORDER_MAX when not listed. */
static unsigned order_pos(const char (*l)[NAME_LEN], const char *app)
{
  unsigned i;
  for (i = 0; i < ARB_ORDER_MAX && l[i][0]; i++)
    if (name_eq(l[i], app)) return i;
  return ARB_ORDER_MAX;
}

/* ---- canonical order of the claims ---------------------------------------- */

static int bytes_cmp(const void *x, const void *y, unsigned n)
{
  const uint8_t *p = (const uint8_t *)x, *q = (const uint8_t *)y;
  unsigned i;
  for (i = 0; i < n; i++)
    if (p[i] != q[i]) return p[i] < q[i] ? -1 : 1;
  return 0;
}

static int claim_before(const struct arb_claim *x, const struct arb_claim *y)
{
  if (x->session != y->session) return x->session < y->session;
  if (x->display != y->display) return x->display < y->display;
  if (x->area != y->area) return x->area < y->area;
  return bytes_cmp(x, y, sizeof *x) < 0;
}

/* Insertion sort of indexes; n <= ARB_MAX_CLAIMS. */
static void canonical(const struct arb_claim *c, unsigned n, uint8_t *ix)
{
  unsigned i, j;
  for (i = 0; i < n; i++) {
    uint8_t v = (uint8_t)i;
    for (j = i; j > 0 && claim_before(&c[v], &c[ix[j - 1]]); j--) ix[j] = ix[j - 1];
    ix[j] = v;
  }
}

/* ---- per-claim rules ------------------------------------------------------- */

/* Rule 1: off_<app> - that app is never shown. */
static int rule1_app_off(const struct arb_env *e, const struct arb_claim *c)
{
  return in_set(e->off_app, c->app);
}

/* Rule 3: only kinds available now and with fresh content count. */
static uint8_t rule3_usable(const struct arb_display *dp, const struct arb_claim *c)
{
  return (uint8_t)(c->kinds & c->fresh & dp->usable[c->area] & KINDS_VALID);
}

/* Rule 4: on an either-or display, guidance counts only where the car points. */
static uint8_t rule4_either_or(const struct arb_display *dp, uint8_t k)
{
  if (dp->either_or && !dp->navi_here) k &= (uint8_t)~CHS_KIND_GUIDANCE;
  return k;
}

/* Rules 5 and 6: the claim's level. urgent_off_<app> removes urgency. */
static uint8_t rule56_level(const struct arb_env *e, const struct arb_claim *c, uint8_t k, uint8_t *why)
{
  uint8_t u = c->urgent;
  if (u && in_set(e->urgent_off, c->app)) u = CHS_URGENT_NORMAL;
  if (u == CHS_URGENT_CRITICAL) { *why = ARB_WHY_URGENT; return LV_CRITICAL; } /* rule 5 */
  if (u == CHS_URGENT_HIGH) { *why = ARB_WHY_URGENT; return LV_HIGH; }         /* rule 6 */
  /* rule 6, near; near_off_<app> takes it away (car 2026-12-09: the user's full-width map over CarPlay's arrow) */
  if (c->near && c->area == CHS_AREA_GUIDANCE && k && !in_set(e->near_off, c->app)) {
    *why = ARB_WHY_NEAR;
    return LV_HIGH;
  }
  *why = ARB_WHY_NONE;
  return LV_NORMAL;
}

/* Rules 5-8 inside one area: >0 when claim x beats claim y. Rule 7 user order
 * (listed beats unlisted, earlier beats later), rule 8 most recent, then the
 * lower session id. */
static int rank_in_area(const struct arb_env *e, unsigned d, unsigned a,
                        const struct arb_claim *x, uint8_t lx, const struct arb_claim *y, uint8_t ly)
{
  unsigned px, py;
  int32_t dt;
  if (lx != ly) return lx > ly ? 1 : -1;                      /* rules 5, 6 */
  px = order_pos(e->order[d][a], x->app);                     /* rule 7 */
  py = order_pos(e->order[d][a], y->app);
  if (px != py) return px < py ? 1 : -1;
  dt = (int32_t)(x->active_since - y->active_since);         /* rule 8 */
  if (dt) return dt > 0 ? 1 : -1;
  if (x->session != y->session) return x->session < y->session ? 1 : -1;
  return 0;
}

/* ---- per-area choice -------------------------------------------------------- */

static void pick_area(const struct arb_claim *cl, const uint8_t *ix, unsigned n,
                      const struct arb_env *e, unsigned d, unsigned a, struct pick *p)
{
  const struct arb_display *dp = &e->display[d];
  unsigned j;
  int saw_off = 0, saw_eo = 0;
  uint8_t bwhy = ARB_WHY_NONE;
  p->ci = -1;
  p->kinds = 0;
  p->level = LV_NONE;
  p->why = ARB_WHY_NONE;
  p->nominal_only = 0;
  p->by = 0;
  for (j = 0; j < n; j++) {
    const struct arb_claim *c = &cl[ix[j]];
    uint8_t k, k4, lv, why;
    if (c->display != d || c->area != a) continue;
    if (rule1_app_off(e, c)) { saw_off = 1; continue; }
    k = rule3_usable(dp, c);
    k4 = rule4_either_or(dp, k);
    if (k && !k4) saw_eo = 1;
    if (!k4) continue;
    lv = rule56_level(e, c, k4, &why);
    if (p->ci >= 0 && rank_in_area(e, d, a, c, lv, &cl[p->ci], p->level) <= 0) continue;
    p->ci = (int)ix[j];
    p->kinds = k4;
    p->level = lv;
    bwhy = why;
  }
  if (p->ci < 0) {
    p->why = saw_off ? ARB_WHY_OFF : saw_eo ? ARB_WHY_EITHER_OR : ARB_WHY_NONE;
    return;
  }
  if (bwhy == ARB_WHY_NONE) /* not lifted: listed -> ORDER, else it won by recency (or alone) */
    bwhy = order_pos(e->order[d][a], cl[p->ci].app) < ARB_ORDER_MAX ? ARB_WHY_ORDER : ARB_WHY_RECENT;
  p->why = bwhy;
}

static void drop(struct pick *p, uint8_t why, uint32_t by)
{
  p->by = by;
  p->nominal_only = 0;
  p->ci = -1;
  p->kinds = 0;
  p->level = LV_NONE;
  p->why = why;
}

/* Areas in cross-area rank: level, then GUIDANCE > SIDE > MAP. */
static void cross_order(const struct pick *w, uint8_t *ord)
{
  unsigned i, j;
  for (i = 0; i < CHS_AREAS; i++) {
    uint8_t v = (uint8_t)i;
    for (j = i; j > 0 && w[v].level > w[ord[j - 1]].level; j--) ord[j] = ord[j - 1];
    ord[j] = v;
  }
}

static int excludes(const struct arb_display *dp, unsigned a, unsigned b)
{
  return a != b && (((dp->shares[a] >> b) & 1u) || ((dp->shares[b] >> a) & 1u));
}

/* Rules 5 and 6 across areas (`shares`): two areas that exclude each other are
 * never both owned. The higher area winner keeps the surface: CRITICAL takes
 * every area it shares a surface with (rule 5), HIGH and near guidance take a
 * normal neighbour, near guidance takes SIDE from a HIGH widget (rule 6). */
static void shares_resolve(const struct arb_claim *cl, const struct arb_display *dp, struct pick *w)
{
  uint8_t ord[CHS_AREAS];
  unsigned i, j, kept = 0;
  cross_order(w, ord);
  for (i = 0; i < CHS_AREAS; i++) {
    unsigned a = ord[i];
    int hit = -1;
    if (w[a].ci < 0) continue;
    for (j = 0; j < CHS_AREAS; j++) /* `by`: the lowest kept area that excludes it */
      if (hit < 0 && ((kept >> j) & 1u) && excludes(dp, a, j)) hit = (int)j;
    if (hit >= 0) drop(&w[a], ARB_WHY_COVERED, cl[w[hit].ci].session);
    else kept |= 1u << a;
  }
}

/* Rule 9: does the owner `cv` of covered area b keep it against the extended
 * bitmap owner `bm` of area a? Only by rules 5-7: a higher level, or at equal
 * level ahead of the bitmap's app in the user's order (either list). */
static int rule9_covered_keeps(const struct arb_env *e, unsigned d, unsigned a, unsigned b,
                               const struct arb_claim *bm, uint8_t lbm,
                               const struct arb_claim *cv, uint8_t lcv)
{
  if (lcv != lbm) return lcv > lbm;
  if (order_pos(e->order[d][b], cv->app) < order_pos(e->order[d][b], bm->app)) return 1;
  if (order_pos(e->order[d][a], cv->app) < order_pos(e->order[d][a], bm->app)) return 1;
  return 0;
}

/* Rule 9: an owner showing an extended bitmap takes the areas it covers. When
 * the covered owner keeps its area the bitmap stays in its own area and the
 * core draws it in the nominal box (see the head comment). */
static void rule9_cover(const struct arb_claim *cl, const struct arb_env *e, unsigned d, struct pick *w)
{
  const struct arb_display *dp = &e->display[d];
  uint8_t ord[CHS_AREAS];
  unsigned i, b;
  cross_order(w, ord);
  for (i = 0; i < CHS_AREAS; i++) {
    unsigned a = ord[i];
    const struct arb_claim *bm;
    if (w[a].ci < 0) continue; /* nobody, or itself covered by a better bitmap */
    bm = &cl[w[a].ci];
    if (!bm->extended || !(w[a].kinds & CHS_KIND_BITMAP)) continue;
    /* first pass: one covered owner that ranks higher refuses the whole
     * extended box - the bitmap is then drawn in the nominal box and covers
     * nothing, so it takes no area at all (not even the ones it would win) */
    for (b = 0; b < CHS_AREAS; b++) {
      if (b == a || !((dp->extended_covers[a] >> b) & 1u) || w[b].ci < 0) continue;
      if (cl[w[b].ci].session == bm->session) continue; /* its own content */
      if (rule9_covered_keeps(e, d, a, b, bm, w[a].level, &cl[w[b].ci], w[b].level)) w[a].nominal_only = 1;
    }
    if (w[a].nominal_only) continue;
    for (b = 0; b < CHS_AREAS; b++) {
      if (b == a || !((dp->extended_covers[a] >> b) & 1u)) continue;
      if (w[b].ci < 0) {
        if (w[b].why == ARB_WHY_NONE) {
          w[b].why = ARB_WHY_COVERED;
          w[b].by = bm->session;
        }
        continue;
      }
      if (cl[w[b].ci].session == bm->session) continue;
      drop(&w[b], ARB_WHY_COVERED, bm->session);
    }
  }
}

/* ---- the decision ------------------------------------------------------------- */

static void set_all(struct arb_owner *o, uint8_t level, uint8_t why)
{
  unsigned a;
  for (a = 0; a < CHS_AREAS; a++) {
    o[a].session = 0;
    o[a].kinds = 0;
    o[a].level = level;
    o[a].why = why;
    o[a].nominal_only = 0;
    o[a].by = 0;
  }
}

static void decide_display(const struct arb_claim *cl, const uint8_t *ix, unsigned n,
                           const struct arb_env *e, unsigned d, struct arb_owner *o)
{
  const struct arb_display *dp = &e->display[d];
  struct pick w[CHS_AREAS];
  unsigned a;
  if (e->standalone) { set_all(o, 255, ARB_WHY_STANDALONE); return; } /* rule 1 */
  if (dp->off) { set_all(o, 255, ARB_WHY_OFF); return; }             /* rule 1, off_<display> */
  if (dp->factory) { set_all(o, 0, ARB_WHY_FACTORY); return; }       /* rule 2 */
  for (a = 0; a < CHS_AREAS; a++) pick_area(cl, ix, n, e, d, a, &w[a]); /* rules 1, 3-8 */
  shares_resolve(cl, dp, w);                                                /* rules 5, 6 */
  rule9_cover(cl, e, d, w);                                             /* rule 9 */
  for (a = 0; a < CHS_AREAS; a++) {
    o[a].why = w[a].why;
    o[a].nominal_only = w[a].nominal_only;
    o[a].by = w[a].by;
    if (w[a].ci < 0) {
      o[a].session = 0;
      o[a].kinds = 0;
      o[a].level = 255;
    } else {
      o[a].session = cl[w[a].ci].session;
      o[a].kinds = w[a].kinds;
      o[a].level = 1;
    }
  }
}

void arb_decide(const struct arb_claim *claims, unsigned n, const struct arb_env *env, struct arb_result *out)
{
  uint8_t ix[ARB_MAX_CLAIMS];
  unsigned d;
  if (n > ARB_MAX_CLAIMS) n = ARB_MAX_CLAIMS; /* the core never builds more */
  if (!claims) n = 0;
  canonical(claims, n, ix);
  for (d = 0; d < CHS_DISPLAYS; d++) decide_display(claims, ix, n, env, d, out->owner[d]);
}
