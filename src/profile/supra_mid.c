/* supra_mid.c - Toyota GR Supra J29 (IC_MID-BO_G4).
 * Figures from docs/FAMILIES.md, section supra-mid. Guidance stays in the
 * cluster even with the HUD on, so the HUD gets no guidance kind. Every
 * SOME/IP request is answered twice (DOUBLE_ANSWER). The HUD needs HUD type 2
 * coded, which is a car setting, not a profile field.
 */
#include "profile_internal.h"

const struct chs_profile chs_profile_supra_mid = {
  .family = "supra-mid",
  .quirks = CHS_QUIRK_DOUBLE_ANSWER,
  .display = {
    [CHS_DISPLAY_CLUSTER] = {
      .transport = CHS_TRANSPORT_SOMEIP, /* Transport: SOME/IP 0xB006 + 0xB009 */
      .most_inst = 0xFF,
      .most_tx = 0xFF,
      .near_m_div10 = 30,                /* Near distance 300 m, "Common to every family" */
      .area = {
        [CHS_AREA_GUIDANCE] = { .kinds = CHS_KIND_GUIDANCE },
        /* Video sink 460x237 (selection 1, the cluster as in g30-high). */
        [CHS_AREA_MAP] = {
          .kinds = CHS_KIND_VIDEO | CHS_KIND_BITMAP,
          .bmp = {
            .supported = 1,              /* a still picture into the sink ("Common to every family") */
            .nominal = CHS_PROFILE_BOX(0, 0, 460, 237),
            .video = 1,
            .video_w = 460,
            .video_h = 237,
          },
        },
      },
    },
    [CHS_DISPLAY_HUD] = {
      .transport = CHS_TRANSPORT_SOMEIP, /* HUD needs HUD type 2 coded; no guidance on it */
      .most_inst = 0xFF,
      .most_tx = 0xFF,
      .near_m_div10 = 30,
    },
  },
};
