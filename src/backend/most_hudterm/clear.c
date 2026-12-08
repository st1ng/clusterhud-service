/* clear.c - the helper's clear path (tools/most_clear; written new after the installer's clear of a left-over arrow in
 * nbtevo-carplay-advanced probe.cpp, its MOST side only): the terminals of the marker (or the kept handle maps), the registry waited
 * for at most wait_reg_ms, the clear the BMW navigation leaves at the end of a route (draw_clear), one second for it to go out,
 * the marker removed. Runs blocking: it is a process of its own, not the service.
 */
#include "most_int.h"

int g_most_clear_mode;

static void marker_terms(struct most_ctx *c)
{
  char b[256];
  const char *q = b;
  if (most_state_read(c, "most_marker", b, sizeof b) <= 0) return;
  while (*q) {
    if (q[0] == 'm' && q[1] == 'o' && q[2] == 's' && q[3] == 't' && q[4] == ' ') {
      unsigned inst = 0, host = 0;
      struct most_map m;
      q += 5;
      while (*q >= '0' && *q <= '9') inst = inst * 10 + (unsigned)(*q++ - '0');
      while (*q == ' ') q++;
      while (*q >= '0' && *q <= '9') host = host * 10 + (unsigned)(*q++ - '0');
      if ((inst == 0 || inst == 2) && most_map_parse(q, &m)) {
        struct most_term *t = &c->term[inst == 2 ? 1 : 0];
        t->map = m;
        most_names_of(&m, most_handles(c, t), &t->names);
        t->map_known = 1;
        t->disp = (uint8_t)(inst == 2 ? 1 : 0);
        if (!c->link->host_of[inst == 2 ? 1 : 0]) c->link->host_of[inst == 2 ? 1 : 0] = (uint16_t)host;
      }
    }
    while (*q && *q != '\n') q++;
    if (*q) q++;
  }
}

int most_clear_run(struct most_link *l, const struct chs_env *env, uint32_t wait_reg_ms)
{
  void *v;
  struct most_ctx *c;
  uint32_t t0;
  unsigned i;
  int sent = 0;
  g_most_clear_mode = 1;
  chs_most_use_link(l);
  if (chs_backend_most.open(env, &v) != 0) {
    g_most_clear_mode = 0;
    return -1;
  }
  c = (struct most_ctx *)v;
  t0 = most_now(c);
  while (!(l->registered && (l->host_of[0] || l->host_of[1])) && chs_since(most_now(c), t0) < (int32_t)wait_reg_ms) {
    chs_backend_most.tick(c);
    usleep(50000);
  }
  chs_backend_most.tick(c);
  marker_terms(c);
  for (i = 0; i < 2; i++) {
    struct most_term *t = &c->term[i];
    t->host = l->host_of[i];
    if (!t->host || t->disp >= CHS_DISPLAYS) continue;
    t->visible = 0; /* not known: the swap back to buffer B goes out too */
    t->measure_due = 0;
    draw_clear(c, t);
    sent++;
    most_log(c, 1, "most: clearing 82/%02x at %04x", t->inst, t->host);
  }
  t0 = most_now(c);
  while (chs_since(most_now(c), t0) < 1000) {
    chs_backend_most.tick(c);
    usleep(20000);
  }
  most_state_unlink(c, "most_marker");
  chs_backend_most.close(c);
  g_most_clear_mode = 0;
  return sent;
}
