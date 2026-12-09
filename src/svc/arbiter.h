/* arbiter.h - who is shown where. Contract file (docs/ARCHITECTURE.md,
 * "Priority rule"). The arbiter is a pure function: no clock, no I/O, no
 * state of its own, so every rule can be tested on the host.
 */
#ifndef CHS_ARBITER_H
#define CHS_ARBITER_H

#include "clusterhud.h"

#define ARB_MAX_CLAIMS 48
#define ARB_ORDER_MAX  8

struct arb_claim {
  uint32_t session;
  char     app[16];
  uint8_t  display, area;
  uint8_t  kinds;         /* claimed */
  uint8_t  fresh;         /* kinds for which live content exists now (not stale, not NAV_INACTIVE) */
  uint8_t  urgent;        /* CHS_URGENT_* in force now (the core applies the 15 s limit and cool-down) */
  uint8_t  extended;      /* 1: its bitmap uses the extended box now */
  uint8_t  near;          /* 1: guidance with a maneuver inside the family's near distance */
  uint8_t  reserved;
  uint32_t active_since;  /* ms when its content last went from none to fresh */
};

struct arb_display {
  uint8_t usable[CHS_AREAS];  /* kinds available now (from chs_area_caps.available) */
  uint8_t shares[CHS_AREAS];  /* areas each one excludes */
  uint8_t extended_covers[CHS_AREAS]; /* areas an extended bitmap in that area hides */
  uint8_t factory;            /* BMW's own output holds the display */
  uint8_t off;                /* switch off_<display> */
  uint8_t either_or;          /* guidance on this display or the other */
  uint8_t navi_here;          /* with either_or: 1 if the car points guidance at this display */
};

struct arb_env {
  struct arb_display display[CHS_DISPLAYS];
  /* order[display][area]: app ids, most important first, "" ends the list.
   * Apps not listed come after all listed ones. */
  char    order[CHS_DISPLAYS][CHS_AREAS][ARB_ORDER_MAX][16];
  char    off_app[ARB_ORDER_MAX][16];        /* switches off_<app> */
  char    urgent_off[ARB_ORDER_MAX][16];     /* switches urgent_off_<app> */
  char    near_off[ARB_ORDER_MAX][16];       /* switches near_off_<app>: its near turn does not count as HIGH (rule 6) */
  uint8_t standalone;                        /* service steps aside: nobody owns anything */
};

struct arb_owner {
  uint32_t session;   /* 0: nobody */
  uint8_t  kinds;     /* what of its fresh content is shown */
  uint8_t  level;     /* 0 factory, 1 app, 255 nobody */
  uint8_t  why;       /* ARB_WHY_* for logs and tests */
  uint8_t  nominal_only; /* 1: the owner's extended bitmap was refused (a covered area is held by a
                            higher-ranked app): draw it clipped to the nominal box */
  uint32_t by;        /* for an area left empty with why COVERED: the session whose content covers it */
};
enum { ARB_WHY_NONE = 0, ARB_WHY_ORDER, ARB_WHY_RECENT, ARB_WHY_URGENT, ARB_WHY_NEAR,
       ARB_WHY_FACTORY, ARB_WHY_OFF, ARB_WHY_COVERED, ARB_WHY_STANDALONE, ARB_WHY_EITHER_OR };

struct arb_result { struct arb_owner owner[CHS_DISPLAYS][CHS_AREAS]; };

void arb_decide(const struct arb_claim *claims, unsigned n,
                const struct arb_env *env, struct arb_result *out);

#endif
