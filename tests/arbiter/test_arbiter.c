/* test_arbiter.c - table-driven tests of src/svc/arbiter.c against
 * docs/ARCHITECTURE.md "Priority rule". Host only.
 *
 * Every case runs with the claims in the given order, reversed, and in 40
 * shuffled orders; all results must be byte-identical (determinism) and match
 * the expectations.
 */
#include <stdio.h>
#include <string.h>
#include "arbiter.h"

#define G CHS_AREA_GUIDANCE
#define S CHS_AREA_SIDE
#define M CHS_AREA_MAP
#define CL CHS_DISPLAY_CLUSTER
#define HU CHS_DISPLAY_HUD
#define KG CHS_KIND_GUIDANCE
#define KD CHS_KIND_DRAWING
#define KT CHS_KIND_VIDEO /* a second kind in the same area (the old tests had text there) */
#define KB CHS_KIND_BITMAP
#define KV CHS_KIND_VIDEO
#define KALL 0x39 /* guidance, bitmap, video, drawing: 0x02 and 0x04 no longer exist */
#define B(a) (1u << (a))
#define NRM CHS_URGENT_NORMAL
#define HI CHS_URGENT_HIGH
#define CR CHS_URGENT_CRITICAL
#define ANY 0xFF /* expectation field not checked */

/* claim: session, app, display, area, kinds, fresh, urgent, extended, near, active_since */
#define C(s, app, d, a, k, f, u, ext, nr, t) \
  { (s), app, (d), (a), (k), (f), (u), (ext), (nr), 0, (t) }
/* a plain fresh claim with the same claimed and fresh kinds */
#define P(s, app, d, a, k, t) C(s, app, d, a, k, k, NRM, 0, 0, t)

struct envspec {
  uint8_t standalone;
  uint8_t factory[2], off[2], either_or[2], navi_here[2];
  uint8_t shares[2][3];
  uint8_t covers[2][3];
  uint8_t unusable[2][3];      /* kinds removed from "everything usable" */
  const char *order[2][3];     /* space separated app ids */
  const char *off_app;         /* space separated */
  const char *urgent_off;      /* space separated */
  const char *near_off;        /* space separated */
};

struct expect {
  int8_t d, a;      /* d < 0 ends the list */
  uint32_t sess;    /* 0: nobody */
  uint8_t why;      /* ANY: not checked */
  uint8_t kinds;    /* ANY: not checked */
  uint8_t chk;      /* 1: also check by and nominal_only */
  uint32_t by;
  uint8_t nom;
};

#define MAXC 8
#define MAXE 6
struct tcase {
  const char *name;
  struct envspec env;
  unsigned n;
  struct arb_claim cl[MAXC];
  struct expect ex[MAXE];
};
#define END { -1, 0, 0, 0, 0, 0, 0, 0 }
#define E(d, a, s, w, k) { (d), (a), (s), (w), (k), 0, 0, 0 }
/* with by (session covering an empty area) and nominal_only */
#define X(d, a, s, w, k, by, nom) { (d), (a), (s), (w), (k), 1, (by), (nom) }

/* MINI F5x HUD shape: SIDE and MAP one surface, extended MAP bitmap covers GUIDANCE */
#define F5X_SHARES { { 0, 0, 0 }, { 0, B(M), B(S) } }
#define F5X_COVERS { { 0, 0, 0 }, { 0, 0, B(G) } }

static const struct tcase cases[] = {
  /* ---- basics ---- */
  { "empty: nobody anywhere", { 0 }, 0, { { 0 } },
    { E(CL, G, 0, ARB_WHY_NONE, 0), E(HU, S, 0, ARB_WHY_NONE, 0), END } },
  { "one claim owns, kinds = fresh usable", { 0 }, 1, { P(5, "nav", HU, G, KG, 10) },
    { E(HU, G, 5, ARB_WHY_RECENT, KG), E(CL, G, 0, ANY, 0), E(HU, S, 0, ANY, 0), END } },
  { "claim on one display does not reach the other", { 0 }, 1, { P(5, "nav", CL, M, KB, 10) },
    { E(CL, M, 5, ANY, KB), E(HU, M, 0, ANY, 0), END } },
  /* ---- rule 1: standalone / off ---- */
  { "r1 standalone: nobody, even CRITICAL", { .standalone = 1 }, 2,
    { C(1, "a", HU, G, KG, KG, CR, 0, 1, 10), P(2, "b", CL, S, KD, 10) },
    { E(HU, G, 0, ARB_WHY_STANDALONE, 0), E(CL, S, 0, ARB_WHY_STANDALONE, 0), END } },
  { "r1 standalone beats factory", { .standalone = 1, .factory = { 1, 1 } }, 1, { P(1, "a", HU, G, KG, 10) },
    { E(HU, G, 0, ARB_WHY_STANDALONE, 0), END } },
  { "r1 off_hud: HUD nobody, cluster unaffected", { .off = { 0, 1 } }, 2,
    { P(1, "a", HU, G, KG, 10), P(2, "b", CL, G, KG, 10) },
    { E(HU, G, 0, ARB_WHY_OFF, 0), E(HU, M, 0, ARB_WHY_OFF, 0), E(CL, G, 2, ANY, KG), END } },
  { "r1 off_cluster", { .off = { 1, 0 } }, 1, { P(1, "a", CL, S, KD, 10) },
    { E(CL, S, 0, ARB_WHY_OFF, 0), END } },
  { "r1 off_<app> skipped, next app owns", { .off_app = "a" }, 2,
    { P(1, "a", HU, G, KG, 30), P(2, "b", HU, G, KG, 10) },
    { E(HU, G, 2, ANY, KG), END } },
  { "r1 off_<app> alone: nobody, why OFF", { .off_app = "x a" }, 1, { P(1, "a", HU, G, KG, 30) },
    { E(HU, G, 0, ARB_WHY_OFF, 0), END } },
  { "r1 off app that is also CRITICAL stays off", { .off_app = "a" }, 2,
    { C(1, "a", HU, G, KG, KG, CR, 0, 0, 30), P(2, "b", HU, G, KG, 10) },
    { E(HU, G, 2, ANY, KG), END } },
  { "r1 off app listed first in order is still off", { .off_app = "a", .order = { { 0 }, { "a b" } } }, 2,
    { P(1, "a", HU, G, KG, 30), P(2, "b", HU, G, KG, 10) },
    { E(HU, G, 2, ARB_WHY_ORDER, KG), END } },
  { "r1 off app's extended bitmap covers nothing", { .off_app = "a", .shares = F5X_SHARES, .covers = F5X_COVERS }, 2,
    { C(1, "a", HU, M, KB, KB, CR, 1, 0, 30), P(2, "b", HU, G, KG, 10) },
    { E(HU, G, 2, ANY, KG), E(HU, M, 0, ARB_WHY_OFF, 0), END } },
  /* ---- rule 2: factory ---- */
  { "r2 factory: level 0, nobody", { .factory = { 0, 1 } }, 1, { P(1, "a", HU, G, KG, 10) },
    { E(HU, G, 0, ARB_WHY_FACTORY, 0), E(HU, S, 0, ARB_WHY_FACTORY, 0), E(HU, M, 0, ARB_WHY_FACTORY, 0), END } },
  { "r2 factory beats CRITICAL", { .factory = { 0, 1 } }, 1, { C(1, "a", HU, S, KD, KD, CR, 0, 0, 10) },
    { E(HU, S, 0, ARB_WHY_FACTORY, 0), END } },
  { "r2 factory beats near guidance", { .factory = { 0, 1 } }, 1, { C(1, "a", HU, G, KG, KG, NRM, 0, 1, 10) },
    { E(HU, G, 0, ARB_WHY_FACTORY, 0), END } },
  { "r2 factory on one display only", { .factory = { 1, 0 } }, 2,
    { P(1, "a", CL, G, KG, 10), P(1, "a", HU, G, KG, 10) },
    { E(CL, G, 0, ARB_WHY_FACTORY, 0), E(HU, G, 1, ANY, KG), END } },
  { "r1 off display before factory", { .factory = { 0, 1 }, .off = { 0, 1 } }, 1, { P(1, "a", HU, G, KG, 10) },
    { E(HU, G, 0, ARB_WHY_OFF, 0), END } },
  /* ---- rule 3: usable ---- */
  { "r3 stale content (fresh 0) never owns", { 0 }, 2,
    { C(1, "a", HU, G, KG, 0, NRM, 0, 0, 50), P(2, "b", HU, G, KG, 10) },
    { E(HU, G, 2, ANY, KG), END } },
  { "r3 stale CRITICAL never owns", { 0 }, 2,
    { C(1, "a", HU, G, KG, 0, CR, 0, 0, 50), P(2, "b", HU, G, KG, 10) },
    { E(HU, G, 2, ANY, KG), END } },
  { "r3 stale alone: nobody", { 0 }, 1, { C(1, "a", HU, S, KD, 0, NRM, 0, 0, 50) },
    { E(HU, S, 0, ARB_WHY_NONE, 0), END } },
  { "r3 kind not usable now does not count", { .unusable = { { 0 }, { KG } } }, 2,
    { P(1, "a", HU, G, KG, 50), P(2, "b", HU, G, KT, 10) },
    { E(HU, G, 2, ANY, KT), END } },
  { "r3 kinds = fresh & claimed & usable", { .unusable = { { 0 }, { 0, KB } } }, 1,
    { C(1, "a", HU, S, KD | KB, KD | KB | KV, NRM, 0, 0, 10) },
    { E(HU, S, 1, ANY, KD), END } },
  { "r3 a kind nobody defined never counts", { 0 }, 2,
    { C(1, "a", HU, S, 0x02 | 0x04, 0x02 | 0x04, NRM, 0, 0, 10), P(2, "b", HU, S, KD, 50) },
    { E(HU, S, 2, ANY, KD), END } },
  { "r3 drawing counts where it is usable", { .unusable = { { 0 }, { 0, KD } } }, 2,
    { P(1, "a", HU, S, KD, 50), P(2, "b", HU, S, KB, 10) },
    { E(HU, S, 2, ANY, KB), END } },
  { "r3 fresh kind not claimed does not count", { 0 }, 1, { C(1, "a", HU, S, KD, KT, NRM, 0, 0, 10) },
    { E(HU, S, 0, ANY, 0), END } },
  { "r3 nothing usable: nobody", { .unusable = { { 0 }, { KALL, KALL, KALL } } }, 1, { P(1, "a", HU, G, KG, 10) },
    { E(HU, G, 0, ARB_WHY_NONE, 0), END } },
  /* ---- rule 4: either-or ---- */
  { "r4 navi on HUD: guidance counts on HUD only", { .either_or = { 1, 1 }, .navi_here = { 0, 1 } }, 2,
    { P(1, "a", CL, G, KG, 10), P(1, "a", HU, G, KG, 10) },
    { E(CL, G, 0, ARB_WHY_EITHER_OR, 0), E(HU, G, 1, ANY, KG), END } },
  { "r4 navi on cluster: guidance counts on cluster only", { .either_or = { 1, 1 }, .navi_here = { 1, 0 } }, 2,
    { P(1, "a", CL, G, KG, 10), P(1, "a", HU, G, KG, 10) },
    { E(CL, G, 1, ANY, KG), E(HU, G, 0, ARB_WHY_EITHER_OR, 0), END } },
  { "r4 near guidance on the other display does not count", { .either_or = { 1, 1 }, .navi_here = { 1, 0 } }, 2,
    { C(1, "a", HU, G, KG, KG, NRM, 0, 1, 50), P(2, "b", HU, G, KT, 10) },
    { E(HU, G, 2, ANY, KT), END } },
  { "r4 other kinds stay on the non-navi display", { .either_or = { 1, 1 }, .navi_here = { 0, 1 } }, 1,
    { P(1, "a", CL, G, KG | KT, 10) },
    { E(CL, G, 1, ANY, KT), END } },
  { "r4 not either-or: navi_here ignored", { .navi_here = { 0, 0 } }, 1, { P(1, "a", CL, G, KG, 10) },
    { E(CL, G, 1, ANY, KG), END } },
  { "r4 widgets unaffected on the non-navi display", { .either_or = { 1, 1 }, .navi_here = { 1, 0 } }, 1,
    { P(1, "a", HU, S, KD, 10) },
    { E(HU, S, 1, ANY, KD), END } },
  /* ---- rule 5: critical ---- */
  { "r5 CRITICAL beats listed app", { .order = { { 0 }, { "a" } } }, 2,
    { P(1, "a", HU, G, KG, 50), C(2, "b", HU, G, KG, KG, CR, 0, 0, 10) },
    { E(HU, G, 2, ARB_WHY_URGENT, KG), END } },
  { "r5 CRITICAL beats near guidance", { 0 }, 2,
    { C(1, "a", HU, G, KG, KG, NRM, 0, 1, 50), C(2, "b", HU, G, KG, KG, CR, 0, 0, 10) },
    { E(HU, G, 2, ARB_WHY_URGENT, KG), END } },
  { "r5 CRITICAL beats HIGH", { 0 }, 2,
    { C(1, "a", HU, S, KD, KD, HI, 0, 0, 50), C(2, "b", HU, S, KD, KD, CR, 0, 0, 10) },
    { E(HU, S, 2, ARB_WHY_URGENT, KD), END } },
  { "r5 CRITICAL in SIDE takes shared MAP", { .shares = F5X_SHARES }, 2,
    { P(1, "a", HU, M, KB, 50), C(2, "b", HU, S, KD, KD, CR, 0, 0, 10) },
    { E(HU, S, 2, ARB_WHY_URGENT, KD), E(HU, M, 0, ARB_WHY_COVERED, 0), END } },
  { "r5 CRITICAL in MAP takes shared SIDE", { .shares = F5X_SHARES }, 2,
    { P(1, "a", HU, S, KD, 50), C(2, "b", HU, M, KB, KB, CR, 0, 0, 10) },
    { E(HU, M, 2, ARB_WHY_URGENT, KB), E(HU, S, 0, ARB_WHY_COVERED, 0), END } },
  { "r5 CRITICAL in MAP beats HIGH in shared SIDE", { .shares = F5X_SHARES }, 2,
    { C(1, "a", HU, S, KD, KD, HI, 0, 0, 50), C(2, "b", HU, M, KB, KB, CR, 0, 0, 10) },
    { E(HU, M, 2, ANY, KB), E(HU, S, 0, ARB_WHY_COVERED, 0), END } },
  { "r5 CRITICAL does not touch areas it does not share", { .shares = F5X_SHARES }, 2,
    { P(1, "a", HU, G, KG, 50), C(2, "b", HU, M, KB, KB, CR, 0, 0, 10) },
    { E(HU, G, 1, ANY, KG), E(HU, M, 2, ANY, KB), END } },
  { "r5 one-sided shares entry still excludes", { .shares = { { 0 }, { 0, 0, B(S) } } }, 2,
    { C(1, "a", HU, S, KD, KD, CR, 0, 0, 50), P(2, "b", HU, M, KB, 10) },
    { E(HU, S, 1, ANY, KD), E(HU, M, 0, ARB_WHY_COVERED, 0), END } },
  { "r5 two CRITICALs on one surface: area precedence", { .shares = F5X_SHARES }, 2,
    { C(1, "a", HU, M, KB, KB, CR, 0, 0, 50), C(2, "b", HU, S, KD, KD, CR, 0, 0, 10) },
    { E(HU, S, 2, ANY, KD), E(HU, M, 0, ARB_WHY_COVERED, 0), END } },
  { "r5 urgent_off removes CRITICAL", { .urgent_off = "b", .order = { { 0 }, { "a" } } }, 2,
    { P(1, "a", HU, G, KG, 10), C(2, "b", HU, G, KG, KG, CR, 0, 0, 50) },
    { E(HU, G, 1, ARB_WHY_ORDER, KG), END } },
  { "r5 urgent_off of another app does not apply", { .urgent_off = "a", .order = { { 0 }, { "a" } } }, 2,
    { P(1, "a", HU, G, KG, 10), C(2, "b", HU, G, KG, KG, CR, 0, 0, 50) },
    { E(HU, G, 2, ARB_WHY_URGENT, KG), END } },
  { "r5 invalid urgency counts as normal", { .order = { { 0 }, { "a" } } }, 2,
    { P(1, "a", HU, G, KG, 10), C(2, "b", HU, G, KG, KG, 7, 0, 0, 50) },
    { E(HU, G, 1, ARB_WHY_ORDER, KG), END } },
  /* ---- rule 6: high, near ---- */
  { "r6 HIGH beats listed app", { .order = { { 0 }, { 0, "a" } } }, 2,
    { P(1, "a", HU, S, KD, 50), C(2, "b", HU, S, KD, KD, HI, 0, 0, 10) },
    { E(HU, S, 2, ARB_WHY_URGENT, KD), END } },
  { "r6 HIGH in SIDE takes shared MAP from normal", { .shares = F5X_SHARES }, 2,
    { P(1, "a", HU, M, KB, 50), C(2, "b", HU, S, KD, KD, HI, 0, 0, 10) },
    { E(HU, S, 2, ANY, KD), E(HU, M, 0, ARB_WHY_COVERED, 0), END } },
  { "r6 near guidance counts as HIGH", { .order = { { 0 }, { "a" } } }, 2,
    { P(1, "a", HU, G, KG, 50), C(2, "b", HU, G, KG, KG, NRM, 0, 1, 10) },
    { E(HU, G, 2, ARB_WHY_NEAR, KG), END } },
  { "r6 near vs HIGH guidance: order decides", { .order = { { 0 }, { "b" } } }, 2,
    { C(1, "a", HU, G, KG, KG, HI, 0, 0, 50), C(2, "b", HU, G, KG, KG, NRM, 0, 1, 10) },
    { E(HU, G, 2, ARB_WHY_NEAR, KG), END } },
  { "r6 near flag outside GUIDANCE is ignored", { .order = { { 0 }, { 0, "a" } } }, 2,
    { P(1, "a", HU, S, KD, 10), C(2, "b", HU, S, KD, KD, NRM, 0, 1, 50) },
    { E(HU, S, 1, ARB_WHY_ORDER, KD), END } },
  /* the near turn comes from the guidance data, which a unit that takes drawings never shows: it lifts the GUIDANCE claim whatever
   * kind that shows (here a drawing, or video when guidance data is not usable) */
  { "r6 near lifts a drawing claim in GUIDANCE", { .order = { { 0 }, { "a" } } }, 2,
    { P(1, "a", HU, G, KD, 10), C(2, "b", HU, G, KD, KD, NRM, 0, 1, 50) },
    { E(HU, G, 2, ARB_WHY_NEAR, KD), END } },
  { "r6 near lifts whatever kind is usable when guidance data is not", { .unusable = { { 0 }, { KG } }, .order = { { 0 }, { "a" } } }, 2,
    { P(1, "a", HU, G, KT, 10), C(2, "b", HU, G, KG | KT, KG | KT, NRM, 0, 1, 50) },
    { E(HU, G, 2, ARB_WHY_NEAR, KT), END } },
  { "r6 near without any usable kind has nothing to lift", { .unusable = { { 0 }, { KD } }, .order = { { 0 }, { "a" } } }, 2,
    { P(1, "a", HU, G, KB, 10), C(2, "b", HU, G, KD, KD, NRM, 0, 1, 50) },
    { E(HU, G, 1, ARB_WHY_ORDER, KB), END } },
  { "r6 a drawing's urgent HIGH counts like guidance urgency", { .order = { { 0 }, { "a" } } }, 2,
    { P(1, "a", HU, G, KD, 10), C(2, "b", HU, G, KD, KD, HI, 0, 0, 50) },
    { E(HU, G, 2, ARB_WHY_URGENT, KD), END } },
  { "r6 near guidance takes shared SIDE from HIGH widget", { .shares = { { 0 }, { B(S), B(G), 0 } } }, 2,
    { C(1, "w", HU, S, KD, KD, HI, 0, 0, 50), C(2, "n", HU, G, KG, KG, NRM, 0, 1, 10) },
    { E(HU, G, 2, ARB_WHY_NEAR, KG), E(HU, S, 0, ARB_WHY_COVERED, 0), END } },
  { "r6 HIGH widget takes shared GUIDANCE from far guidance", { .shares = { { 0 }, { B(S), B(G), 0 } } }, 2,
    { C(1, "w", HU, S, KD, KD, HI, 0, 0, 50), C(2, "n", HU, G, KG, KG, NRM, 0, 0, 10) },
    { E(HU, S, 1, ARB_WHY_URGENT, KD), E(HU, G, 0, ARB_WHY_COVERED, 0), END } },
  { "r6 normal guidance keeps shared surface from normal widget", { .shares = { { 0 }, { B(S), B(G), 0 } } }, 2,
    { P(1, "w", HU, S, KD, 50), P(2, "n", HU, G, KG, 10) },
    { E(HU, G, 2, ANY, KG), E(HU, S, 0, ARB_WHY_COVERED, 0), END } },
  { "r6 near guidance and widget without shares: both up", { 0 }, 2,
    { C(1, "w", HU, S, KD, KD, HI, 0, 0, 50), C(2, "n", HU, G, KG, KG, NRM, 0, 1, 10) },
    { E(HU, G, 2, ARB_WHY_NEAR, KG), E(HU, S, 1, ARB_WHY_URGENT, KD), END } },
  { "r6 CRITICAL widget beats near guidance on shared surface", { .shares = { { 0 }, { B(S), B(G), 0 } } }, 2,
    { C(1, "w", HU, S, KD, KD, CR, 0, 0, 50), C(2, "n", HU, G, KG, KG, NRM, 0, 1, 10) },
    { E(HU, S, 1, ARB_WHY_URGENT, KD), E(HU, G, 0, ARB_WHY_COVERED, 0), END } },
  { "r6 urgent_off removes HIGH but not near", { .urgent_off = "a b", .order = { { 0 }, { "c" } } }, 3,
    { C(1, "a", HU, G, KG, KG, HI, 0, 0, 50), C(2, "b", HU, G, KG, KG, HI, 0, 1, 10), P(3, "c", HU, G, KG, 60) },
    { E(HU, G, 2, ARB_WHY_NEAR, KG), END } },
  { "r6 near_off removes the near turn (and only it)", { .urgent_off = "a", .near_off = "b", .order = { { 0 }, { "c" } } }, 3,
    { C(1, "a", HU, G, KG, KG, HI, 0, 0, 50), C(2, "b", HU, G, KG, KG, NRM, 0, 1, 10), P(3, "c", HU, G, KG, 60) },
    { E(HU, G, 3, ARB_WHY_ORDER, KG), END } },
  { "r6 near_off keeps the app's explicit urgency", { .near_off = "b", .order = { { 0 }, { "c" } } }, 2,
    { C(2, "b", HU, G, KG, KG, HI, 0, 1, 10), P(3, "c", HU, G, KG, 60) },
    { E(HU, G, 2, ARB_WHY_URGENT, KG), END } },
  /* ---- rule 7: user order ---- */
  { "r7 listed beats unlisted, even older", { .order = { { 0 }, { "a" } } }, 2,
    { P(1, "a", HU, G, KG, 10), P(2, "b", HU, G, KG, 50) },
    { E(HU, G, 1, ARB_WHY_ORDER, KG), END } },
  { "r7 earlier beats later", { .order = { { 0 }, { "c b a" } } }, 3,
    { P(1, "a", HU, G, KG, 90), P(2, "b", HU, G, KG, 50), P(3, "x", HU, G, KG, 99) },
    { E(HU, G, 2, ARB_WHY_ORDER, KG), END } },
  { "r7 order is per display and area", { .order = { { "a" }, { 0, 0, "a" } } }, 4,
    { P(1, "a", HU, G, KG, 10), P(2, "b", HU, G, KG, 50), P(1, "a", CL, G, KG, 10), P(2, "b", CL, G, KG, 50) },
    { E(HU, G, 2, ARB_WHY_RECENT, KG), E(CL, G, 1, ARB_WHY_ORDER, KG), END } },
  { "r7 two unlisted: recency", { .order = { { 0 }, { "z" } } }, 2,
    { P(1, "a", HU, G, KG, 10), P(2, "b", HU, G, KG, 50) },
    { E(HU, G, 2, ARB_WHY_RECENT, KG), END } },
  { "r7 order beats recency", { .order = { { 0 }, { "b a" } } }, 2,
    { P(1, "a", HU, G, KG, 99), P(2, "b", HU, G, KG, 10) },
    { E(HU, G, 2, ARB_WHY_ORDER, KG), END } },
  { "r7 app id of exactly 15 chars", { .order = { { 0 }, { "abcdefghijklmno" } } }, 2,
    { P(1, "abcdefghijklmno", HU, G, KG, 10), P(2, "abcdefghijklmnx", HU, G, KG, 50) },
    { E(HU, G, 1, ARB_WHY_ORDER, KG), END } },
  /* ---- rule 8: most recent, then lower session ---- */
  { "r8 most recent wins", { 0 }, 3,
    { P(1, "a", HU, M, KB, 10), P(2, "b", HU, M, KB, 70), P(3, "c", HU, M, KB, 40) },
    { E(HU, M, 2, ARB_WHY_RECENT, KB), END } },
  { "r8 recency across the clock wrap", { 0 }, 2,
    { P(1, "a", HU, M, KB, 0xFFFFFF00u), P(2, "b", HU, M, KB, 0x10) },
    { E(HU, M, 2, ARB_WHY_RECENT, KB), END } },
  { "r8 equal time: lower session", { 0 }, 3,
    { P(9, "a", HU, M, KB, 40), P(4, "b", HU, M, KB, 40), P(7, "c", HU, M, KB, 40) },
    { E(HU, M, 4, ANY, KB), END } },
  { "r8 same app listed twice: recency then session", { .order = { { 0 }, { 0, "a" } } }, 3,
    { P(3, "a", HU, S, KD, 40), P(2, "a", HU, S, KD, 40), P(1, "b", HU, S, KD, 99) },
    { E(HU, S, 2, ARB_WHY_ORDER, KD), END } },
  { "r8 HIGH among equals: recency", { 0 }, 2,
    { C(1, "a", HU, S, KD, KD, HI, 0, 0, 80), C(2, "b", HU, S, KD, KD, HI, 0, 0, 30) },
    { E(HU, S, 1, ARB_WHY_URGENT, KD), END } },
  /* ---- shares at normal level ---- */
  { "shares: SIDE beats MAP at equal level", { .shares = F5X_SHARES }, 2,
    { P(1, "m", HU, M, KB, 90), P(2, "s", HU, S, KD, 10) },
    { E(HU, S, 2, ANY, KD), E(HU, M, 0, ARB_WHY_COVERED, 0), END } },
  { "shares: MAP alone owns", { .shares = F5X_SHARES }, 1, { P(1, "m", HU, M, KB, 90) },
    { E(HU, M, 1, ANY, KB), E(HU, S, 0, ARB_WHY_NONE, 0), END } },
  { "shares: same app in both areas, one shown", { .shares = F5X_SHARES }, 2,
    { P(1, "a", HU, M, KB, 90), P(1, "a", HU, S, KD, 90) },
    { E(HU, S, 1, ANY, KD), E(HU, M, 0, ARB_WHY_COVERED, 0), END } },
  { "shares: stale SIDE leaves MAP alone", { .shares = F5X_SHARES }, 2,
    { P(1, "m", HU, M, KB, 90), C(2, "s", HU, S, KD, 0, NRM, 0, 0, 10) },
    { E(HU, M, 1, ANY, KB), E(HU, S, 0, ARB_WHY_NONE, 0), END } },
  { "shares: HIGH MAP beats normal SIDE", { .shares = F5X_SHARES }, 2,
    { C(1, "m", HU, M, KB, KB, HI, 0, 0, 10), P(2, "s", HU, S, KD, 90) },
    { E(HU, M, 1, ARB_WHY_URGENT, KB), E(HU, S, 0, ARB_WHY_COVERED, 0), END } },
  /* ---- rule 9: covering ---- */
  { "r9 extended bitmap takes GUIDANCE from equal guidance", { .shares = F5X_SHARES, .covers = F5X_COVERS }, 2,
    { C(1, "map", HU, M, KB, KB, NRM, 1, 0, 10), P(2, "nav", HU, G, KG, 90) },
    { E(HU, M, 1, ANY, KB), E(HU, G, 0, ARB_WHY_COVERED, 0), END } },
  { "r9 not extended: no covering", { .shares = F5X_SHARES, .covers = F5X_COVERS }, 2,
    { P(1, "map", HU, M, KB, 10), P(2, "nav", HU, G, KG, 90) },
    { E(HU, M, 1, ANY, KB), E(HU, G, 2, ANY, KG), END } },
  { "r9 near guidance keeps GUIDANCE (bitmap clipped)", { .shares = F5X_SHARES, .covers = F5X_COVERS }, 2,
    { C(1, "map", HU, M, KB, KB, NRM, 1, 0, 10), C(2, "nav", HU, G, KG, KG, NRM, 0, 1, 90) },
    { E(HU, M, 1, ANY, KB), E(HU, G, 2, ARB_WHY_NEAR, KG), END } },
  { "r9 HIGH guidance keeps GUIDANCE", { .shares = F5X_SHARES, .covers = F5X_COVERS }, 2,
    { C(1, "map", HU, M, KB, KB, NRM, 1, 0, 10), C(2, "nav", HU, G, KG, KG, HI, 0, 0, 90) },
    { E(HU, M, 1, ANY, KB), E(HU, G, 2, ANY, KG), END } },
  { "r9 HIGH bitmap vs near guidance: equal level, unlisted, bitmap takes", { .shares = F5X_SHARES, .covers = F5X_COVERS }, 2,
    { C(1, "map", HU, M, KB, KB, HI, 1, 0, 10), C(2, "nav", HU, G, KG, KG, NRM, 0, 1, 90) },
    { E(HU, M, 1, ANY, KB), E(HU, G, 0, ARB_WHY_COVERED, 0), END } },
  { "r9 CRITICAL bitmap takes HIGH guidance", { .shares = F5X_SHARES, .covers = F5X_COVERS }, 2,
    { C(1, "map", HU, M, KB, KB, CR, 1, 0, 10), C(2, "nav", HU, G, KG, KG, HI, 0, 1, 90) },
    { E(HU, M, 1, ANY, KB), E(HU, G, 0, ARB_WHY_COVERED, 0), END } },
  { "r9 guidance listed ahead in GUIDANCE order keeps it", { .shares = F5X_SHARES, .covers = F5X_COVERS, .order = { { 0 }, { "nav map" } } }, 2,
    { C(1, "map", HU, M, KB, KB, NRM, 1, 0, 10), P(2, "nav", HU, G, KG, 90) },
    { E(HU, M, 1, ANY, KB), E(HU, G, 2, ARB_WHY_ORDER, KG), END } },
  { "r9 guidance listed ahead in MAP order keeps it", { .shares = F5X_SHARES, .covers = F5X_COVERS, .order = { { 0 }, { 0, 0, "nav" } } }, 2,
    { C(1, "map", HU, M, KB, KB, NRM, 1, 0, 10), P(2, "nav", HU, G, KG, 90) },
    { E(HU, G, 2, ANY, KG), END } },
  { "r9 bitmap app listed ahead: takes GUIDANCE", { .shares = F5X_SHARES, .covers = F5X_COVERS, .order = { { 0 }, { "map nav" } } }, 2,
    { C(1, "map", HU, M, KB, KB, NRM, 1, 0, 10), P(2, "nav", HU, G, KG, 90) },
    { E(HU, G, 0, ARB_WHY_COVERED, 0), E(HU, M, 1, ANY, KB), END } },
  { "r9 own guidance under own bitmap stays", { .shares = F5X_SHARES, .covers = F5X_COVERS }, 2,
    { C(1, "cp", HU, M, KB, KB, NRM, 1, 0, 10), P(1, "cp", HU, G, KG, 10) },
    { E(HU, M, 1, ANY, KB), E(HU, G, 1, ANY, KG), END } },
  { "r9 nobody in covered area: why COVERED", { .shares = F5X_SHARES, .covers = F5X_COVERS }, 1,
    { C(1, "map", HU, M, KB, KB, NRM, 1, 0, 10) },
    { E(HU, M, 1, ANY, KB), E(HU, G, 0, ARB_WHY_COVERED, 0), END } },
  { "r9 bitmap that lost its area to shares covers nothing", { .shares = F5X_SHARES, .covers = F5X_COVERS }, 3,
    { C(1, "map", HU, M, KB, KB, NRM, 1, 0, 10), C(2, "w", HU, S, KD, KD, HI, 0, 0, 10), P(3, "nav", HU, G, KG, 90) },
    { E(HU, M, 0, ARB_WHY_COVERED, 0), E(HU, S, 2, ANY, KD), E(HU, G, 3, ANY, KG), END } },
  { "r9 extended without bitmap shown (video only) covers nothing", { .shares = F5X_SHARES, .covers = F5X_COVERS }, 2,
    { C(1, "map", HU, M, KV, KV, NRM, 1, 0, 10), P(2, "nav", HU, G, KG, 90) },
    { E(HU, M, 1, ANY, KV), E(HU, G, 2, ANY, KG), END } },
  { "r9 extended bitmap with bitmap not usable covers nothing", { .shares = F5X_SHARES, .covers = F5X_COVERS, .unusable = { { 0 }, { 0, 0, KB } } }, 2,
    { C(1, "map", HU, M, KB | KV, KB | KV, NRM, 1, 0, 10), P(2, "nav", HU, G, KG, 90) },
    { E(HU, M, 1, ANY, KV), E(HU, G, 2, ANY, KG), END } },
  { "r9 covering only on its own display", { .shares = F5X_SHARES, .covers = F5X_COVERS }, 2,
    { C(1, "map", HU, M, KB, KB, NRM, 1, 0, 10), P(2, "nav", CL, G, KG, 90) },
    { E(CL, G, 2, ANY, KG), END } },
  { "r9 factory display: no covering, nothing", { .factory = { 0, 1 }, .shares = F5X_SHARES, .covers = F5X_COVERS }, 2,
    { C(1, "map", HU, M, KB, KB, CR, 1, 0, 10), P(2, "nav", HU, G, KG, 90) },
    { E(HU, M, 0, ARB_WHY_FACTORY, 0), E(HU, G, 0, ARB_WHY_FACTORY, 0), END } },
  /* ---- rule 9 / shares: nominal_only and by ---- */
  { "nom: near guidance refuses the extended box", { .shares = F5X_SHARES, .covers = F5X_COVERS }, 2,
    { C(1, "map", HU, M, KB, KB, NRM, 1, 0, 10), C(2, "nav", HU, G, KG, KG, NRM, 0, 1, 90) },
    { X(HU, M, 1, ANY, KB, 0, 1), X(HU, G, 2, ARB_WHY_NEAR, KG, 0, 0), END } },
  { "nom: listed guidance refuses the extended box", { .shares = F5X_SHARES, .covers = F5X_COVERS, .order = { { 0 }, { "nav" } } }, 2,
    { C(1, "map", HU, M, KB, KB, NRM, 1, 0, 10), P(2, "nav", HU, G, KG, 90) },
    { X(HU, M, 1, ANY, KB, 0, 1), X(HU, G, 2, ARB_WHY_ORDER, KG, 0, 0), END } },
  { "nom: refused box takes no covered area at all", { .covers = { { 0 }, { 0, 0, B(G) | B(S) } } }, 3,
    { C(1, "map", HU, M, KB, KB, NRM, 1, 0, 10), C(2, "nav", HU, G, KG, KG, NRM, 0, 1, 90), P(3, "w", HU, S, KD, 50) },
    { X(HU, M, 1, ANY, KB, 0, 1), X(HU, G, 2, ANY, KG, 0, 0), X(HU, S, 3, ANY, KD, 0, 0), END } },
  { "nom: own guidance under own bitmap does not refuse", { .shares = F5X_SHARES, .covers = F5X_COVERS }, 2,
    { C(1, "cp", HU, M, KB, KB, NRM, 1, 0, 10), C(1, "cp", HU, G, KG, KG, NRM, 0, 1, 10) },
    { X(HU, M, 1, ANY, KB, 0, 0), X(HU, G, 1, ANY, KG, 0, 0), END } },
  { "nom: bitmap not extended: 0", { .shares = F5X_SHARES, .covers = F5X_COVERS }, 2,
    { P(1, "map", HU, M, KB, 10), C(2, "nav", HU, G, KG, KG, NRM, 0, 1, 90) },
    { X(HU, M, 1, ANY, KB, 0, 0), END } },
  { "by: covered by extended bitmap names the bitmap session", { .shares = F5X_SHARES, .covers = F5X_COVERS }, 2,
    { C(7, "map", HU, M, KB, KB, NRM, 1, 0, 10), P(2, "nav", HU, G, KG, 90) },
    { X(HU, G, 0, ARB_WHY_COVERED, 0, 7, 0), X(HU, M, 7, ANY, KB, 0, 0), END } },
  { "by: extended bitmap takes two areas", { .covers = { { 0 }, { 0, 0, B(G) | B(S) } } }, 3,
    { C(9, "map", HU, M, KB, KB, HI, 1, 0, 10), P(2, "nav", HU, G, KG, 90), P(3, "w", HU, S, KD, 50) },
    { X(HU, G, 0, ARB_WHY_COVERED, 0, 9, 0), X(HU, S, 0, ARB_WHY_COVERED, 0, 9, 0), X(HU, M, 9, ANY, KB, 0, 0), END } },
  { "by: empty covered area names the bitmap session", { .shares = F5X_SHARES, .covers = F5X_COVERS }, 1,
    { C(4, "map", HU, M, KB, KB, NRM, 1, 0, 10) },
    { X(HU, G, 0, ARB_WHY_COVERED, 0, 4, 0), X(HU, S, 0, ARB_WHY_NONE, 0, 0, 0), END } },
  { "by: shares loser names the winner (CRITICAL SIDE)", { .shares = F5X_SHARES }, 2,
    { P(1, "a", HU, M, KB, 50), C(6, "b", HU, S, KD, KD, CR, 0, 0, 10) },
    { X(HU, M, 0, ARB_WHY_COVERED, 0, 6, 0), X(HU, S, 6, ARB_WHY_URGENT, KD, 0, 0), END } },
  { "by: shares loser names the winner (HIGH MAP)", { .shares = F5X_SHARES }, 2,
    { C(3, "m", HU, M, KB, KB, HI, 0, 0, 10), P(8, "s", HU, S, KD, 90) },
    { X(HU, S, 0, ARB_WHY_COVERED, 0, 3, 0), X(HU, M, 3, ANY, KB, 0, 0), END } },
  { "by: shares loser of the same app names itself", { .shares = F5X_SHARES }, 2,
    { P(5, "a", HU, M, KB, 90), P(5, "a", HU, S, KD, 90) },
    { X(HU, M, 0, ARB_WHY_COVERED, 0, 5, 0), END } },
  { "by: near guidance takes shared SIDE", { .shares = { { 0 }, { B(S), B(G), 0 } } }, 2,
    { C(1, "w", HU, S, KD, KD, HI, 0, 0, 50), C(2, "n", HU, G, KG, KG, NRM, 0, 1, 10) },
    { X(HU, S, 0, ARB_WHY_COVERED, 0, 2, 0), END } },
  { "by: extended bitmap that lost to shares covers nothing", { .shares = F5X_SHARES, .covers = F5X_COVERS }, 3,
    { C(1, "map", HU, M, KB, KB, NRM, 1, 0, 10), C(2, "w", HU, S, KD, KD, HI, 0, 0, 10), P(3, "nav", HU, G, KG, 90) },
    { X(HU, M, 0, ARB_WHY_COVERED, 0, 2, 0), X(HU, G, 3, ANY, KG, 0, 0), END } },
  { "by: CRITICAL on one display, other display untouched", { .shares = { { 0, B(M), B(S) }, { 0, B(M), B(S) } } }, 3,
    { C(1, "a", CL, S, KD, KD, CR, 0, 0, 10), P(2, "b", CL, M, KB, 20), P(2, "b", HU, M, KB, 20) },
    { X(CL, M, 0, ARB_WHY_COVERED, 0, 1, 0), X(HU, M, 2, ANY, KB, 0, 0), END } },
  /* ---- two displays independent ---- */
  { "two displays decide independently", { .order = { { 0, "b" }, { 0, "a" } } }, 4,
    { P(1, "a", CL, S, KD, 10), P(2, "b", CL, S, KD, 20), P(1, "a", HU, S, KD, 10), P(2, "b", HU, S, KD, 20) },
    { E(CL, S, 2, ARB_WHY_ORDER, KD), E(HU, S, 1, ARB_WHY_ORDER, KD), END } },
  { "CRITICAL on cluster does not touch HUD", { .shares = { { 0, B(M), B(S) }, { 0, B(M), B(S) } } }, 3,
    { C(1, "a", CL, S, KD, KD, CR, 0, 0, 10), P(2, "b", CL, M, KB, 20), P(2, "b", HU, M, KB, 20) },
    { E(CL, S, 1, ANY, KD), E(CL, M, 0, ARB_WHY_COVERED, 0), E(HU, M, 2, ANY, KB), END } },
  /* ---- a full mix ---- */
  { "mix: F5x HUD, nav near, gauge, map extended, off app", {
      .shares = F5X_SHARES, .covers = F5X_COVERS, .off_app = "spy", .order = { { 0 }, { "cp aa", "gauge", "cp" } } }, 7,
    { C(1, "cp", HU, G, KG, KG, NRM, 0, 1, 10), P(2, "aa", HU, G, KG, 90), P(3, "gauge", HU, S, KD, 50),
      C(1, "cp", HU, M, KB, KB, NRM, 1, 0, 10), C(4, "spy", HU, S, KD, KD, CR, 0, 0, 99),
      P(2, "aa", CL, G, KG, 90), P(3, "gauge", CL, S, KD, 50) },
    { E(HU, G, 1, ARB_WHY_NEAR, KG), E(HU, S, 3, ARB_WHY_ORDER, KD), E(HU, M, 0, ARB_WHY_COVERED, 0),
      E(CL, G, 2, ARB_WHY_RECENT, KG), E(CL, S, 3, ARB_WHY_RECENT, KD), END } },
};

/* ---- running ---- */

static int g_fail, g_checks;

static void fill_list(char (*l)[16], const char *s)
{
  unsigned i = 0, j;
  if (!s) return;
  while (*s && i < ARB_ORDER_MAX) {
    while (*s == ' ') s++;
    if (!*s) break;
    for (j = 0; *s && *s != ' '; s++)
      if (j < 15) l[i][j++] = *s;
    l[i][j] = 0;
    i++;
  }
}

static void build_env(const struct envspec *sp, struct arb_env *e)
{
  unsigned d, a;
  memset(e, 0, sizeof *e);
  e->standalone = sp->standalone;
  for (d = 0; d < CHS_DISPLAYS; d++) {
    struct arb_display *dp = &e->display[d];
    dp->factory = sp->factory[d];
    dp->off = sp->off[d];
    dp->either_or = sp->either_or[d];
    dp->navi_here = sp->navi_here[d];
    for (a = 0; a < CHS_AREAS; a++) {
      dp->usable[a] = (uint8_t)(KALL & ~sp->unusable[d][a]);
      dp->shares[a] = sp->shares[d][a];
      dp->extended_covers[a] = sp->covers[d][a];
      fill_list(e->order[d][a], sp->order[d][a]);
    }
  }
  fill_list(e->off_app, sp->off_app);
  fill_list(e->urgent_off, sp->urgent_off);
  fill_list(e->near_off, sp->near_off);
}

static uint32_t g_rng = 12345;
static unsigned rnd(unsigned n)
{
  unsigned r;
  g_rng = g_rng * 1103515245u + 12345u;
  r = (g_rng >> 16) & 0x7FFF;
  return r % n;
}

static void check_expect(const char *name, const char *how, const struct arb_result *r, const struct expect *ex)
{
  unsigned i;
  for (i = 0; i < MAXE && ex[i].d >= 0; i++) {
    const struct arb_owner *o = &r->owner[ex[i].d][ex[i].a];
    uint8_t lvl = ex[i].sess ? 1 : (ex[i].why == ARB_WHY_FACTORY ? 0 : 255);
    g_checks++;
    if (o->session != ex[i].sess || o->level != lvl ||
        (ex[i].why != ANY && o->why != ex[i].why) || (ex[i].kinds != ANY && o->kinds != ex[i].kinds) ||
        (ex[i].chk && (o->by != ex[i].by || o->nominal_only != ex[i].nom))) {
      g_fail++;
      printf("FAIL %s [%s] d=%d a=%d: got session=%u level=%u why=%u kinds=0x%02x by=%u nom=%u, "
             "want session=%u level=%u why=%d kinds=0x%02x by=%u nom=%u\n",
             name, how, ex[i].d, ex[i].a, (unsigned)o->session, o->level, o->why, o->kinds, (unsigned)o->by,
             o->nominal_only, (unsigned)ex[i].sess, lvl, ex[i].why == ANY ? -1 : ex[i].why, ex[i].kinds,
             (unsigned)ex[i].by, ex[i].nom);
    }
  }
}

/* Every owner: by only with why COVERED and nobody; nominal_only only on an owner. */
static void check_invariants(const char *name, const struct arb_result *r)
{
  unsigned d, a;
  for (d = 0; d < CHS_DISPLAYS; d++)
    for (a = 0; a < CHS_AREAS; a++) {
      const struct arb_owner *o = &r->owner[d][a];
      g_checks++;
      if ((o->by && (o->why != ARB_WHY_COVERED || o->session)) || (o->nominal_only && !o->session) ||
          o->nominal_only > 1 || (o->why == ARB_WHY_COVERED && o->session)) {
        g_fail++;
        printf("FAIL %s d=%u a=%u: inconsistent owner session=%u why=%u by=%u nom=%u\n", name, d, a,
               (unsigned)o->session, o->why, (unsigned)o->by, o->nominal_only);
      }
    }
}

static void run_case(const struct tcase *t)
{
  struct arb_env env;
  struct arb_claim cl[MAXC];
  struct arb_result first, r;
  unsigned i, k;
  build_env(&t->env, &env);
  memset(&first, 0xAA, sizeof first); /* the arbiter must fill everything */
  arb_decide(t->cl, t->n, &env, &first);
  check_expect(t->name, "given order", &first, t->ex);
  check_invariants(t->name, &first);
  for (i = 0; i < t->n; i++) cl[i] = t->cl[t->n - 1 - i];
  memset(&r, 0x55, sizeof r);
  arb_decide(cl, t->n, &env, &r);
  g_checks++;
  if (memcmp(&r, &first, sizeof r)) { g_fail++; printf("FAIL %s: reversed claims give another result\n", t->name); }
  for (k = 0; k < 40; k++) {
    memcpy(cl, t->cl, sizeof cl);
    for (i = t->n; i > 1; i--) {
      unsigned j = rnd(i);
      struct arb_claim tmp = cl[i - 1];
      cl[i - 1] = cl[j];
      cl[j] = tmp;
    }
    memset(&r, (int)k, sizeof r);
    arb_decide(cl, t->n, &env, &r);
    g_checks++;
    if (memcmp(&r, &first, sizeof r)) { g_fail++; printf("FAIL %s: shuffle %u gives another result\n", t->name, k); break; }
  }
}

/* Equal-rank claims do not flip when only unrelated claims change. */
static void stability(void)
{
  struct arb_env env;
  struct arb_claim cl[ARB_MAX_CLAIMS];
  struct arb_result r;
  unsigned n, i;
  struct envspec sp;
  memset(&sp, 0, sizeof sp);
  build_env(&sp, &env);
  memset(cl, 0, sizeof cl);
  /* two equal claims in HUD SIDE: session 3 wins on the session tie */
  {
    struct arb_claim a = P(7, "a", HU, S, KD, 40), b = P(3, "b", HU, S, KD, 40);
    cl[0] = a;
    cl[1] = b;
  }
  n = 2;
  for (i = 0; i < 40; i++) { /* add unrelated claims one by one, other areas and displays */
    struct arb_claim u = P(100 + i, "u", (uint8_t)(i & 1), (uint8_t)((i % 3) == 1 ? 0 : (i % 3)), KALL, 1000 + i);
    if (u.display == HU && u.area == S) u.area = M;
    cl[n++] = u;
    arb_decide(cl, n, &env, &r);
    g_checks++;
    if (r.owner[HU][S].session != 3) { g_fail++; printf("FAIL stability: owner flipped with %u unrelated claims\n", n - 2); break; }
  }
  /* unrelated claim leaving does not flip it either; a stale newcomer in the area neither */
  {
    struct arb_claim s = C(1, "c", HU, S, KD, 0, NRM, 0, 0, 999);
    cl[n - 1] = s;
  }
  arb_decide(cl, n, &env, &r);
  g_checks++;
  if (r.owner[HU][S].session != 3) { g_fail++; printf("FAIL stability: stale newcomer took SIDE\n"); }
  /* more claims than the arbiter takes: no crash, fills the result */
  arb_decide(cl, ARB_MAX_CLAIMS, &env, &r);
  arb_decide(cl, 0, &env, &r);
  g_checks++;
  if (r.owner[HU][S].session != 0 || r.owner[HU][S].level != 255) { g_fail++; printf("FAIL no claims: not nobody\n"); }
}

int main(void)
{
  unsigned i, nc = (unsigned)(sizeof cases / sizeof cases[0]);
  for (i = 0; i < nc; i++) run_case(&cases[i]);
  stability();
  printf("arbiter: %u cases, %d checks, %d failed\n", nc, g_checks, g_fail);
  return g_fail ? 1 : 0;
}
