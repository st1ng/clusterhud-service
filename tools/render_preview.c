/* render_preview.c - looks at what the drawing helper makes: writes an SVG of a chsd_guidance picture or of a chsd_widgets layout for an
 * area you describe, and with --fit also the same drawing after the service's chs_fit_drawing (what the unit finally gets).
 *
 * Host tool. It needs the helper (src/draw) and for --fit the service's fitting (src/render/fit.c), which `make` does not link into the
 * tools, so in a plain `make` this file is only a stub that says how to build it; tests/draw/run.sh builds the real thing and writes
 * sample pictures. By hand:
 *
 *   I="-Iinclude -Isrc/proto -Isrc/backend -Isrc/render -Isrc/draw"
 *   cc -std=gnu99 -DCHS_HOST -DCHS_PREVIEW_FULL $I -c tools/render_preview.c -o /tmp/rp.o
 *   cc -std=gnu99 -DCHS_HOST $I -c src/draw/distance.c -o /tmp/rp_d.o
 *   cc -std=gnu99 -DCHS_HOST $I -c src/draw/widgets.c -o /tmp/rp_w.o
 *   cc -std=gnu99 -DCHS_HOST $I -c src/render/fit.c -o /tmp/rp_f.o
 *   c++ -std=gnu++11 -fno-exceptions -fno-rtti -DCHS_HOST $I -c src/draw/guidance.cpp -o /tmp/rp_g.o
 *   c++ -o render_preview /tmp/rp.o /tmp/rp_d.o /tmp/rp_w.o /tmp/rp_f.o /tmp/rp_g.o
 *
 * The area (what chs_area_info says), for both modes:
 *   --area W,H            the picture a drawing may use (default 120,72: the MINI cluster's)
 *   --arrow X,Y,W,H|none  where the unit's own arrow sits (default 35,15,50,50; none: the largest centred square); 70,20,100,100 is the
 *                         6WA's, 66,18,100,125 the 6WB's (area 240,160)
 *   --poly-points N       points in one polygon (0 = not limited)      --poly-count N  polygons in one picture (0 = the struct's 64)
 *   --concave | --convex  the unit takes concave polygons (default) or only convex ones
 *   --fill-only | --outline-only | --fill-outline   what the unit can draw (default: fills; --outline-only: outlines)
 *   --roles LIST          text lines the area has, from road,distance,unit,line1,line2,line3 (default road,distance,unit; widgets: line1,line2,line3)
 *   --bar                 the area has a distance bar and the helper is asked for it
 *   --fit                 also show the drawing after chs_fit_drawing for this area (the unit's point and polygon limits, convex-only, with
 *                         --straight the first-point rule, with --box-at X,Y the area's corner in the unit's coordinates)
 *   --family NAME         start from the GUIDANCE area a family's profile describes (chs_profile_area_info: picture, arrow box, limits,
 *                         text roles, palette and tones; the options above still change it) and colour the polygons with the unit's
 *                         palette: each tone in the colour of its palette index, a named colour index in its own (transparent entries
 *                         of the table are not drawn)
 *   --display hud|cluster the family's display (default: the first that takes drawings)      --night  the night palette and tones
 *
 *   render_preview guidance [options] [-o file.svg]
 *     --iap2 N          iAP2 maneuver type 0..53 (CarPlay), drawn exactly as nbtevo-carplay-advanced does
 *     --man NAME        neutral maneuver: depart continue turn uturn keep merge rampon rampoff fork roundabout roundaboutexit ferry arrive namechange
 *     --dir left|right  --sharp slight|sharp  --exit N  --angle DEG (right positive)  --side 0|1 (1 left-hand traffic)
 *     --roads A,B,C     the junction's other roads, degrees
 *     --lanes SPEC      lanes left to right, separated by ',': shapes joined by '+', then '/' and the shape to take:
 *                       "left,straight+right/straight" (straight slightleft left sharpleft uturnleft slightright right sharpright uturnright)
 *     --progress 0..255  --blink  --distance M  --step M  --road TEXT
 *   render_preview widgets [options] [-o file.svg]
 *     --w STYLE:LABEL:VALUE:UNIT[:MIN:MAX[:DECIMALS]]   style number bar arc text series (repeatable; for text VALUE is the text;
 *                       series draws a sample curve)
 */
#include <stdio.h>

#ifndef CHS_PREVIEW_FULL
int main(void)
{
  fputs("render_preview needs the drawing helper: build it as the comment at the top of tools/render_preview.c says\n"
        "(tests/draw/run.sh does it and writes sample pictures)\n",
        stderr);
  return 2;
}
#else

#include <stdlib.h>
#include <string.h>

#include "clusterhud_draw.h"
#include "render.h"

/* the family profiles and their shared area description, compiled in (as tools/most_clear.c does) */
#include "../src/profile/profiles.c"
#include "../src/profile/profile_area.c"
#include "../src/profile/generic.c"
#include "../src/profile/mini_f5x_hud.c"
#include "../src/profile/mini_digital.c"
#include "../src/profile/bmw_6wa.c"
#include "../src/profile/bmw_6wb.c"
#include "../src/profile/bmw_l6bo.c"
#include "../src/profile/g30_high.c"
#include "../src/profile/g30_mid.c"
#include "../src/profile/rr_bo.c"
#include "../src/profile/supra_mid.c"

static const char *kManNames[] = { "none", "depart", "continue", "turn", "uturn", "keep", "merge", "rampon", "rampoff", "fork",
                                   "roundabout", "roundaboutexit", "ferry", "arrive", "namechange" };
static const char *kLaneNames[9] = { "straight", "slightleft", "left", "sharpleft", "uturnleft", "slightright", "right", "sharpright", "uturnright" };
static const unsigned kLaneBits[9] = { CHS_LANE_STRAIGHT,     CHS_LANE_SLIGHT_LEFT, CHS_LANE_LEFT,        CHS_LANE_SHARP_LEFT, CHS_LANE_UTURN_LEFT,
                                       CHS_LANE_SLIGHT_RIGHT, CHS_LANE_RIGHT,       CHS_LANE_SHARP_RIGHT, CHS_LANE_UTURN_RIGHT };
static const char *kRoleNames[6] = { "road", "distance", "unit", "line1", "line2", "line3" };

static struct chs_drawing D, F;

static unsigned lane_bit(const char *s, size_t n)
{
  unsigned i;
  for (i = 0; i < 9; i++)
    if (strlen(kLaneNames[i]) == n && !strncmp(kLaneNames[i], s, n))
      return kLaneBits[i];
  fprintf(stderr, "unknown lane shape '%.*s'\n", (int)n, s);
  exit(2);
}

static void parse_lanes(const char *spec, struct chs_guidance *g)
{
  const char *p = spec;
  while (*p && g->n_lanes < 8) {
    struct chs_lane *l = &g->lanes[g->n_lanes++];
    const char *end = p, *slash = 0, *q;
    while (*end && *end != ',') {
      if (*end == '/')
        slash = end;
      end++;
    }
    q = p;
    while (q < (slash ? slash : end)) { /* the shapes, joined by '+' */
      const char *e = q;
      while (e < (slash ? slash : end) && *e != '+')
        e++;
      if (e > q)
        l->shapes = (uint16_t)(l->shapes | lane_bit(q, (size_t)(e - q)));
      q = e < (slash ? slash : end) ? e + 1 : e;
    }
    if (slash && end > slash + 1) { /* the one to take */
      l->take = (uint16_t)lane_bit(slash + 1, (size_t)(end - slash - 1));
      l->shapes |= l->take;
    }
    p = *end ? end + 1 : end;
  }
}

static int parse_box(const char *s, struct chs_box *b)
{
  int x, y, w, h;
  if (sscanf(s, "%d,%d,%d,%d", &x, &y, &w, &h) != 4)
    return 0;
  b->x = (int16_t)x;
  b->y = (int16_t)y;
  b->w = (uint16_t)w;
  b->h = (uint16_t)h;
  return 1;
}

static unsigned parse_roles(const char *s)
{
  unsigned bits = 0, i;
  const char *p = s;
  while (*p) {
    const char *e = p;
    int found = 0;
    while (*e && *e != ',')
      e++;
    for (i = 0; i < 6; i++)
      if (strlen(kRoleNames[i]) == (size_t)(e - p) && !strncmp(kRoleNames[i], p, (size_t)(e - p))) {
        bits |= 1u << i;
        found = 1;
      }
    if (!found && e > p) {
      fprintf(stderr, "unknown text role '%.*s'\n", (int)(e - p), p);
      exit(2);
    }
    p = *e ? e + 1 : e;
  }
  return bits;
}

static const char *kToneColour[3] = { "#f2f2f2", "#7d7d7d", "#ff8a00" };
static int g_night; /* --night: the palette's night column and the night tones */

/* a polygon's colour: from the unit's palette when the area info has one (--family), else a fixed colour per tone. NULL: the
 * entry is CHS_COLOUR_TRANSPARENT, the unit draws nothing. An entry never measured (CHS_COLOUR_UNKNOWN) is drawn loud magenta. */
static const char *poly_colour(const struct chs_draw_poly *q, const struct chs_area_info *a, char *buf)
{
  unsigned idx;
  if (!a->colours) return kToneColour[q->tone > 2 ? 2 : q->tone];
  idx = q->colour ? (unsigned)(q->colour - 1) : (g_night ? a->tone_night : a->tone_day)[q->tone > 2 ? 2 : q->tone];
  if (idx >= a->colours) return "#ff00ff"; /* an index the table does not have: loud */
  {
    uint32_t e = (g_night ? a->palette_night : a->palette_day)[idx];
    if (e & CHS_COLOUR_TRANSPARENT) return NULL;
    if (e & CHS_COLOUR_UNKNOWN) return "#ff00ff";
    snprintf(buf, 8, "#%06X", (unsigned)(e & 0xFFFFFFu));
  }
  return buf;
}

/* one panel: the area's frame, the arrow box when given, the polygons; at (ox, oy) in the SVG, scaled by sc */
static void panel(FILE *f, const struct chs_drawing *d, const struct chs_area_info *a, double sc, int ox, int oy, const char *title)
{
  unsigned i, j;
  fprintf(f, "<text x=\"%d\" y=\"%d\" fill=\"#aaa\" font-size=\"13\">%s</text>\n", ox, oy - 6, title);
  fprintf(f, "<rect x=\"%d\" y=\"%d\" width=\"%.1f\" height=\"%.1f\" fill=\"#000\" stroke=\"#555\" stroke-dasharray=\"4 3\"/>\n", ox, oy, a->width * sc,
          a->height * sc);
  if (a->arrow.w)
    fprintf(f, "<rect x=\"%.1f\" y=\"%.1f\" width=\"%.1f\" height=\"%.1f\" fill=\"none\" stroke=\"#335\" stroke-dasharray=\"1 3\"/>\n", ox + a->arrow.x * sc,
            oy + a->arrow.y * sc, a->arrow.w * sc, a->arrow.h * sc);
  for (i = 0; i < d->n_poly; i++) {
    const struct chs_draw_poly *q = &d->poly[i];
    char cb[8];
    const char *c = poly_colour(q, a, cb);
    if (!c) continue; /* transparent entry: not drawn */
    fprintf(f, "<polygon points=\"");
    for (j = 0; j < q->n; j++) {
      const struct chs_pt *p = &d->pt[q->first + j];
      fprintf(f, "%s%.2f,%.2f", j ? " " : "", ox + p->x * sc, oy + p->y * sc);
    }
    if (q->flags & CHS_DRAW_FILLED)
      fprintf(f, "\" fill=\"%s\" stroke=\"%s\" stroke-width=\"0.4\"/>\n", c, c);
    else
      fprintf(f, "\" fill=\"none\" stroke=\"%s\" stroke-width=\"1.5\"/>\n", c);
  }
}

static void texts(FILE *f, const struct chs_drawing *d, int x, int y)
{
  unsigned k;
  for (k = 0; k < d->n_text; k++)
    fprintf(f, "<text x=\"%d\" y=\"%d\" fill=\"#eee\" font-size=\"16\">%s: %s</text>\n", x, y + (int)k * 24, kRoleNames[d->text[k].role < 6 ? d->text[k].role : 0],
            d->text[k].text);
  if (d->bar != CHS_DRAW_NO_BAR)
    fprintf(f, "<text x=\"%d\" y=\"%d\" fill=\"#eee\" font-size=\"16\">bar: %u / 254</text>\n", x, y + (int)d->n_text * 24, d->bar);
}

int main(int argc, char **argv)
{
  struct chs_guidance g;
  struct chsd_opts o;
  struct chsd_widget w[8];
  struct chs_area_info a;
  struct chs_fit fit;
  unsigned nw = 0, roles_set = 0, polyflags = CHS_POLY_FILLED | CHS_POLY_CONCAVE;
  int i, mode, iap2 = -1, do_fit = 0, straight = 0, fox = 0, foy = 0;
  const char *outname = 0;
  FILE *f;
  memset(&g, 0, sizeof g);
  memset(&o, 0, sizeof o);
  memset(w, 0, sizeof w);
  memset(&a, 0, sizeof a);
  g.state = CHS_NAV_ACTIVE;
  g.raw_type = 0xFFFF;
  g.distance_m = 350;
  strcpy(g.road, "Hauptstrasse");
  a.installed = a.allowed = a.available = CHS_KIND_DRAWING;
  a.width = 120;
  a.height = 72;
  a.arrow.x = 35;
  a.arrow.y = 15;
  a.arrow.w = 50;
  a.arrow.h = 50;
  a.poly_points = 96;
  a.poly_count = 64;
  o.filled = 1;
  if (argc < 2 || (strcmp(argv[1], "guidance") && strcmp(argv[1], "widgets"))) {
    fputs("usage: render_preview guidance|widgets [options] [-o file.svg]   (see the top of tools/render_preview.c)\n", stderr);
    return 2;
  }
  mode = !strcmp(argv[1], "widgets");
  { /* --family first: the other options change what the profile says */
    const char *fam = 0, *disp = 0;
    for (i = 2; i < argc; i++) {
      if (!strcmp(argv[i], "--family") && i + 1 < argc) fam = argv[++i];
      else if (!strcmp(argv[i], "--display") && i + 1 < argc) disp = argv[++i];
      else if (!strcmp(argv[i], "--night")) g_night = 1;
    }
    if (fam) {
      const struct chs_profile *p = chs_profile_find(fam);
      int d = disp ? !strcmp(disp, "hud") : -1;
      if (!p) {
        fprintf(stderr, "unknown family '%s'\n", fam);
        return 2;
      }
      if (d < 0) d = (p->display[0].area[CHS_AREA_GUIDANCE].kinds & CHS_KIND_DRAWING) ? 0 : 1;
      chs_profile_area_info(p, (uint8_t)d, CHS_AREA_GUIDANCE, &a);
      if (!a.poly_count) {
        fprintf(stderr, "%s: the %s's GUIDANCE area takes no drawing\n", fam, d ? "HUD" : "cluster");
        return 2;
      }
      a.allowed = a.available = a.installed;
      polyflags = a.poly_flags;
      o.filled = (a.poly_flags & CHS_POLY_FILLED) != 0;
      roles_set = 1;
    }
  }
  for (i = 2; i < argc; i++) {
    const char *arg = argv[i], *v = i + 1 < argc ? argv[i + 1] : "";
#define OPT(name) (!strcmp(arg, name))
    if (OPT("-o")) {
      outname = v;
      i++;
    } else if (OPT("--family") || OPT("--display")) {
      i++; /* read above */
    } else if (OPT("--night")) {
    } else if (OPT("--iap2")) {
      iap2 = atoi(v);
      i++;
    } else if (OPT("--man")) {
      unsigned m;
      for (m = 0; m < sizeof kManNames / sizeof *kManNames && strcmp(kManNames[m], v); m++)
        ;
      if (m == sizeof kManNames / sizeof *kManNames) {
        fprintf(stderr, "unknown maneuver '%s'\n", v);
        return 2;
      }
      g.maneuver = (uint16_t)m;
      i++;
    } else if (OPT("--dir")) {
      g.direction = (uint8_t)(!strcmp(v, "left") ? CHS_DIR_LEFT : CHS_DIR_RIGHT);
      i++;
    } else if (OPT("--sharp")) {
      g.sharpness = (uint8_t)(!strcmp(v, "slight") ? CHS_SHARP_SLIGHT : CHS_SHARP_SHARP);
      i++;
    } else if (OPT("--exit")) {
      g.exit_number = (uint8_t)atoi(v);
      i++;
    } else if (OPT("--angle")) {
      g.angle = (int16_t)atoi(v);
      i++;
    } else if (OPT("--side")) {
      g.side = (uint8_t)atoi(v);
      i++;
    } else if (OPT("--distance")) {
      g.distance_m = (uint32_t)atoi(v);
      i++;
    } else if (OPT("--step")) {
      g.step_m = (uint32_t)atoi(v);
      i++;
    } else if (OPT("--road")) {
      snprintf(g.road, sizeof g.road, "%s", v);
      i++;
    } else if (OPT("--roads")) {
      const char *p = v;
      while (*p && g.n_angles < 8) {
        g.angles[g.n_angles++] = (int16_t)atoi(p);
        while (*p && *p != ',')
          p++;
        if (*p == ',')
          p++;
      }
      i++;
    } else if (OPT("--lanes")) {
      parse_lanes(v, &g);
      o.lanes = 1;
      i++;
    } else if (OPT("--area")) {
      int W, H;
      if (sscanf(v, "%d,%d", &W, &H) != 2 || W < 2 || H < 2) {
        fputs("--area W,H\n", stderr);
        return 2;
      }
      a.width = (uint16_t)W;
      a.height = (uint16_t)H;
      i++;
    } else if (OPT("--arrow")) {
      if (!strcmp(v, "none"))
        memset(&a.arrow, 0, sizeof a.arrow);
      else if (!parse_box(v, &a.arrow)) {
        fputs("--arrow X,Y,W,H or none\n", stderr);
        return 2;
      }
      i++;
    } else if (OPT("--poly-points")) {
      a.poly_points = (uint16_t)atoi(v);
      i++;
    } else if (OPT("--poly-count")) {
      a.poly_count = (uint16_t)atoi(v);
      i++;
    } else if (OPT("--concave"))
      polyflags |= CHS_POLY_CONCAVE;
    else if (OPT("--convex"))
      polyflags &= ~CHS_POLY_CONCAVE;
    else if (OPT("--fill-only") || OPT("--outline-only") || OPT("--fill-outline")) {
      polyflags &= ~(unsigned)(CHS_POLY_FILLED | CHS_POLY_OUTLINE);
      polyflags |= OPT("--fill-only") ? CHS_POLY_FILLED : OPT("--outline-only") ? CHS_POLY_OUTLINE : CHS_POLY_FILLED | CHS_POLY_OUTLINE;
      o.filled = !OPT("--outline-only");
    } else if (OPT("--roles")) {
      a.text_roles = (uint8_t)parse_roles(v);
      roles_set = 1;
      i++;
    } else if (OPT("--bar")) {
      a.bar = 1;
      o.bar = 1;
    } else if (OPT("--fit"))
      do_fit = 1;
    else if (OPT("--straight"))
      straight = 1;
    else if (OPT("--box-at")) {
      if (sscanf(v, "%d,%d", &fox, &foy) != 2) {
        fputs("--box-at X,Y\n", stderr);
        return 2;
      }
      i++;
    } else if (OPT("--progress")) {
      o.progress = (uint8_t)atoi(v);
      i++;
    } else if (OPT("--blink"))
      o.blink = 1;
    else if (OPT("--w") && nw < 8) {
      char buf[160], *f_[8];
      unsigned k = 0, s;
      static const char *const styles[] = { "number", "bar", "arc", "text", "series" };
      struct chsd_widget *x = &w[nw++];
      snprintf(buf, sizeof buf, "%s", v);
      f_[k++] = buf;
      for (s = 0; buf[s] && k < 8; s++)
        if (buf[s] == ':') {
          buf[s] = 0;
          f_[k++] = buf + s + 1;
        }
      for (s = 0; s < 5 && strcmp(styles[s], f_[0]); s++)
        ;
      if (s == 5) {
        fprintf(stderr, "unknown style '%s'\n", f_[0]);
        return 2;
      }
      x->style = (uint8_t)s;
      x->max = 100;
      if (k > 1)
        snprintf(x->label, sizeof x->label, "%s", f_[1]);
      if (k > 2) {
        if (s == CHSD_STYLE_TEXT)
          snprintf(x->text, sizeof x->text, "%s", f_[2]);
        else
          x->value = atoi(f_[2]);
      }
      if (k > 3)
        snprintf(x->unit, sizeof x->unit, "%s", f_[3]);
      if (k > 4)
        x->min = atoi(f_[4]);
      if (k > 5)
        x->max = atoi(f_[5]);
      if (k > 6)
        x->decimals = (uint8_t)atoi(f_[6]);
      if (s == CHSD_STYLE_SERIES) {
        unsigned q;
        x->n_series = 32;
        for (q = 0; q < 32; q++) /* a sample: a ramp with a wobble */
          x->series[q] = (int16_t)(x->min + (x->max - x->min) * (int)q / 40 + (int)((q * 37) % 11) * (x->max - x->min) / 60);
      }
      i++;
    } else {
      fprintf(stderr, "unknown option %s\n", arg);
      return 2;
    }
  }
  if (!roles_set)
    a.text_roles = mode ? (uint8_t)((1u << CHS_TEXT_LINE1) | (1u << CHS_TEXT_LINE2) | (1u << CHS_TEXT_LINE3))
                        : (uint8_t)((1u << CHS_TEXT_ROAD) | (1u << CHS_TEXT_DISTANCE) | (1u << CHS_TEXT_UNIT));
  if (mode)
    memset(&a.arrow, 0, sizeof a.arrow); /* gauges use the whole picture */
  a.poly_flags = (uint8_t)polyflags;
  a.text_slots = 3;
  {
    int r, shown = 0;
    double sc = 360.0 / (a.width > a.height ? a.width : a.height);
    int pw = (int)(a.width * sc), ph = (int)(a.height * sc), W, H;
    if (!mode) {
      if (iap2 >= 0) {
        g.source = CHS_NAVSRC_IAP2;
        g.raw_type = (uint16_t)iap2;
      }
      r = chsd_guidance(&g, &a, &o, &D);
      if (r != CHS_OK) {
        fprintf(stderr, "chsd_guidance: %d\n", r);
        return 1;
      }
    } else {
      r = chsd_widgets(w, nw, &a, &D);
      if (r < 0) {
        fprintf(stderr, "chsd_widgets: %d\n", r);
        return 1;
      }
      shown = r;
    }
    f = outname ? fopen(outname, "w") : stdout;
    if (!f) {
      perror(outname);
      return 1;
    }
    W = 40 + pw * (do_fit ? 2 : 1) + (do_fit ? 30 : 0) + 280;
    H = 70 + ph + 60 + (int)(D.n_text + 1) * 24;
    fprintf(f, "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"%d\" height=\"%d\" viewBox=\"0 0 %d %d\" font-family=\"Helvetica, Arial, sans-serif\">\n", W, H, W,
            H);
    fprintf(f, "<rect width=\"%d\" height=\"%d\" fill=\"#222\"/>\n", W, H);
    panel(f, &D, &a, sc, 20, 36, "the app's drawing");
    if (do_fit) {
      struct chs_limit lim;
      int c, n;
      char title[128];
      memset(&fit, 0, sizeof fit);
      fit.box.x = (int16_t)fox;
      fit.box.y = (int16_t)foy;
      fit.box.w = a.width;
      fit.box.h = a.height;
      fit.max_points = a.poly_points;
      fit.max_polys = a.poly_count;
      fit.convex_only = !(a.poly_flags & CHS_POLY_CONCAVE);
      fit.straight_first = (uint8_t)straight;
      fit.outline_only = !(a.poly_flags & CHS_POLY_FILLED);
      c = chs_fit_check(&D, &fit, &lim);
      n = chs_fit_drawing(&D, &fit, &F);
      if (n < 0) {
        snprintf(title, sizeof title, "refused: %d (limit %u: %d, asked %d)", c, lim.what, (int)lim.limit, (int)lim.asked);
        memset(&F, 0, sizeof F);
      } else {
        unsigned k;
        snprintf(title, sizeof title, "after the service's fit: %d polygons, %u points", n, F.n_pt);
        for (k = 0; k < F.n_pt; k++) { /* the unit's coordinates, drawn back at the area's corner */
          F.pt[k].x = (int16_t)(F.pt[k].x - fox);
          F.pt[k].y = (int16_t)(F.pt[k].y - foy);
        }
      }
      panel(f, &F, &a, sc, 50 + pw, 36, title);
    }
    texts(f, &D, 40 + pw * (do_fit ? 2 : 1) + (do_fit ? 30 : 0), 56);
    fprintf(f, "</svg>\n");
    if (!mode)
      fprintf(stderr, "%u polygons, %u points, %u text lines\n", D.n_poly, D.n_pt, D.n_text);
    else
      fprintf(stderr, "%u polygons, %d of %u widgets shown\n", D.n_poly, shown, nw);
  }
  if (outname)
    fclose(f);
  return 0;
}

#endif
