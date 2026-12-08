/* g30_mid.c - G-series mid cluster (IC_MID-JCI).
 * Figures from docs/FAMILIES.md, section g30-mid. SOME/IP: no MOST fields,
 * no polygon points, no bitmap block. Picture-in-picture: no sink row, so
 * no MAP kind.
 */
#include "profile_internal.h"

const struct chs_profile chs_profile_g30_mid = {
  .family = "g30-mid",
  .display = {
    [CHS_DISPLAY_CLUSTER] = {
      .transport = CHS_TRANSPORT_SOMEIP, /* Transport: SOME/IP 0xB006 at 160.48.199.96:30502 */
      .most_inst = 0xFF,                 /* not a MOST display */
      .most_tx = 0xFF,
      .width = 1280,                     /* Displays: cluster 1280x480 */
      .height = 480,
      .near_m_div10 = 30,                /* Near distance 300 m, "Common to every family" */
      .area = {
        /* Guidance: semantic; the unit draws it */
        [CHS_AREA_GUIDANCE] = { .kinds = CHS_KIND_GUIDANCE },
      },
    },
    [CHS_DISPLAY_HUD] = {
      .transport = CHS_TRANSPORT_SOMEIP, /* Displays: HUD 800x480 (same SOME/IP transport) */
      .most_inst = 0xFF,
      .most_tx = 0xFF,
      .width = 800,
      .height = 480,
      .near_m_div10 = 30,
      .area = {
        [CHS_AREA_GUIDANCE] = { .kinds = CHS_KIND_GUIDANCE },
      },
    },
  },
};
