/* demo_gauge - two gauges in the SIDE area of a display, as a drawing.
 *
 * A NUMBER "Oil" in degrees C and a BAR "Boost" in bar, changing over time, laid
 * out by the helper library (chsd_widgets) for the area the service describes
 * and sent with chs_draw().
 * Prints one line per event ("EV OWNED d=1 a=1 detail=2 app=").
 * Options: --app NAME (demo-gauge)  --display cluster|hud (hud)
 *          --step-ms N (500)        --urgent-after-s N (lift with HIGH for 5 s)
 *          --run-s N (0: until signalled)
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

static void pump(chs_t *c) {
  struct chs_event ev;
  while (chs_poll(c, &ev) > 0) {
    printf("EV %s d=%u a=%u detail=%u app=%s\n", ev_name(ev.type), ev.display, ev.area, ev.detail, ev.app);
    fflush(stdout);
  }
}

/* triangle wave lo..hi with period 2*(hi-lo) steps */
static int tri(long n, int lo, int hi) {
  int span = hi - lo;
  int p = (int)(n % (2 * span));
  return lo + (p <= span ? p : 2 * span - p);
}

int main(int argc, char **argv) {
  const char *app = "demo-gauge";
  uint8_t display = CHS_DISPLAY_HUD;
  long step_ms = 500, urgent_after_s = -1, run_s = 0;
  int i, rc = CHS_E_PENDING, tries, urgent_done = 0;
  long n = 0, start, last_rc_print = 0;
  int last_rc = 12345;
  struct chs_area_info info;
  int have_info = 0;
  chs_t *c;

  for (i = 1; i < argc; i++) {
    if (!strcmp(argv[i], "--app") && i + 1 < argc) app = argv[++i];
    else if (!strcmp(argv[i], "--display") && i + 1 < argc) {
      i++;
      if (!strcmp(argv[i], "cluster")) display = CHS_DISPLAY_CLUSTER;
      else if (!strcmp(argv[i], "hud")) display = CHS_DISPLAY_HUD;
      else { fprintf(stderr, "demo_gauge: display is cluster or hud\n"); return 2; }
    } else if (!strcmp(argv[i], "--step-ms") && i + 1 < argc) step_ms = atol(argv[++i]);
    else if (!strcmp(argv[i], "--urgent-after-s") && i + 1 < argc) urgent_after_s = atol(argv[++i]);
    else if (!strcmp(argv[i], "--run-s") && i + 1 < argc) run_s = atol(argv[++i]);
    else { fprintf(stderr, "usage: demo_gauge [--app NAME] [--display cluster|hud] [--step-ms N] [--urgent-after-s N] [--run-s N]\n"); return 2; }
  }
  if (step_ms < 10) step_ms = 10;
  setvbuf(stdout, NULL, _IOLBF, 0);
  signal(SIGINT, on_sig);
  signal(SIGTERM, on_sig);

  c = chs_open(app, CHS_ABI);
  if (!c) { fprintf(stderr, "demo_gauge: chs_open failed\n"); return 1; }
  printf("OPEN app=%s\n", app);
  for (tries = 0; tries < 100 && rc == CHS_E_PENDING && !g_stop; tries++) {
    rc = chs_claim(c, display, CHS_AREA_SIDE, CHS_KIND_DRAWING, 0);
    if (rc == CHS_E_PENDING) { pump(c); usleep(20000); }
  }
  printf("CLAIM d=%u a=1 rc=%d\n", display, rc);
  if (rc == CHS_OK) { /* the picture is the app's: its size and limits come from the service */
    int r = CHS_E_PENDING;
    for (tries = 0; tries < 100 && r == CHS_E_PENDING && !g_stop; tries++) {
      r = chs_area_info(c, display, CHS_AREA_SIDE, &info);
      if (r == CHS_E_PENDING) { pump(c); usleep(20000); }
    }
    have_info = (r == CHS_OK);
    printf("AREA d=%u a=1 rc=%d\n", display, r);
  }

  start = now_ms();
  while (!g_stop && (run_s == 0 || now_ms() - start < run_s * 1000L)) {
    struct chsd_widget w[2];
    struct chs_drawing dr;
    long due = now_ms() + step_ms;
    int r1 = CHS_E_UNSUPPORTED;

    memset(w, 0, sizeof w);
    w[0].style = CHSD_STYLE_NUMBER;
    w[0].value = tri(n, 80, 110);
    w[0].min = 40; w[0].max = 140;
    snprintf(w[0].label, sizeof w[0].label, "Oil");
    snprintf(w[0].unit, sizeof w[0].unit, "\xc2\xb0" "C");
    w[1].style = CHSD_STYLE_BAR;
    w[1].decimals = 1;            /* tenths of a bar */
    w[1].value = tri(n * 3, 0, 18);
    w[1].min = 0; w[1].max = 20;
    snprintf(w[1].label, sizeof w[1].label, "Boost");
    snprintf(w[1].unit, sizeof w[1].unit, "bar");

    if (have_info) {
      memset(&dr, 0, sizeof dr);
      dr.bar = CHS_DRAW_NO_BAR;
      r1 = chsd_widgets(w, 2, &info, &dr);   /* an area of text lines only gets its lines from the helper too */
      if (r1 == 0) r1 = CHS_E_UNSUPPORTED;   /* nothing could be laid out */
      if (r1 >= 0) r1 = chs_draw(c, display, CHS_AREA_SIDE, &dr);
    }
    if (r1 != last_rc && r1 != CHS_E_BUSY) {
      if (now_ms() - last_rc_print > 200 || r1 != CHS_E_PENDING) {
        printf("DRAW rc=%d\n", r1);
        last_rc = r1;
        last_rc_print = now_ms();
      }
    }
    if (urgent_after_s >= 0 && !urgent_done && now_ms() - start >= urgent_after_s * 1000L) {
      int ur = chs_urgent(c, display, CHS_AREA_SIDE, CHS_URGENT_HIGH, 5000);
      printf("URGENT HIGH 5000 ms rc=%d\n", ur);
      urgent_done = 1;
    }
    n++;
    while (now_ms() < due && !g_stop) { pump(c); usleep(20000); }
  }
  chs_close(c);
  printf("DONE app=%s\n", app);
  return 0;
}
