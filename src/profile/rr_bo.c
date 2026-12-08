/* rr_bo.c - Rolls-Royce (IC_RR-BO).
 * Figures from docs/FAMILIES.md, section rr-bo: HUD only, no guidance panel in
 * the cluster. The HUD size is not in the table, so it stays 0.
 */
#include "profile_internal.h"

const struct chs_profile chs_profile_rr_bo = {
  .family = "rr-bo",
  .display = {
    [CHS_DISPLAY_CLUSTER] = {
      .transport = CHS_TRANSPORT_NONE,   /* Displays: HUD only */
      .most_inst = 0xFF,
      .most_tx = 0xFF,
      .near_m_div10 = 30,                /* Near distance 300 m, "Common to every family" */
    },
    [CHS_DISPLAY_HUD] = {
      .transport = CHS_TRANSPORT_SOMEIP, /* Transport: SOME/IP 0xB006 */
      .most_inst = 0xFF,
      .most_tx = 0xFF,
      .near_m_div10 = 30,
      .area = {
        [CHS_AREA_GUIDANCE] = { .kinds = CHS_KIND_GUIDANCE },
      },
    },
  },
};
