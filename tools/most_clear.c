/* most_clear - clears what the most-hudterm back end left on a HUDTerminal (the clear the BMW navigation sends at the end of a
 * route), over HMIEmu's MOST port. Host tool: the head unit runs the same path from the service's own clear helper.
 *
 *   CHS_MOST_UDP=<ip>:<port> [CHS_MOST_HOSTS=101[,102]] [CHS_MOST_MASTER=1] most_clear [-w ms] [-f family]
 *     -w   how long to wait for the cluster's registry (default 3000)
 *     -f   the family whose handles to clear when no marker was left (default: the kept one, else 1.5.2's handles)
 *
 * Uses the marker the service leaves in $CLUSTERHUD_HOME/state/most_marker (terminal, device, handle map) and removes it. Prints
 * the number of terminals cleared.
 */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "../src/backend/most_hudterm/handles.c"
#include "../src/backend/most_hudterm/term.c"
#include "../src/backend/most_hudterm/detect.c"
#include "../src/backend/most_hudterm/factory.c"
#include "../src/backend/most_hudterm/draw.c"
#include "../src/backend/most_hudterm/most.c"
#include "../src/backend/most_hudterm/clear.c"
#include "../src/backend/most_hudterm/link_udp.c"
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
/* src/render's text coding and C05 built in; the clear fits no drawing, so the fitting's weak stand-ins are enough (a real
 * src/render fitting linked in wins over them) */
#include "../src/render/text.c"
#include "../src/render/c05.c"
#define MOST_STUB_FIT_ONLY
#include "../tests/most/render_stub.c"

static const char *g_family;

static uint32_t clear_now(void)
{
  struct timespec ts;
  if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0) return 0;
  return (uint32_t)ts.tv_sec * 1000u + (uint32_t)ts.tv_nsec / 1000000u;
}
static void clear_log(int level, const char *fmt, ...)
{
  va_list ap;
  (void)level;
  va_start(ap, fmt);
  vfprintf(stderr, fmt, ap);
  va_end(ap);
  fputc('\n', stderr);
}
static int clear_pref(const char *k, char *v, uint32_t n)
{
  if (g_family && !strcmp(k, "family")) {
    snprintf(v, n, "%s", g_family);
    return 0;
  }
  return -1;
}

int main(int argc, char **argv)
{
  struct chs_env env;
  struct most_link *l;
  uint32_t wait = 3000;
  int a, n;
  for (a = 1; a < argc; a++) {
    if (!strcmp(argv[a], "-w") && a + 1 < argc) wait = (uint32_t)strtoul(argv[++a], 0, 10);
    else if (!strcmp(argv[a], "-f") && a + 1 < argc) g_family = argv[++a];
    else {
      fprintf(stderr, "usage: CHS_MOST_UDP=ip:port most_clear [-w ms] [-f family]\n");
      return 2;
    }
  }
  if (!getenv("CHS_MOST_UDP")) {
    fprintf(stderr, "most_clear: set CHS_MOST_UDP to the run's MOST port (ip:port)\n");
    return 2;
  }
  memset(&env, 0, sizeof env);
  env.now_ms = clear_now;
  env.log = clear_log;
  env.pref = clear_pref;
  l = most_link_default();
  n = most_clear_run(l, &env, wait);
  printf("%d\n", n);
  return n < 0 ? 1 : 0;
}
