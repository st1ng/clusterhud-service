/* demo_nav - plays a scripted route through libclusterhud.
 *
 * Claims GUIDANCE on both displays and sends maneuvers with the distance
 * counting down, then the next maneuver. What it sends follows what the unit
 * takes (docs/INTEGRATION.md): the guidance data always (it ranks the app, and a
 * unit that draws its own guidance shows it), and, where the display takes
 * drawings, a drawing laid out by the helper library (chsd_guidance). Prints one
 * line per event, so a test (or a person) sees what the service decided:
 *   EV OWNED d=1 a=0 detail=32 app=
 * Options: --app NAME (demo-nav)  --loops N (1, 0 = until signalled)
 *          --step-ms N (500)      --urgent-near (HIGH inside 150 m)
 * Stops on SIGINT/SIGTERM after releasing everything.
 */
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "clusterhud.h"
#include "clusterhud_draw.h"

static volatile sig_atomic_t g_stop;
static void on_sig(int s) { (void)s; g_stop = 1; }

static const char *ev_name(int t) {
  switch (t) {
    case CHS_EV_OWNED: return "OWNED";
    case CHS_EV_PREEMPTED: return "PREEMPTED";
    case CHS_EV_RESUMED: return "RESUMED";
    case CHS_EV_FACTORY: return "FACTORY";
    case CHS_EV_CAPS_CHANGED: return "CAPS_CHANGED";
    case CHS_EV_RESTARTED: return "RESTARTED";
    case CHS_EV_REFUSED: return "REFUSED";
    default: return "?";
  }
}

static long now_ms(void) {
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return (long)ts.tv_sec * 1000L + ts.tv_nsec / 1000000L;
}

/* Drains events; returns when none is waiting. */
static void pump(chs_t *c) {
  struct chs_event ev;
  int r;
  while ((r = chs_poll(c, &ev)) > 0) {
    printf("EV %s d=%u a=%u detail=%u app=%s\n", ev_name(ev.type), ev.display, ev.area, ev.detail, ev.app);
    fflush(stdout);
  }
}

struct step { uint16_t man; uint8_t dir, sharp, junction, exit_no; uint16_t start_m; const char *road; };

static const struct step ROUTE[] = {
  { CHS_MAN_TURN, CHS_DIR_RIGHT, CHS_SHARP_NORMAL, 0, 0, 500, "Main St" },
  { CHS_MAN_TURN, CHS_DIR_LEFT, CHS_SHARP_NORMAL, 0, 0, 400, "Oak Avenue" },
  { CHS_MAN_ROUNDABOUT, CHS_DIR_RIGHT, CHS_SHARP_NORMAL, 1, 2, 300, "Ring Road" },
  { CHS_MAN_KEEP, CHS_DIR_LEFT, CHS_SHARP_SLIGHT, 0, 0, 300, "Highway 7" },
  { CHS_MAN_ARRIVE, CHS_DIR_NONE, CHS_SHARP_NORMAL, 0, 0, 200, "Destination" },
};
#define NSTEPS ((int)(sizeof ROUTE / sizeof ROUTE[0]))

/* what each display takes, from the capabilities and the area's description */
struct disp { uint8_t kinds; uint8_t draws; struct chs_area_info info; };

static int wait_caps(chs_t *c, struct chs_caps *caps) {
  int rc = CHS_E_PENDING, tries;
  for (tries = 0; tries < 250 && rc == CHS_E_PENDING && !g_stop; tries++) {
    rc = chs_caps(c, caps);
    if (rc == CHS_E_PENDING) { pump(c); usleep(20000); }
  }
  return rc;
}

static void claim_all(chs_t *c, struct disp *dp) {
  struct chs_caps caps;
  int d, have_caps = wait_caps(c, &caps) == CHS_OK;
  for (d = 0; d < CHS_DISPLAYS; d++) {
    int rc = CHS_E_PENDING, tries;
    uint8_t kinds = CHS_KIND_GUIDANCE; /* without an answer the service says what it thinks of that */
    if (have_caps && (caps.display[d].area[CHS_AREA_GUIDANCE].installed & (CHS_KIND_GUIDANCE | CHS_KIND_DRAWING)))
      kinds = caps.display[d].area[CHS_AREA_GUIDANCE].installed & (CHS_KIND_GUIDANCE | CHS_KIND_DRAWING);
    dp[d].kinds = kinds;
    for (tries = 0; tries < 100 && rc == CHS_E_PENDING && !g_stop; tries++) {
      rc = chs_claim(c, (uint8_t)d, CHS_AREA_GUIDANCE, kinds, 0);
      if (rc == CHS_E_PENDING) { pump(c); usleep(20000); }
    }
    printf("CLAIM d=%d a=0 rc=%d\n", d, rc);
    fflush(stdout);
    if (rc == CHS_OK && (kinds & CHS_KIND_DRAWING)) { /* the picture is the app's: its box and limits come from the service */
      for (tries = 0, rc = CHS_E_PENDING; tries < 100 && rc == CHS_E_PENDING && !g_stop; tries++) {
        rc = chs_area_info(c, (uint8_t)d, CHS_AREA_GUIDANCE, &dp[d].info);
        if (rc == CHS_E_PENDING) { pump(c); usleep(20000); }
      }
      dp[d].draws = (uint8_t)(rc == CHS_OK);
    }
  }
}

int main(int argc, char **argv) {
  const char *app = "demo-nav";
  long loops = 1, step_ms = 500;
  int urgent_near = 0, i;
  chs_t *c;
  long loop, last_rc_print = 0;
  int last_rc = 0;
  uint32_t index = 0;
  struct disp dp[CHS_DISPLAYS];
  int last_draw_rc[CHS_DISPLAYS] = { 12345, 12345 };

  for (i = 1; i < argc; i++) {
    if (!strcmp(argv[i], "--app") && i + 1 < argc) app = argv[++i];
    else if (!strcmp(argv[i], "--loops") && i + 1 < argc) loops = atol(argv[++i]);
    else if (!strcmp(argv[i], "--step-ms") && i + 1 < argc) step_ms = atol(argv[++i]);
    else if (!strcmp(argv[i], "--urgent-near")) urgent_near = 1;
    else { fprintf(stderr, "usage: demo_nav [--app NAME] [--loops N] [--step-ms N] [--urgent-near]\n"); return 2; }
  }
  if (step_ms < 10) step_ms = 10;
  setvbuf(stdout, NULL, _IOLBF, 0);
  signal(SIGINT, on_sig);
  signal(SIGTERM, on_sig);

  c = chs_open(app, CHS_ABI);
  if (!c) { fprintf(stderr, "demo_nav: chs_open failed\n"); return 1; }
  printf("OPEN app=%s\n", app);
  memset(dp, 0, sizeof dp);
  claim_all(c, dp);

  for (loop = 0; (loops == 0 || loop < loops) && !g_stop; loop++) {
    int s;
    for (s = 0; s < NSTEPS && !g_stop; s++) {
      const struct step *st = &ROUTE[s];
      int dist;
      index++;
      for (dist = st->start_m; dist >= 0 && !g_stop; dist -= 50) {
        struct chs_guidance g;
        long due = now_ms() + step_ms;
        int rc;
        memset(&g, 0, sizeof g);
        g.state = CHS_NAV_ACTIVE;
        g.urgent = (urgent_near && dist <= 150) ? CHS_URGENT_HIGH : CHS_URGENT_NORMAL;
        g.source = CHS_NAVSRC_OTHER;
        g.maneuver = st->man;
        g.direction = st->dir;
        g.sharpness = st->sharp;
        g.junction = st->junction;
        g.exit_number = st->exit_no;
        g.raw_type = 0xFFFF;
        g.distance_m = (uint32_t)dist;
        g.step_m = st->start_m;
        g.index = index;
        g.dist_unit = CHS_UNIT_M;
        snprintf(g.road, sizeof g.road, "%s", st->road);
        rc = chs_guidance(c, &g);
        { /* the drawing for each display that takes one */
          int d;
          for (d = 0; d < CHS_DISPLAYS; d++) {
            struct chsd_opts o;
            struct chs_drawing dr;
            int dr_rc;
            if (!dp[d].draws) continue;
            memset(&o, 0, sizeof o);
            o.filled = (dp[d].info.poly_flags & CHS_POLY_FILLED) ? 1 : 0;
            o.bar = dp[d].info.bar;
            memset(&dr, 0, sizeof dr);
            dr.bar = CHS_DRAW_NO_BAR;
            dr_rc = chsd_guidance(&g, &dp[d].info, &o, &dr);
            if (dr_rc == CHS_OK) {
              dr.urgent = g.urgent;
              dr_rc = chs_draw(c, (uint8_t)d, CHS_AREA_GUIDANCE, &dr);
            }
            if (dr_rc != last_draw_rc[d] && dr_rc != CHS_E_BUSY) {
              printf("DRAW d=%d rc=%d\n", d, dr_rc);
              last_draw_rc[d] = dr_rc;
            }
          }
        }
        if (rc != last_rc && (now_ms() - last_rc_print > 200 || rc != CHS_E_PENDING)) {
          printf("GUIDANCE rc=%d\n", rc);
          last_rc = rc;
          last_rc_print = now_ms();
        }
        while (now_ms() < due && !g_stop) { pump(c); usleep(20000); }
      }
    }
  }

  /* route over: say so, so the area goes to the next app, then leave */
  {
    struct chs_guidance g;
    memset(&g, 0, sizeof g);
    g.state = CHS_NAV_INACTIVE;
    g.raw_type = 0xFFFF;
    chs_guidance(c, &g);
    { int d; for (d = 0; d < CHS_DISPLAYS; d++) if (dp[d].draws) chs_draw(c, (uint8_t)d, CHS_AREA_GUIDANCE, 0); }
    pump(c);
  }
  chs_close(c);
  printf("DONE app=%s\n", app);
  return 0;
}
