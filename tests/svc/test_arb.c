/* What the core relies on from the arbiter (src/svc/arbiter.c). The full rule
 * set is tested in tests/arbiter/. */
#include <stdio.h>
#include <string.h>
#include "arbiter.h"

static int fail;
#define CHECK(c) do { if (!(c)) { fail++; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

static void claim(struct arb_claim *c, uint32_t s, const char *app, int d, int a, uint32_t since)
{
  memset(c, 0, sizeof *c);
  c->session = s;
  strcpy(c->app, app);
  c->display = (uint8_t)d;
  c->area = (uint8_t)a;
  c->kinds = c->fresh = CHS_KIND_GUIDANCE;
  c->active_since = since;
}

int main(void)
{
  struct arb_claim cl[2];
  struct arb_env env;
  struct arb_result r;
  memset(&env, 0, sizeof env);
  env.display[1].usable[0] = CHS_KIND_GUIDANCE;
  claim(&cl[0], 1, "a", 1, 0, 100);
  claim(&cl[1], 2, "b", 1, 0, 200);
  arb_decide(cl, 2, &env, &r);
  CHECK(r.owner[1][0].session == 2); /* most recent */
  CHECK(r.owner[1][0].level == 1 && r.owner[1][0].kinds == CHS_KIND_GUIDANCE);
  CHECK(r.owner[0][0].session == 0 && r.owner[0][0].level == 255);
  strcpy(env.order[1][0][0], "a");
  arb_decide(cl, 2, &env, &r);
  CHECK(r.owner[1][0].session == 1); /* listed beats unlisted */
  strcpy(env.off_app[0], "a");
  arb_decide(cl, 2, &env, &r);
  CHECK(r.owner[1][0].session == 2);
  memset(env.off_app, 0, sizeof env.off_app);
  cl[0].fresh = 0;
  arb_decide(cl, 2, &env, &r);
  CHECK(r.owner[1][0].session == 2); /* stale content does not count */
  cl[0].fresh = CHS_KIND_GUIDANCE;
  env.display[1].factory = 1;
  arb_decide(cl, 2, &env, &r);
  CHECK(r.owner[1][0].session == 0 && r.owner[1][0].level == 0);
  env.display[1].factory = 0;
  env.display[1].off = 1;
  arb_decide(cl, 2, &env, &r);
  CHECK(r.owner[1][0].session == 0 && r.owner[1][0].level == 255);
  env.display[1].off = 0;
  env.standalone = 1;
  arb_decide(cl, 2, &env, &r);
  CHECK(r.owner[1][0].session == 0);
  printf("svc arbiter: %d failed\n", fail);
  return fail ? 1 : 0;
}
