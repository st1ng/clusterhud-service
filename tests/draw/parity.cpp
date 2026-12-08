// parity.cpp - chsd_guidance against nbtevo-carplay-advanced 1.5.2.
// Includes the ORIGINAL src/hudshapes.h by path (read-only) and compares its polygons, point for point, with ours for the 54 iAP2
// types, both driving sides, several angles, with and without lanes and fill effects, in the MINI box, the 6WA box and the 6WB plane,
// for whole polygons and for the convex pieces.
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <vector>

#ifndef ORIG_HDR
#error "ORIG_HDR must name hudshapes.h of nbtevo-carplay-advanced 1.5.2 (tests/draw/run.sh passes it from NBTEVO_SRC)"
#endif
#include ORIG_HDR

extern "C" {
#include "clusterhud_draw.h"
}

struct OP {
  int tone;
  std::vector<std::pair<int, int>> p;
};
typedef std::vector<OP> OList;

static const struct { uint16_t bit; int a; } kBits[9] = { { CHS_LANE_STRAIGHT, 0 },       { CHS_LANE_SLIGHT_LEFT, -40 },
                                                           { CHS_LANE_LEFT, -90 },         { CHS_LANE_SHARP_LEFT, -135 },
                                                           { CHS_LANE_UTURN_LEFT, -170 },  { CHS_LANE_SLIGHT_RIGHT, 40 },
                                                           { CHS_LANE_RIGHT, 90 },         { CHS_LANE_SHARP_RIGHT, 135 },
                                                           { CHS_LANE_UTURN_RIGHT, 170 } };

static hud::Lane origLane(const chs_lane &c) {
  hud::Lane L;
  memset(&L, 0, sizeof L);
  L.status = c.take ? 1 : 0;
  L.hl = 1000;
  for (int i = 0; i < 9; i++)
    if (c.take & kBits[i].bit) {
      L.hl = kBits[i].a;
      break;
    }
  for (int i = 0; i < 9 && L.na < 4; i++)
    if (c.shapes & kBits[i].bit)
      L.ang[L.na++] = kBits[i].a;
  return L;
}

// box: 0 the 6WA box (the original draws it as it is), 1 the MINI box (35,15)-(85,65), 2 the 6WB plane (66,18)-(166,143)
static OList original(unsigned t, int angle, unsigned side, const int *ang, unsigned nang, const chs_lane *lanes, unsigned nl, unsigned level,
                      bool blink, bool whole, int box) {
  hud::Shape s = hud::shapeOf(t, angle, side, 0, ang, nang);
  if (blink)
    hud::allTone(s, 0, 2);
  else
    hud::applyFill(s, level);
  if (nl) {
    hud::Lane L[8];
    for (unsigned i = 0; i < nl; i++)
      L[i] = origLane(lanes[i]);
    hud::addLanes(s, L, nl, side == 1);
  }
  OList out;
  static hud::Polys m;
  if (whole)
    hud::mergePieces(s, m);
  unsigned n = whole ? m.n : s.n;
  for (unsigned i = 0; i < n; i++) {
    hud::Pt q[hud::kPolyPts];
    unsigned k;
    int tone;
    if (whole) {
      k = m.q[i].n;
      tone = m.q[i].t;
      for (unsigned j = 0; j < k; j++)
        q[j] = m.q[i].p[j];
    } else {
      k = s.k[i];
      tone = s.t[i];
      for (unsigned j = 0; j < k; j++)
        q[j] = s.p[i][j];
    }
    if (box == 1)
      k = whole ? hud::toMiniPoly(q, k) : hud::toMini(q, k);
    else if (box == 2)
      k = whole ? hud::toWidePoly(q, k) : hud::toWide(q, k);
    if (k < 3)
      continue;
    OP o;
    o.tone = tone;
    for (unsigned j = 0; j < k; j++)
      o.p.push_back(std::make_pair((int)q[j].x, (int)q[j].y));
    out.push_back(o);
  }
  return out;
}

static OList ours(unsigned t, int angle, unsigned side, const int *ang, unsigned nang, const chs_lane *lanes, unsigned nl, unsigned progress,
                  bool blink, bool whole, int box) {
  static chs_drawing d;
  struct chs_guidance g;
  memset(&g, 0, sizeof g);
  g.state = CHS_NAV_ACTIVE;
  g.source = CHS_NAVSRC_IAP2;
  g.raw_type = (uint16_t)t;
  g.angle = (int16_t)angle;
  g.side = (uint8_t)side;
  g.n_angles = (uint8_t)nang;
  for (unsigned i = 0; i < nang; i++)
    g.angles[i] = (int16_t)ang[i];
  g.n_lanes = (uint8_t)nl;
  for (unsigned i = 0; i < nl; i++)
    g.lanes[i] = lanes[i];
  // the area of a unit that takes drawings: the arrow box of the case, the polygon limits of the way it is cut
  struct chs_area_info info;
  memset(&info, 0, sizeof info);
  info.installed = info.allowed = info.available = CHS_KIND_DRAWING;
  info.width = 240;
  info.height = 160;
  info.arrow = box == 0 ? chs_box{ 70, 20, 100, 100 } : box == 1 ? chs_box{ 35, 15, 50, 50 } : chs_box{ 66, 18, 100, 125 };
  info.poly_points = whole ? 96 : 10;
  info.poly_count = CHS_DRAW_POLYS;
  info.poly_flags = (uint8_t)(CHS_POLY_FILLED | (whole ? CHS_POLY_CONCAVE : 0));
  chsd_opts o;
  memset(&o, 0, sizeof o);
  o.filled = 1;
  o.lanes = nl ? 1 : 0;
  o.progress = (uint8_t)progress;
  o.blink = blink;
  OList out;
  int r = chsd_guidance(&g, &info, &o, &d);
  if (r != CHS_OK)
    return out;
  for (unsigned i = 0; i < d.n_poly; i++) {
    OP p;
    p.tone = d.poly[i].tone;
    for (unsigned j = 0; j < d.poly[i].n; j++)
      p.p.push_back(std::make_pair((int)d.pt[d.poly[i].first + j].x, (int)d.pt[d.poly[i].first + j].y));
    out.push_back(p);
  }
  return out;
}

static int g_fail, g_cases, g_trunc;

static void compare(const char *what, const OList &a, const OList &b) {
  g_cases++;
  size_t n = a.size() < CHS_DRAW_POLYS ? a.size() : CHS_DRAW_POLYS;  // our output is cut at 64 polygons: the prefix must agree
  if (a.size() > CHS_DRAW_POLYS)
    g_trunc++;
  bool ok = b.size() == n;
  for (size_t i = 0; ok && i < n; i++)
    ok = a[i].tone == b[i].tone && a[i].p == b[i].p;
  if (!ok) {
    g_fail++;
    if (g_fail <= 10)
      printf("MISMATCH %s: original %zu polygons, ours %zu\n", what, a.size(), b.size());
  }
}

int main() {
  const int angles[] = { 0, 20, 45, 90, -90, 130, -130, 170, 180, -180 };
  const int roads[3] = { -90, 0, 90 };
  chs_lane lanes[5];
  memset(lanes, 0, sizeof lanes);
  lanes[0].shapes = CHS_LANE_LEFT;
  lanes[1].shapes = CHS_LANE_STRAIGHT | CHS_LANE_LEFT;
  lanes[1].take = CHS_LANE_LEFT;
  lanes[2].shapes = CHS_LANE_STRAIGHT;
  lanes[2].take = CHS_LANE_STRAIGHT;
  lanes[3].shapes = CHS_LANE_STRAIGHT | CHS_LANE_SLIGHT_RIGHT;
  lanes[3].take = CHS_LANE_STRAIGHT;
  lanes[4].shapes = CHS_LANE_UTURN_LEFT | CHS_LANE_RIGHT;
  static const char *const boxName[3] = { "6WA", "MINI", "6WB" };
  int perBox[3] = { 0, 0, 0 }, failBox[3] = { 0, 0, 0 };
  for (int box = 0; box < 3; box++)
    for (int whole = 1; whole >= 0; whole--)
      for (unsigned t = 0; t < 54; t++)
        for (unsigned side = 0; side < 2; side++)
          for (unsigned ai = 0; ai < sizeof angles / sizeof *angles; ai++) {
            int angle = angles[ai];
            for (int var = 0; var < 6; var++) {
              unsigned nl = var == 1 ? 3 : var == 2 ? 5 : 0;
              unsigned progress = var == 3 ? 100 : var == 4 ? 200 : 0;
              bool blink = var == 5;
              bool rb = t == 6 || t == 7 || (t >= 28 && t <= 46);
              const int *ang = rb && ai % 3 == 0 ? roads : 0;
              unsigned nang = ang ? 3 : 0;
              unsigned level = (progress * 8 + 127) / 255;
              OList a = original(t, angle, side, ang, nang, lanes, nl, level, blink, whole != 0, box);
              OList b = ours(t, angle, side, ang, nang, lanes, nl, progress, blink, whole != 0, box);
              char w[128];
              snprintf(w, sizeof w, "box %s %s type %u side %u angle %d var %d", boxName[box], whole ? "whole" : "convex", t, side, angle, var);
              int before = g_fail;
              compare(w, a, b);
              perBox[box]++;
              failBox[box] += g_fail - before;
            }
          }
  for (int b = 0; b < 3; b++)
    printf("parity box %s: %d cases, %d differ\n", boxName[b], perBox[b], failBox[b]);
  printf("parity: %d cases, %d differ (%d originals longer than %d polygons, compared on the prefix)\n", g_cases, g_fail, g_trunc,
         CHS_DRAW_POLYS);
  return g_fail ? 1 : 0;
}
