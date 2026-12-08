// guidance.cpp - chsd_guidance: the maneuver pictures as a struct chs_drawing. Runs in the app (src/draw), never in the service.
//
// Moved from src/render/shapes.cpp, which came from nbtevo-carplay-advanced 1.5.2, src/hudshapes.h (the maintainer's own work, MIT; the
// drawings are Mapbox's: hudglyphs.h, ISC, kept byte for byte). The integer geometry is unchanged, so the pictures are the same ones: a
// Mapbox glyph or its mirror image, the roundabout computed for any exit, thin roads on the ring, the exit number, the ferry, lanes under
// the arrow, the progress fill and the effect colour. What changed:
//   * namespace chsdg (the parity test links this next to the original header); shapeOf fills a Shape instead of returning one;
//   * the work memory is file-level zero data (not re-entrant: one thread at a time);
//   * the output stage is new and works from the area the drawing is for (struct chs_area_info): the 6WA box (70,20)-(170,120) is mapped
//     into the unit's own arrow box, or a centred square of the picture; pieces are hulled again (convex) or joined into whole polygons
//     (up to the area's poly_points), split for fewer than 8 points, capped at the area's poly_count; the road, distance and unit go
//     into the text lines the area has; the bar from distance_m / step_m. Rules that belong to the unit alone (a polygon must not start
//     on a straight line) are the service's: chs_fit_drawing.
//   * the neutral maneuver (CHS_MAN_*) is turned into the iAP2 type that draws the same thing.
// Pure integer code, no libc, no floating point, no division by a variable (udiv: shift and subtract).
//
// Pieces: filled convex polygons, 3..8 points, in the 6WA box (70,20)-(170,120), y down. Tone 0 route, 1 context, 2 effect.
#include "clusterhud_draw.h"
#include "dutil.h"
#include "hudglyphs.h"

namespace chsdg {

typedef short s16;
typedef unsigned u32;
struct Pt {
  s16 x, y;
};

const s16 kSin5[19] = { 0, 89, 178, 265, 350, 433, 512, 587, 658, 724, 784, 839, 887, 928, 962, 989, 1008, 1020, 1024 };  // sin x 1024
inline int sinQ(int d) {
  int v = kSin5[d / 5];
  int fr = d % 5;
  if (fr)
    v += (kSin5[d / 5 + 1] - kSin5[d / 5]) * fr / 5;
  return v;
}  // 0..90
inline int isin(int d) {
  while (d < 0)
    d += 360;
  while (d >= 360)
    d -= 360;
  if (d <= 90)
    return sinQ(d);
  if (d <= 180)
    return sinQ(180 - d);
  if (d <= 270)
    return -sinQ(d - 180);
  return -sinQ(360 - d);
}
inline int icos(int d) {
  return isin(d + 90);
}
// a / b for a >= 0, b > 0, by shift and subtract (a counting loop would be turned back into a division by the compiler)
inline int udiv(int a, int b) {
  return (int)chsd_udiv((u32)a, (u32)b);
}

// tone: 0 the route, 1 the context, 2 the effect colour
const u32 kMaxPieces = 192;  // a maneuver takes at most 64, the lanes up to 8 x 19 more
const u32 kPiecePts = 10;    // 8 from add(); the progress fill cuts a piece, one point more
struct Shape {
  u32 n, tone;
  Pt p[kMaxPieces][kPiecePts];
  u32 k[kMaxPieces];
  unsigned char t[kMaxPieces];
};
inline int cross(Pt o, Pt a, Pt b) {
  return (a.x - o.x) * (b.y - o.y) - (a.y - o.y) * (b.x - o.x);
}
// the convex hull of k <= kPiecePts points, in place (monotone chain). Collinear and repeated points go. Returns the points left.
inline u32 hull(Pt *p, u32 k) {
  for (u32 i = 1; i < k; i++) {
    Pt v = p[i];
    u32 j = i;
    while (j && (p[j - 1].x > v.x || (p[j - 1].x == v.x && p[j - 1].y > v.y))) {
      p[j] = p[j - 1];
      j--;
    }
    p[j] = v;
  }
  Pt h[2 * kPiecePts + 1];
  u32 m = 0;
  for (u32 i = 0; i < k; i++) {
    while (m >= 2 && cross(h[m - 2], h[m - 1], p[i]) <= 0)
      m--;
    h[m++] = p[i];
  }
  for (int i = (int)k - 2, lo = (int)m + 1; i >= 0; i--) {
    while ((int)m >= lo && cross(h[m - 2], h[m - 1], p[i]) <= 0)
      m--;
    h[m++] = p[i];
  }
  if (m)
    m--;  // the last point is the first again
  for (u32 i = 0; i < m; i++)
    p[i] = h[i];
  return m;
}
inline void add(Shape &s, const Pt *q, u32 k) {
  if (s.n >= kMaxPieces || k < 3 || k > 8)
    return;
  Pt h[8];
  for (u32 i = 0; i < k; i++)
    h[i] = q[i];
  k = hull(h, k);
  if (k < 3)
    return;
  for (u32 i = 0; i < k; i++)
    s.p[s.n][i] = h[i];
  s.t[s.n] = (unsigned char)s.tone;
  s.k[s.n++] = k;
}
inline void addRect(Shape &s, int x0, int y0, int x1, int y1) {
  Pt q[4] = { { (s16)x0, (s16)y0 }, { (s16)x1, (s16)y0 }, { (s16)x1, (s16)y1 }, { (s16)x0, (s16)y1 } };
  add(s, q, 4);
}
inline void mirror(Shape &s, u32 from = 0) {
  for (u32 i = from; i < s.n; i++)
    for (u32 j = 0; j < s.k[i]; j++)
      s.p[i][j].x = (s16)(240 - s.p[i][j].x);
}

// a generated Mapbox drawing, or its mirror image
inline void addGlyph(Shape &s, const hud::glyph::Piece *g, u32 n, bool mirrored = false) {
  u32 from = s.n, was = s.tone;
  for (u32 i = 0; i < n; i++) {
    Pt q[8];
    for (u32 j = 0; j < g[i].n && j < 8; j++) {
      q[j].x = g[i].p[j][0];
      q[j].y = g[i].p[j][1];
    }
    s.tone = g[i].tone;
    add(s, q, g[i].n);
  }
  s.tone = was;
  if (mirrored)
    mirror(s, from);
}
#define CHSR_GLYPH(name) hud::glyph::k##name, hud::glyph::k##name##N

// ---- Mapbox's canvas in 1/16 units (0..512 = 32 units), y down -> the box (100 units per 32: 25/128 per 1/16 unit) ----------------
inline s16 boxX(int v) {
  return (s16)(70 + ((v * 25 + 64) >> 7));
}
inline s16 boxY(int v) {
  return (s16)(20 + ((v * 25 + 64) >> 7));
}
struct P16 {
  int x, y;
};
inline P16 mk16(int x, int y) {
  P16 p;
  p.x = x;
  p.y = y;
  return p;
}
// the point r along deg (0 up, clockwise) from c, and w to the right of that direction
inline P16 polar(P16 c, int deg, int r, int w = 0) {
  return mk16(c.x + (r * isin(deg) + w * isin(deg + 90)) / 1024, c.y - (r * icos(deg) + w * icos(deg + 90)) / 1024);
}
inline Pt mkPt(int x, int y) {
  Pt p;
  p.x = (s16)x;
  p.y = (s16)y;
  return p;
}
inline void quad16(Shape &s, P16 a, P16 b, P16 c, P16 d) {
  Pt q[4] = { mkPt(boxX(a.x), boxY(a.y)), mkPt(boxX(b.x), boxY(b.y)), mkPt(boxX(c.x), boxY(c.y)), mkPt(boxX(d.x), boxY(d.y)) };
  add(s, q, 4);
}
inline void rect16(Shape &s, int x0, int y0, int x1, int y1) {
  quad16(s, mk16(x0, y0), mk16(x1, y0), mk16(x1, y1), mk16(x0, y1));
}
// a band of the circle (radius r, width w) from angle a0 to a1, either way round, in equal pieces of at most 40 degrees
inline void arc(Shape &s, P16 c, int r, int w, int a0, int a1) {
  int span = a1 > a0 ? a1 - a0 : a0 - a1, dir = a1 > a0 ? 1 : -1;
  if (!span)
    return;
  int steps = (span + 39) / 40, step = udiv(span, steps), rem = span - step * steps, b0 = a0, ro = r + w / 2, ri = r - w / 2;
  for (int i = 1; i <= steps; i++) {
    int b1 = a0 + dir * (i * step + (i < rem ? i : rem)), d = b1 - b0;
    P16 q[5] = { polar(c, b0, ro), polar(c, b0 + d / 2, ro), polar(c, b1, ro), polar(c, b1, ri), polar(c, b0, ri) };
    Pt o[5];
    u32 k = 0;
    for (u32 j = 0; j < 5; j++)
      if (j != 1 || d > 20 || d < -20)
        o[k++] = mkPt(boxX(q[j].x), boxY(q[j].y));
    add(s, o, k);
    b0 = b1;
  }
}
// a straight road from radius r0 to r1 along deg, w wide
inline void road(Shape &s, P16 c, int deg, int r0, int r1, int w) {
  quad16(s, polar(c, deg, r0, -w / 2), polar(c, deg, r1, -w / 2), polar(c, deg, r1, w / 2), polar(c, deg, r0, w / 2));
}

// ---- the roundabout: Mapbox's drawRoundabout ---------------------------------------------------------------------------------
// Worked out for right-hand traffic (anticlockwise, from the entry below); shapeOf mirrors it for left-hand traffic.
const int kRoundaboutRadius = 104, kRoundaboutWidth = 64;  // Mapbox: radius 6.5, line 4
const int kRbUturn = -120;                                 // U-turn at the roundabout: out beside the entry, clear of it
inline int rbArc(int e) {
  int A = 180 - e;
  while (A <= 0)
    A += 360;
  while (A > 360)
    A -= 360;
  return A < 60 ? 60 : A > 300 ? 300 : A;
}
// the n - 1 exits passed before exit n, evenly round the way travelled
inline u32 passedExits(int *out, u32 n, int A) {
  u32 k = 0;
  if (n < 2)
    return 0;
  int step = udiv(A, (int)n);
  for (u32 i = 1; i < n && k < 8; i++)
    out[k++] = 180 - (int)i * step;
  return k;
}
inline bool rbRoad(int a, int out) {
  int d = a - out;
  while (d > 180)
    d -= 360;
  while (d <= -180)
    d += 360;
  return !((d > -20 && d < 20) || a > 160 || a < -160);
}
inline P16 rbCentre(int A, int k) {
  return mk16(256 + 96 * k * isin(A - 180) / 16384, 256 + 80 * k * icos(A - 180) / 16384);
}
inline bool inPicture(P16 p) {
  return p.x >= 24 && p.x <= 488 && p.y >= 8 && p.y <= 504;
}
inline P16 roundabout(Shape &s, int e, const int *roads, u32 nroads) {
  int A = rbArc(e), out = 180 - A, k = 16;
  for (; k > 12; k--) {  // the largest size at which every thin road shows 2 units outside the ring
    P16 c = rbCentre(A, k);
    int r = (kRoundaboutRadius + kRoundaboutWidth / 2) * k / 16 + 32;
    bool fit = true;
    for (u32 i = 0; fit && i < nroads; i++)
      if (rbRoad(roads[i], out))
        fit = inPicture(polar(c, roads[i], r, -14)) && inPicture(polar(c, roads[i], r, 14));
    if (fit)
      break;
  }
  P16 c = rbCentre(A, k);
  int R = kRoundaboutRadius * k / 16, W = kRoundaboutWidth * k / 16, ro = R + W / 2;
  u32 was = s.tone;
  s.tone = 1;
  for (u32 i = 0; i < nroads; i++) {
    int a = roads[i];
    if (!rbRoad(a, out))
      continue;
    int r1 = ro + 64;  // 4 units out of the ring, 1.75 wide; shorter where the picture ends
    while (r1 > ro && !(inPicture(polar(c, a, r1, -14)) && inPicture(polar(c, a, r1, 14))))
      r1 -= 8;
    if (r1 >= ro + 16)
      road(s, c, a, ro - 8, r1, 28);
  }
  arc(s, c, R, W, out, -180);  // the ring, the part not driven
  s.tone = 0;
  arc(s, c, R, W, 180, out);  // the way round
  int sw = 32 * k / 16, bottom = k < 16 ? 512 : c.y + 264 > 512 ? 512 : c.y + 264;
  rect16(s, c.x - sw, c.y + 72 * k / 16, c.x + sw, bottom);  // the entry, from below up to the ring's inner edge
  int th = -(A + 90), co = icos(th), si = isin(th);          // the exit arrow, turned out of the ring
  for (u32 i = 0; i < hud::glyph::kRbArrowN; i++) {
    const hud::glyph::Piece &g = hud::glyph::kRbArrow[i];
    Pt q[8];
    for (u32 j = 0; j < g.n && j < 8; j++) {
      int x = g.p[j][0], y = g.p[j][1];
      q[j] = mkPt(boxX(c.x + (x * co - y * si) * k / 16384), boxY(c.y + (x * si + y * co) * k / 16384));
    }
    add(s, q, g.n);
  }
  s.tone = was;
  return c;
}

// ---- the exit number: segment digits 15 x 23 box units, strokes 4 ------------------------------------------------------------
const int kDW = 15, kDH = 23, kDT = 4, kDGap = 3;
const unsigned char kSeg[10] = { 0x3f, 0x06, 0x5b, 0x4f, 0x66, 0x6d, 0x7d, 0x07, 0x7f, 0x6f };  // bit 0 a (top) .. bit 6 g (middle)
inline void digit(Shape &s, int x, int y, int d) {
  unsigned m = kSeg[d];
  int r = x + kDW - kDT;
  int m1 = y + (kDH - kDT) / 2, m2 = m1 + kDT;
  if (m & 0x01)
    addRect(s, x, y, x + kDW, y + kDT);
  if (m & 0x40)
    addRect(s, x, m1, x + kDW, m2);
  if (m & 0x08)
    addRect(s, x, y + kDH - kDT, x + kDW, y + kDH);
  if ((m & 0x06) == 0x06)
    addRect(s, r, y, x + kDW, y + kDH);  // b and c: the whole right side
  else {
    if (m & 0x02)
      addRect(s, r, y, x + kDW, m2);
    if (m & 0x04)
      addRect(s, r, m1, x + kDW, y + kDH);
  }
  if ((m & 0x30) == 0x30)
    addRect(s, x, y, x + kDT, y + kDH);  // f and e: the whole left side
  else {
    if (m & 0x20)
      addRect(s, x, y, x + kDT, m2);
    if (m & 0x10)
      addRect(s, x, m1, x + kDT, y + kDH);
  }
}
inline int numberWidth(u32 n) {
  return n < 10 ? kDW : kDT + kDGap + kDW;
}
inline void number(Shape &s, u32 n, int x, int y) {
  if (n >= 10) {
    addRect(s, x, y, x + kDT, y + kDH);
    x += kDT + kDGap;
    n -= 10;
  }
  digit(s, x, y, (int)n);
}
// (x, y) inside piece i (convex, either winding)
inline bool inside(const Shape &s, u32 i, int x, int y) {
  int sign = 0;
  for (u32 j = 0; j < s.k[i]; j++) {
    const Pt &a = s.p[i][j], &b = s.p[i][j + 1 < s.k[i] ? j + 1 : 0];
    int c = (b.x - a.x) * (y - a.y) - (b.y - a.y) * (x - a.x);
    if (c > 0) {
      if (sign < 0)
        return false;
      sign = 1;
    } else if (c < 0) {
      if (sign > 0)
        return false;
      sign = -1;
    }
  }
  return true;
}
// the rectangle x0..x1 x y0..y1 shares area with piece i (separating axes; touching is clear)
inline bool rectHits(const Shape &s, u32 i, int x0, int y0, int x1, int y1) {
  const Pt *p = s.p[i];
  u32 k = s.k[i];
  for (u32 j = 0; j < k; j++) {
    const Pt &a = p[j], &b = p[j + 1 < k ? j + 1 : 0];
    int nx = a.y - b.y, ny = b.x - a.x, pmin = 0, pmax = 0, rmin = 0, rmax = 0;
    for (u32 m = 0; m < k; m++) {
      int v = nx * p[m].x + ny * p[m].y;
      if (!m || v < pmin)
        pmin = v;
      if (!m || v > pmax)
        pmax = v;
    }
    int rx[4] = { x0, x1, x1, x0 }, ry[4] = { y0, y0, y1, y1 };
    for (int m = 0; m < 4; m++) {
      int v = nx * rx[m] + ny * ry[m];
      if (!m || v < rmin)
        rmin = v;
      if (!m || v > rmax)
        rmax = v;
    }
    if (pmax <= rmin || rmax <= pmin)
      return false;
  }
  int minx = p[0].x, maxx = p[0].x, miny = p[0].y, maxy = p[0].y;
  for (u32 m = 1; m < k; m++) {
    if (p[m].x < minx)
      minx = p[m].x;
    if (p[m].x > maxx)
      maxx = p[m].x;
    if (p[m].y < miny)
      miny = p[m].y;
    if (p[m].y > maxy)
      maxy = p[m].y;
  }
  return !(maxx <= x0 || minx >= x1 || maxy <= y0 || miny >= y1);
}
// beside the ring: the free spot nearest the ring centre (cx, cy in the box), clear of every piece and of the ring's hole, inside the
// part of the box the MINI shows (x 74..166). A grid of 2-unit cells with prefix sums picks the candidates quickly, an exact test of
// the number's rectangle against every piece settles each one.
const int kGrid = 50;
static unsigned short g_cells[kGrid + 1][kGrid + 1];  // zero data, work memory of exitNumber
inline void exitNumber(Shape &s, u32 n, int cx, int cy) {
  const int N = kGrid, kHole = 28;  // the ring's outer radius in box units, and a little
  unsigned short(*S)[kGrid + 1] = g_cells;
  for (int j = 0; j <= N; j++)
    S[j][0] = S[0][j] = 0;
  for (int j = 0; j < N; j++)
    for (int i = 0; i < N; i++) {
      int x = 71 + 2 * i, y = 21 + 2 * j, dx = x - cx, dy = y - cy;
      bool o = dx * dx + dy * dy <= kHole * kHole;
      for (u32 p = 0; !o && p < s.n; p++)
        o = inside(s, p, x, y);
      S[j + 1][i + 1] = (unsigned short)(o + S[j][i + 1] + S[j + 1][i] - S[j][i]);
    }
  int w = numberWidth(n), drawn = (int)s.n;
  for (int margin = 2; margin >= 0; margin--) {  // cells of clearance: 4 units, 2, touching
    int wc = (w + 1) / 2 + 2 * margin, hc = (kDH + 1) / 2 + 2 * margin, best = -1, bx_ = 0, by_ = 0, m = 2 * margin;
    for (int j = 0; j + hc <= N; j++)
      for (int i = 2; i + wc <= N - 2; i++) {
        if (S[j + hc][i + wc] - S[j][i + wc] - S[j + hc][i] + S[j][i])
          continue;
        int x = 70 + 2 * (i + margin), y = 20 + 2 * (j + margin), dx = x + w / 2 - cx, dy = y + kDH / 2 - cy, d = dx * dx + dy * dy;
        if (best >= 0 && d >= best)
          continue;
        int qx = cx < x - m       ? x - m
                 : cx > x + w + m ? x + w + m
                                  : cx,
            qy = cy < y - m         ? y - m
                 : cy > y + kDH + m ? y + kDH + m
                                    : cy;
        if ((qx - cx) * (qx - cx) + (qy - cy) * (qy - cy) < kHole * kHole)
          continue;
        bool hit = false;
        for (int p = 0; !hit && p < drawn; p++)
          hit = rectHits(s, (u32)p, x - m, y - m, x + w + m, y + kDH + m);
        if (!hit) {
          best = d;
          bx_ = x;
          by_ = y;
        }
      }
    if (best >= 0) {
      s.tone = 0;
      number(s, n, bx_, by_);
      return;
    }
  }
  s.tone = 0;
  number(s, n, 76, 118 - kDH);  // nowhere free: bottom left
}

// ---- ferry: hull, cabin with windows, funnel, waves ----------------------------------------------------------------------------
inline void ferry(Shape &s) {
  quad16(s, mk16(48, 280), mk16(464, 280), mk16(416, 376), mk16(96, 376));  // hull
  P16 cab[6] = { mk16(128, 280), mk16(128, 192), mk16(152, 168), mk16(360, 168), mk16(384, 192), mk16(384, 280) };
  Pt q[6];
  for (int i = 0; i < 6; i++)
    q[i] = mkPt(boxX(cab[i].x), boxY(cab[i].y));
  add(s, q, 6);
  quad16(s, mk16(192, 168), mk16(200, 88), mk16(264, 88), mk16(256, 168));  // funnel
  s.tone = 1;
  rect16(s, 160, 200, 208, 240);
  rect16(s, 232, 200, 280, 240);
  rect16(s, 304, 200, 352, 240);  // windows
  for (int i = 0; i < 6; i++) {   // waves: a zigzag
    int x0 = 48 + i * 69, x1 = x0 + 69, y0 = (i & 1) ? 456 : 424, y1 = (i & 1) ? 424 : 456;
    quad16(s, mk16(x0, y0 - 12), mk16(x1, y1 - 12), mk16(x1, y1 + 12), mk16(x0, y0 + 12));
  }
  s.tone = 0;
}

// a turn by its angle alone: straight, slight, turn, sharp, U-turn (to the driving side's side)
inline void byAngle(Shape &s, int a, bool lht) {
  int m = a < 0 ? -a : a;
  bool left = a < 0;
  if (m <= 20)
    addGlyph(s, CHSR_GLYPH(Arrowstraight));
  else if (m <= 65)
    addGlyph(s, CHSR_GLYPH(Arrowslightright), left);
  else if (m <= 125)
    addGlyph(s, CHSR_GLYPH(Arrowright), left);
  else if (m <= 165)
    addGlyph(s, CHSR_GLYPH(Arrowsharpright), left);
  else
    addGlyph(s, CHSR_GLYPH(Arrow180right), !lht);
}

// iAP2 RouteGuidanceManeuverType -> picture. ang/nang: the junction's roads (drawn on roundabouts)
void shapeOf(Shape &s, u32 t, int angle, u32 side, const int *ang, u32 nang) {
  chsd_zero(&s, sizeof s);
  bool lht = side == 1;
  int a = angle < -180 ? -180 : angle > 180 ? 180 : angle;
  switch (t) {
    case 51:
      addGlyph(s, CHSR_GLYPH(Arrowstraight));
      break;  // change highway
    case 1:
    case 20:
      addGlyph(s, CHSR_GLYPH(Arrowright), true);
      break;  // left; left at the end of the road
    case 2:
    case 21:
      addGlyph(s, CHSR_GLYPH(Arrowright));
      break;
    case 47:
      addGlyph(s, CHSR_GLYPH(Arrowsharpright), true);
      break;
    case 48:
      addGlyph(s, CHSR_GLYPH(Arrowsharpright));
      break;
    case 49:
      addGlyph(s, CHSR_GLYPH(Arrowslightright), true);
      break;
    case 50:
      addGlyph(s, CHSR_GLYPH(Arrowslightright));
      break;
    case 13:
    case 52:
      addGlyph(s, CHSR_GLYPH(Fork), true);
      break;  // keep left, change highway left
    case 14:
    case 53:
      addGlyph(s, CHSR_GLYPH(Fork));
      break;
    case 22:
      addGlyph(s, CHSR_GLYPH(Offramp), true);
      break;  // highway exit on the left
    case 23:
      addGlyph(s, CHSR_GLYPH(Offramp));
      break;
    case 8:
      addGlyph(s, CHSR_GLYPH(Offramp), a ? a < 0 : lht);
      break;  // off-ramp: by the angle, else the driving side
    case 9:
      addGlyph(s, CHSR_GLYPH(Merge), lht);
      break;  // on-ramp
    case 4:
    case 18:
    case 26:
      addGlyph(s, CHSR_GLYPH(Arrow180right), !lht);
      break;  // U-turns: to the left in right-hand traffic
    case 11:
      addGlyph(s, CHSR_GLYPH(Starting));
      break;  // start of the route
    case 12:
      addGlyph(s, CHSR_GLYPH(Arrive));
      break;  // arrived
    case 10:
    case 27:
      addGlyph(s, CHSR_GLYPH(Destination));
      break;  // end of navigation / of directions
    case 24:
      addGlyph(s, CHSR_GLYPH(Arriveright), true);
      break;  // destination on the left
    case 25:
      addGlyph(s, CHSR_GLYPH(Arriveright));
      break;
    case 15:
    case 16:
    case 17:
      ferry(s);
      break;  // enter, exit, change ferry
    default:
      if (t == 6 || t == 7 || t == 19 || (t >= 28 && t <= 46)) {  // roundabouts: enter, exit, U-turn, exit 1..19
        u32 n = t >= 28 ? t - 27 : 0;
        int e = t == 19 ? kRbUturn : lht ? -a : a, roads[8];
        u32 nr = 0;
        if (n < 5) {
          if (ang && nang) {
            for (u32 i = 0; i < nang && nr < 8; i++)
              roads[nr++] = lht ? -ang[i] : ang[i];
          } else
            nr = passedExits(roads, n, rbArc(e));
        }
        P16 c = roundabout(s, e, roads, nr);
        int cx = boxX(c.x), cy = boxY(c.y);
        if (lht) {
          mirror(s);
          cx = 240 - cx;
        }
        if (n >= 5)
          exitNumber(s, n, cx, cy);  // many exits: the number instead of the roads
      } else
        byAngle(s, a, lht);  // 0 no turn, 3 straight, 5 follow road, future types
  }
}

// ---- lane guidance: a strip of lane arrows under the maneuver ------------------------------------------------------------------
// Lanes are where they are on the road: left-hand traffic does not mirror them.
struct Lane {
  u32 status;  // 0 not for the route (drawn dim), 1 good, 2 preferred
  int hl;      // the angle to take from this lane, 1000 = none
  int ang[4];  // the angles the lane leads to
  u32 na;
};
const int kLaneTop = 84, kLaneBottom = 119, kLaneLeft = 74, kLaneRight = 166, kLaneMaxW = 26;
const int kLaneMinBox = 24;  // the arrow box has room for a lane strip from this size (the MINI cluster's 50 is plenty)
const int kLaneScale = 10;  // the maneuver picture at 10/16, in the box above the strip (y 20..82)

inline void shrinkPicture(Shape &s) {
  u32 o = 0;
  for (u32 i = 0; i < s.n; i++) {
    Pt q[kPiecePts];
    u32 k = s.k[i];
    for (u32 j = 0; j < k; j++)
      q[j] = mkPt(120 + (((s.p[i][j].x - 120) * kLaneScale) >> 4), 20 + (((s.p[i][j].y - 20) * kLaneScale) >> 4));
    k = hull(q, k);
    if (k < 3)
      continue;
    for (u32 j = 0; j < k; j++)
      s.p[o][j] = q[j];
    s.k[o] = k;
    s.t[o] = s.t[i];
    o++;
  }
  s.n = o;
}
inline int normLane(int a) {  // -180..180
  while (a > 180)
    a -= 360;
  while (a < -180)
    a += 360;
  return a;
}
// a U-turn: 160 degrees and more; +-180 goes to the driving side's U-turn side (left in right-hand traffic)
inline int uturnDir(int a, bool lht) {
  return a >= 160 && a < 180 ? 1 : a <= -160 && a > -180 ? -1 : lht ? 1 : -1;
}
struct LaneG {
  const hud::glyph::Piece *g;
  u32 n;
  bool mirrored;
};
inline LaneG mkLaneG(const hud::glyph::Piece *g, u32 n, bool m) {
  LaneG d;
  d.g = g;
  d.n = n;
  d.mirrored = m;
  return d;
}
const int kLaneGy = 30, kLaneGh = 410;  // the drawings' top and height in the frame
inline void laneSpan(const LaneG &d, int &x0, int &x1) {
  x0 = 480;
  x1 = 0;
  for (u32 i = 0; i < d.n; i++)
    for (u32 j = 0; j < d.g[i].n; j++) {
      int x = d.g[i].p[j][0];
      if (x < x0)
        x0 = x;
      if (x > x1)
        x1 = x;
    }
}
inline void addLaneGlyph(Shape &s, const LaneG &d, int cx, int top, int sc, bool force1, u32 pass) {
  int gx0, gx1;
  laneSpan(d, gx0, gx1);
  int gx = (gx0 + gx1) >> 1;
  u32 was = s.tone;
  for (u32 i = 0; i < d.n; i++) {
    u32 tone = force1 ? 1 : d.g[i].tone;
    if (tone != pass)
      continue;
    Pt q[8];
    for (u32 j = 0; j < d.g[i].n && j < 8; j++) {
      int dx = (d.g[i].p[j][0] - gx) * sc, dy = (d.g[i].p[j][1] - kLaneGy) * sc;
      dx = dx < 0 ? -((-dx) >> 10) : dx >> 10;
      if (dy < 0)
        dy = 0;
      q[j] = mkPt(d.mirrored ? cx - dx : cx + dx, top + (dy >> 10));
    }
    s.tone = tone;
    add(s, q, d.g[i].n);
  }
  s.tone = was;
}
inline int laneKind(int a) {  // 0 straight (up to 20 degrees), 1 slight (up to 59), 2 turn (up to 159), 3 U-turn
  int m = a < 0 ? -a : a;
  return m <= 20 ? 0 : m < 60 ? 1 : m < 160 ? 2 : 3;
}
inline LaneG laneOne(int a, bool lht) {
  int k = laneKind(a);
  if (k == 0)
    return mkLaneG(CHSR_GLYPH(LaneStraight), false);
  if (k == 1)
    return mkLaneG(CHSR_GLYPH(LaneSlightRight), a < 0);
  if (k == 2)
    return mkLaneG(CHSR_GLYPH(LaneRight), a < 0);
  return mkLaneG(CHSR_GLYPH(LaneUturn), uturnDir(a, lht) < 0);
}
struct LaneLook {
  LaneG d[2];
  u32 nd;
  bool dim0;
};
inline LaneLook laneLook(const Lane &L, bool lht) {
  int ways[2];
  u32 nw = 0;
  if (L.hl != 1000)
    ways[nw++] = normLane(L.hl);
  for (u32 j = 0; j < L.na && nw < 2; j++) {
    int a = normLane(L.ang[j]);
    if (!nw || a != ways[0])
      ways[nw++] = a;
  }
  if (!nw)
    ways[nw++] = 0;
  LaneLook v;
  v.dim0 = L.status == 0;
  int k0 = laneKind(ways[0]), k1 = nw > 1 ? laneKind(ways[1]) : -1;
  if (nw > 1 && (k0 == 0) != (k1 == 0) && (k0 == 0 ? k1 : k0) <= 2) {  // straight and a turn: one drawing
    bool left = (k0 == 0 ? ways[1] : ways[0]) < 0;
    if (v.dim0 || L.hl == 1000)
      v.d[0] = mkLaneG(CHSR_GLYPH(LaneStraightRight), left);
    else if (k0 == 0)
      v.d[0] = mkLaneG(CHSR_GLYPH(LaneStraightOnly), left);
    else
      v.d[0] = mkLaneG(CHSR_GLYPH(LaneRightOnly), left);
    v.nd = 1;
    return v;
  }
  v.d[0] = laneOne(ways[0], lht);
  v.nd = nw;
  if (nw > 1)
    v.d[1] = laneOne(ways[1], lht);
  return v;
}
inline void addLanes(Shape &s, const Lane *lanes, u32 n, bool lht) {
  if (!n)
    return;
  if (n > 8)
    n = 8;
  shrinkPicture(s);
  int span = kLaneRight - kLaneLeft, w = udiv(span, (int)n);
  if (w > kLaneMaxW)
    w = kLaneMaxW;
  int x0 = kLaneLeft + ((span - w * (int)n) >> 1), h = kLaneBottom - kLaneTop;
  LaneLook look[8];
  int sc = udiv(h * 1024, kLaneGh);  // box units per 1024 frame units: the full strip height ...
  for (u32 i = 0; i < n; i++) {
    look[i] = laneLook(lanes[i], lht);
    for (u32 j = 0; j < look[i].nd; j++) {
      int a, b;
      laneSpan(look[i].d[j], a, b);
      int m = b > a ? udiv((w - 2) * 1024, b - a) : sc;  // ... unless a drawing is then wider than its lane
      if (m < sc)
        sc = m;
    }
  }
  int top = kLaneTop + ((h - ((kLaneGh * sc) >> 10)) >> 1);
  for (u32 pass = 1; pass <= 1; pass--)  // the context tone first (1, then 0): the route tone is drawn over it
    for (u32 i = 0; i < n; i++) {
      int cx = x0 + w * (int)i + (w >> 1);
      for (u32 j = look[i].nd; j-- > 0;)  // a second way dim under the first
        addLaneGlyph(s, look[i].d[j], cx, top, sc, look[i].dim0 || j > 0, pass);
    }
  s.tone = 0;
}

// ---- effects: progress fill, blink colour ---------------------------------------------------------------------------------------
// tone 2 = the effect colour. Effects touch only the maneuver (tone 0 pieces of shapeOf), never the lanes: they are applied before addLanes.
inline int sdivp(int a, int b) {
  return a < 0 ? -udiv(-a, b) : udiv(a, b);
}  // b > 0
inline bool samePt(Pt a, Pt b) {
  return a.x == b.x && a.y == b.y;
}
// v % n for v < 2n: a % by a variable needs __aeabi_uidivmod
inline u32 wrapN(u32 v, u32 n) {
  return v >= n ? v - n : v;
}
// the part of convex piece p at or below (keepBelow, y >= yc) or at or above the line y = yc: convex, at most one point more. The
// crossing point is worked out from the edge's lower end whichever way the edge runs, so two pieces sharing an edge get the same point.
inline u32 clipY(const Pt *p, u32 k, int yc, bool keepBelow, Pt *o) {
  u32 m = 0;
  for (u32 i = 0; i < k; i++) {
    Pt a = p[i], b = p[wrapN(i + 1, k)];
    bool ina = keepBelow ? a.y >= yc : a.y <= yc, inb = keepBelow ? b.y >= yc : b.y <= yc;
    if (ina)
      o[m++] = a;
    if (ina != inb) {
      bool aLow = a.y < b.y || (a.y == b.y && a.x < b.x);
      Pt lo = aLow ? a : b, hi = aLow ? b : a;
      Pt c = mkPt(lo.x + sdivp((hi.x - lo.x) * (yc - lo.y), hi.y - lo.y), yc);
      if (!m || !samePt(o[m - 1], c))
        o[m++] = c;
    }
  }
  while (m > 1 && samePt(o[0], o[m - 1]))
    m--;
  return m;
}
// Progress fill: the maneuver's route-tone pieces from the bottom of the picture up to level/8 of its height go to tone 2 (level 0
// nothing, 8 all). A piece across the line is cut in two, the filled part first and the rest right after it.
inline void applyFill(Shape &s, u32 level) {
  if (!level)
    return;
  int y0 = 32767, y1 = -32768;
  for (u32 i = 0; i < s.n; i++)
    if (!s.t[i])
      for (u32 j = 0; j < s.k[i]; j++) {
        if (s.p[i][j].y < y0)
          y0 = s.p[i][j].y;
        if (s.p[i][j].y > y1)
          y1 = s.p[i][j].y;
      }
  if (y0 >= y1)
    return;
  int yc = level >= 8 ? y0 - 1 : y1 - (((y1 - y0) * (int)level) >> 3);
  for (u32 i = 0; i < s.n; i++) {
    if (s.t[i])
      continue;
    Pt lo[kPiecePts], up[kPiecePts];
    u32 nl = clipY(s.p[i], s.k[i], yc, true, lo), nu = clipY(s.p[i], s.k[i], yc, false, up);
    nl = nl >= 3 ? hull(lo, nl) : nl;
    nu = nu >= 3 ? hull(up, nu) : nu;  // the cut point rounded to whole units can dent a part
    // a part that rounds away leaves the other part alone in the piece
    if (nl < 3) {
      if (nu >= 3) {
        for (u32 j = 0; j < nu; j++)
          s.p[i][j] = up[j];
        s.k[i] = nu;
      }
      continue;
    }  // stays route tone
    if (nu < 3) {
      for (u32 j = 0; j < nl; j++)
        s.p[i][j] = lo[j];
      s.k[i] = nl;
      s.t[i] = 2;
      continue;
    }  // filled
    if (s.n >= kMaxPieces) {
      s.t[i] = 2;
      continue;
    }  // no room to cut it: filled whole
    for (u32 j = s.n; j > i + 1; j--) {
      for (u32 q = 0; q < kPiecePts; q++)
        s.p[j][q] = s.p[j - 1][q];
      s.k[j] = s.k[j - 1];
      s.t[j] = s.t[j - 1];
    }
    s.n++;
    for (u32 j = 0; j < nl; j++)
      s.p[i][j] = lo[j];
    s.k[i] = nl;
    s.t[i] = 2;
    for (u32 j = 0; j < nu; j++)
      s.p[i + 1][j] = up[j];
    s.k[i + 1] = nu;
    s.t[i + 1] = 0;
    i++;
  }
}
// the whole maneuver in the effect colour (the blink's bright phase)
inline void allTone(Shape &s, u32 from, u32 to) {
  for (u32 i = 0; i < s.n; i++)
    if (s.t[i] == from)
      s.t[i] = (unsigned char)to;
}

// ---- whole polygons ---------------------------------------------------------------------------------------------------------------
// The convex pieces of one tone that share an edge are joined back into one polygon of up to `limit` points, so a picture takes a few
// calls instead of up to 96. Pieces are joined only with pieces of the same tone with no other tone drawn between them, so what covers
// what stays as drawn. A ring closed on itself keeps a zero-width slit where its ends meet.
const u32 kPolyPts = 96;  // the cluster takes up to 99
const u32 kMaxPolys = 192;  // as many as pieces: joining only lessens them
struct Poly {
  u32 n;
  unsigned char t;
  Pt p[kPolyPts];
};
struct Polys {
  u32 n;
  Poly q[kMaxPolys];
};
inline void dropPt(Pt *p, u32 &n, u32 i) {
  for (u32 m = i; m + 1 < n; m++)
    p[m] = p[m + 1];
  n--;
}
// repeated points and there-and-back spikes (a, b, a) out
inline u32 tidy(Pt *p, u32 n) {
  for (bool ch = true; ch && n >= 3;) {
    ch = false;
    for (u32 i = 0; i < n && n >= 3; i++) {
      u32 j = wrapN(i + 1, n), k = wrapN(i + 2, n);  // n >= 3
      if (samePt(p[i], p[j])) {
        dropPt(p, n, j);
        ch = true;
        break;
      }
      if (samePt(p[i], p[k])) {
        u32 a = j > k ? j : k, b = j > k ? k : j;
        dropPt(p, n, a);
        dropPt(p, n, b);
        ch = true;
        break;
      }
    }
  }
  return n;
}
static Pt g_tmp[2 * kPolyPts];  // zero data, work memory of mergePieces
void mergePieces(const Shape &s, Polys &m, u32 limit) {
  m.n = 0;
  for (u32 i = 0; i < s.n && m.n < kMaxPolys; i++) {
    Poly &q = m.q[m.n++];
    q.n = s.k[i];
    q.t = s.t[i];
    for (u32 j = 0; j < q.n; j++)
      q.p[j] = s.p[i][j];
  }
  Pt *tmp = g_tmp;
  for (u32 i = 0; i < m.n; i++) {
    for (u32 j = i + 1; j < m.n; j++) {
      Poly &a = m.q[i], &b = m.q[j];
      if (a.t != b.t)
        break;  // another tone between: stop here (keeps the drawing order)
      if (a.n + b.n - 2 > limit)
        continue;
      u32 fx = ~0u, fy = 0;
      for (u32 x = 0; x < a.n && fx == ~0u; x++)
        for (u32 y = 0; y < b.n; y++)
          if (samePt(a.p[x], b.p[wrapN(y + 1, b.n)]) && samePt(a.p[wrapN(x + 1, a.n)], b.p[y])) {
            fx = x;
            fy = y;
            break;
          }
      if (fx == ~0u)
        continue;
      u32 n = 0;
      for (u32 x = 0; x <= fx; x++)
        tmp[n++] = a.p[x];
      for (u32 k = 2; k < b.n; k++)
        tmp[n++] = b.p[wrapN(fy + k, b.n)];
      for (u32 x = fx + 1; x < a.n; x++)
        tmp[n++] = a.p[x];
      n = tidy(tmp, n);
      if (n < 3 || n > limit)
        continue;
      for (u32 k = 0; k < n; k++)
        a.p[k] = tmp[k];
      a.n = n;
      for (u32 k = j; k + 1 < m.n; k++)
        m.q[k] = m.q[k + 1];
      m.n--;
      j = i;  // a grew: look at the rest again
    }
  }
}

// ---- the output stage ---------------------------------------------------------------------------------------------------------------
// What the area asks for, as the unit takes it: points per polygon, polygons per picture, convex only or any, filled or outline.
struct Map {
  int bx, by, bw, bh;
};
// floor(v / 100) for any v; the divisor is a constant
inline int fdiv100(int v) {
  return v >= 0 ? v / 100 : -((-v + 99) / 100);
}
// the 6WA box (70,20)-(170,120) linearly onto the box, kept inside it. With the MINI box (35,15,50,50) this is toMini's halving, with
// the 6WB's (66,18,100,125) it is toWide's x 1:1, y 5/4.
inline void mapPts(Pt *p, u32 k, const Map &m) {
  for (u32 i = 0; i < k; i++) {
    int x = m.bx + fdiv100((p[i].x - 70) * m.bw), y = m.by + fdiv100((p[i].y - 20) * m.bh);
    x = x < m.bx ? m.bx : x > m.bx + m.bw ? m.bx + m.bw : x;
    y = y < m.by ? m.by : y > m.by + m.bh ? m.by + m.bh : y;
    p[i].x = (s16)x;
    p[i].y = (s16)y;
  }
}
struct Sink {
  struct chs_drawing *d;
  u32 maxPolys;
  u32 flags;
  bool full;
};
inline void emit(Sink &k, const Pt *p, u32 n, unsigned tone) {
  if (k.full || n < 3)
    return;
  if (k.d->n_poly >= k.maxPolys || k.d->n_pt + n > CHS_DRAW_POINTS) {
    k.full = true;
    return;
  }
  struct chs_drawing &d = *k.d;
  struct chs_draw_poly &q = d.poly[d.n_poly];
  q.first = d.n_pt;
  q.n = (uint16_t)n;
  q.tone = (uint8_t)tone;
  q.colour = 0;
  q.flags = (uint8_t)k.flags;
  q.reserved = 0;
  d.n_poly++;
  for (u32 i = 0; i < n; i++) {
    d.pt[d.n_pt].x = p[i].x;
    d.pt[d.n_pt].y = p[i].y;
    d.n_pt++;
  }
}
// a convex polygon of k points as convex polygons of at most M points each (a fan: the first M points, then the first point with the
// last one of the part before and the next M - 2 points ...)
inline void emitSplit(Sink &k, const Pt *p, u32 n, u32 M, unsigned tone) {
  if (n <= M) {
    emit(k, p, n, tone);
    return;
  }
  Pt part[kPiecePts];
  u32 at = M;  // next point not used
  for (u32 i = 0; i < M; i++)
    part[i] = p[i];
  emit(k, part, M, tone);
  u32 last = M - 1;
  while (at < n) {
    u32 m = 0;
    part[m++] = p[0];
    part[m++] = p[last];
    while (m < M && at < n) {
      part[m++] = p[at];
      last = at++;
    }
    if (m >= 3)
      emit(k, part, m, tone);
  }
}

// every piece as convex pieces of at most M points (the fan of emitSplit); what does not fit in kMaxPieces is left out
void splitPieces(const Shape &in, Shape &out, u32 M) {
  out.n = 0;
  for (u32 i = 0; i < in.n; i++) {
    u32 n = in.k[i], at = M, last = M - 1;
    const Pt *p = in.p[i];
    if (n <= M) {
      at = n;
      last = 0;
    }
    for (u32 j = 0; j < (n < M ? n : M) && out.n < kMaxPieces; j++)
      out.p[out.n][j] = p[j];
    if (out.n >= kMaxPieces)
      return;
    out.k[out.n] = n < M ? n : M;
    out.t[out.n++] = in.t[i];
    while (at < n && out.n < kMaxPieces) {
      u32 m = 0;
      Pt *q = out.p[out.n];
      q[m++] = p[0];
      q[m++] = p[last];
      while (m < M && at < n) {
        q[m++] = p[at];
        last = at++;
      }
      if (m >= 3) {
        out.k[out.n] = m;
        out.t[out.n++] = in.t[i];
      }
    }
  }
}

struct Work {
  Shape s, cut;
  Polys m;
};
static Work g_work;  // zero data; the helper is not re-entrant (one thread at a time, as the client library)

// the junction's lane arrows as the picture code takes them
struct LaneBit {
  uint16_t bit;
  int angle;
};
const LaneBit kLaneBits[9] = { { CHS_LANE_STRAIGHT, 0 },       { CHS_LANE_SLIGHT_LEFT, -40 },  { CHS_LANE_LEFT, -90 },
                               { CHS_LANE_SHARP_LEFT, -135 },  { CHS_LANE_UTURN_LEFT, -170 }, { CHS_LANE_SLIGHT_RIGHT, 40 },
                               { CHS_LANE_RIGHT, 90 },         { CHS_LANE_SHARP_RIGHT, 135 }, { CHS_LANE_UTURN_RIGHT, 170 } };
void laneOf(const struct chs_lane &c, Lane &L) {
  L.status = c.take ? 1 : 0;
  L.hl = 1000;
  L.na = 0;
  for (u32 i = 0; i < 9; i++)
    if (c.take & kLaneBits[i].bit) {
      L.hl = kLaneBits[i].angle;
      break;
    }
  for (u32 i = 0; i < 9 && L.na < 4; i++)
    if (c.shapes & kLaneBits[i].bit)
      L.ang[L.na++] = kLaneBits[i].angle;
}

// the iAP2 type that draws what the neutral maneuver says, with the exit angle and the driving side to draw it with
bool neutral(const struct chs_guidance &g, u32 &t, int &angle, u32 &side) {
  angle = g.angle;
  side = g.side;
  bool left = g.direction == CHS_DIR_LEFT, right = g.direction == CHS_DIR_RIGHT;
  switch (g.maneuver) {
    case CHS_MAN_DEPART:
      t = 11;
      return true;
    case CHS_MAN_CONTINUE:
      t = 3;
      return true;
    case CHS_MAN_NAME_CHANGE:
      t = 5;
      return true;
    case CHS_MAN_TURN:
      if (!left && !right)
        t = 3;  // the angle alone decides
      else if (g.sharpness == CHS_SHARP_SLIGHT)
        t = left ? 49 : 50;
      else if (g.sharpness == CHS_SHARP_SHARP)
        t = left ? 47 : 48;
      else
        t = left ? 1 : 2;
      return true;
    case CHS_MAN_UTURN:
      t = 4;
      if (left || right)
        side = right ? 1 : 0;  // the U-turn's side follows the driving side: pretend the one that gives this side
      return true;
    case CHS_MAN_KEEP:
    case CHS_MAN_FORK:
      t = left ? 13 : right ? 14 : 3;
      return true;
    case CHS_MAN_MERGE:
    case CHS_MAN_RAMP_ON:
      t = 9;
      return true;
    case CHS_MAN_RAMP_OFF:
      t = left ? 22 : right ? 23 : 8;
      return true;
    case CHS_MAN_ROUNDABOUT:
      if (g.exit_number >= 1 && g.exit_number <= 19) {
        t = 27 + g.exit_number;
        if (!angle) {  // a four-armed roundabout, right-hand traffic: first exit right, second straight on, third left, fourth back
          u32 q = (u32)(g.exit_number - 1) & 3;
          angle = q == 0 ? 90 : q == 1 ? 0 : q == 2 ? -90 : 180;
          if (g.side == 1)
            angle = -angle;  // left-hand traffic: the first exit is on the left (the picture mirrors itself)
        }
      } else
        t = 6;
      return true;
    case CHS_MAN_ROUNDABOUT_EXIT:
      t = 7;
      return true;
    case CHS_MAN_FERRY:
      t = 15;
      return true;
    case CHS_MAN_ARRIVE:
      t = left ? 24 : right ? 25 : 12;
      return true;
    default:
      return false;
  }
}


}  // namespace chsdg

using namespace chsdg;

// ---- the area -------------------------------------------------------------------------------------------------------------------------
// The room the arrow gets: info->arrow when the unit says where its own arrow sits, else the largest square in the picture, centred
// (the 6WA box is square; a drawing is never stretched out of its aspect unless the unit's own arrow box is).
static bool arrowBox(const struct chs_area_info *a, Map &m) {
  int W = a->width, H = a->height;
  if (a->arrow.w && a->arrow.h) {
    int x0 = a->arrow.x, y0 = a->arrow.y, x1 = x0 + a->arrow.w, y1 = y0 + a->arrow.h;
    x0 = x0 < 0 ? 0 : x0;
    y0 = y0 < 0 ? 0 : y0;
    x1 = x1 > W ? W : x1;
    y1 = y1 > H ? H : y1;
    if (x1 - x0 >= 2 && y1 - y0 >= 2) {
      m.bx = x0;
      m.by = y0;
      m.bw = x1 - x0;
      m.bh = y1 - y0;
      return true;
    }
  }
  int side = W < H ? W : H;
  if (side < 2)
    return false;
  m.bw = m.bh = side;
  m.bx = (W - side) >> 1;
  m.by = (H - side) >> 1;
  return true;
}

// the limits of the area as the output stage takes them
struct Limits {
  u32 M, maxPolys, flags;
  bool convex;
};
static Limits limitsOf(const struct chs_area_info *a, bool wantFilled) {
  Limits l;
  l.M = a->poly_points ? a->poly_points : kPolyPts;
  l.M = l.M < 3 ? 3 : l.M > kPolyPts ? kPolyPts : l.M;
  l.maxPolys = a->poly_count && a->poly_count < CHS_DRAW_POLYS ? a->poly_count : CHS_DRAW_POLYS;
  // an unknown (0) set of flags is the cautious one: convex pieces only; the shape the area cannot fill or outline is the other one
  l.convex = !(a->poly_flags & CHS_POLY_CONCAVE);
  bool fill = wantFilled;
  if (a->poly_flags & (CHS_POLY_FILLED | CHS_POLY_OUTLINE)) {
    if (fill && !(a->poly_flags & CHS_POLY_FILLED))
      fill = false;
    if (!fill && !(a->poly_flags & CHS_POLY_OUTLINE))
      fill = true;
  }
  l.flags = fill ? CHS_DRAW_FILLED : 0;
  return l;
}

// the text line `role` of the drawing, when the area has it
static void putText(struct chs_drawing *d, const struct chs_area_info *a, unsigned role, const char *s) {
  if (!(a->text_roles & (1u << role)) || d->n_text >= CHS_DRAW_TEXTS)
    return;
  struct chs_draw_text &t = d->text[d->n_text++];
  unsigned n = 0;
  t.role = (uint8_t)role;
  t.colour = 0;
  t.reserved[0] = t.reserved[1] = 0;
  t.text[0] = 0;
  chsd_put_s(t.text, sizeof t.text, &n, s);
}

extern "C" int chsd_guidance(const struct chs_guidance *g, const struct chs_area_info *info, const struct chsd_opts *o,
                             struct chs_drawing *out) {
  if (!g || !info || !o || !out)
    return CHS_E_ARG;
  out->n_poly = 0;
  out->n_pt = 0;
  out->n_text = 0;
  out->bar = CHS_DRAW_NO_BAR;
  out->urgent = g->urgent;
  out->reserved = 0;
  if (!(info->installed & CHS_KIND_DRAWING))
    return CHS_E_UNSUPPORTED;
  Map map;
  if (!arrowBox(info, map))
    return CHS_E_ARG;
  Limits lim = limitsOf(info, o->filled != 0);

  // ---- the arrow: the shape, its effects, the lanes
  u32 t, side;
  int angle;
  bool shaped = false;
  if (g->source == CHS_NAVSRC_IAP2 && g->raw_type <= 53) {
    t = g->raw_type;
    angle = g->angle;
    side = g->side;
    shaped = true;
  } else
    shaped = neutral(*g, t, angle, side);
  if (shaped) {
    int ang[8];
    u32 nang = g->n_angles > 8 ? 8 : g->n_angles;
    for (u32 i = 0; i < nang; i++)
      ang[i] = g->angles[i];

    Shape &s = g_work.s;
    shapeOf(s, t, angle, side, ang, nang);
    if (o->blink)
      allTone(s, 0, 2);  // the bright phase of a blink: the whole maneuver in the effect tone
    else
      applyFill(s, (u32)(((u32)o->progress * 8 + 127) / 255));
    u32 nl = g->n_lanes > 8 ? 8 : g->n_lanes;
    if (o->lanes && nl && map.bw >= kLaneMinBox && map.bh >= kLaneMinBox) {
      Lane lanes[8];
      for (u32 i = 0; i < nl; i++)
        laneOf(g->lanes[i], lanes[i]);
      addLanes(s, lanes, nl, g->side == 1);
    }

    Sink k;
    k.d = out;
    k.maxPolys = lim.maxPolys;
    k.flags = lim.flags;
    k.full = false;
    u32 M = lim.M;
    bool identity = map.bx == 70 && map.by == 20 && map.bw == 100 && map.bh == 100;
    if (lim.convex) {
      for (u32 i = 0; i < s.n && !k.full; i++) {
        Pt q[kPiecePts];
        u32 n = s.k[i];
        for (u32 j = 0; j < n; j++)
          q[j] = s.p[i][j];
        mapPts(q, n, map);
        if (!identity)
          n = hull(q, n);  // the rounding can dent a piece or fold it flat; the 6WA box maps onto itself, nothing to round
        if (n >= 3)
          emitSplit(k, q, n, M < kPiecePts ? M : kPiecePts, s.t[i]);
      }
    } else {
      if (M < kPiecePts) {  // pieces with more points than a polygon may have: cut them first (rare: max_points below 10)
        splitPieces(s, g_work.cut, M);
        mergePieces(g_work.cut, g_work.m, M);
      } else
        mergePieces(s, g_work.m, M);
      for (u32 i = 0; i < g_work.m.n && !k.full; i++) {
        Poly &q = g_work.m.q[i];
        mapPts(q.p, q.n, map);
        u32 n = tidy(q.p, q.n);
        if (n >= 3)
          emit(k, q.p, n, q.t);
      }
    }
  }

  // ---- the words: road, distance, unit, whichever lines the area has. A line with nothing to say is sent empty: a drawing is the
  // whole picture, and "" blanks what the unit showed before.
  if (info->text_roles & (1u << CHS_TEXT_ROAD))
    putText(out, info, CHS_TEXT_ROAD, g->road[0] ? g->road : g->now_road);
  char num[24], unit[8];
  chsd_format_distance(g, num, sizeof num, unit, sizeof unit);
  bool hasDist = info->text_roles & (1u << CHS_TEXT_DISTANCE), hasUnit = info->text_roles & (1u << CHS_TEXT_UNIT);
  if (hasDist && hasUnit) {
    putText(out, info, CHS_TEXT_DISTANCE, num);
    putText(out, info, CHS_TEXT_UNIT, unit);
  } else if (hasDist) {  // one line for both: "350 m"
    char both[40];
    unsigned n = 0;
    both[0] = 0;
    chsd_put_s(both, sizeof both, &n, num);
    if (unit[0] && num[0])
      chsd_put_s(both, sizeof both, &n, " ");
    chsd_put_s(both, sizeof both, &n, unit);
    putText(out, info, CHS_TEXT_DISTANCE, both);
  }

  // ---- the bar: what is left of the step, 0..254 (full when the step begins, empty at the maneuver)
  if (o->bar && info->bar && g->step_m && g->distance_m != CHS_DIST_NONE) {  // no distance: no bar
    u32 left = g->distance_m < g->step_m ? g->distance_m : g->step_m;
    out->bar = (uint8_t)chsd_udiv(left * 254u, g->step_m);
  }
  return CHS_OK;
}
